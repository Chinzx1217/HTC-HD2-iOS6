#include "native_verifier.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdlib>
using namespace leo_photos;
#include "native_pins.inc"
static bool sha1(Bytes b, uint8_t out[20], void *) {
    return CC_SHA1(b.data, static_cast<CC_LONG>(b.size), out) != 0;
}
static bool sha256(Bytes b, uint8_t out[32], void *) {
    return CC_SHA256(b.data, static_cast<CC_LONG>(b.size), out) != 0;
}
static bool unavailable(Bytes, uint8_t *, void *) { return false; }
int main(int argc, char **argv) {
    if (argc != 5) return 90;
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) return 91;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const int index = std::atoi(argv[2]), expected = std::atoi(argv[3]), mode = std::atoi(argv[4]);
    if (index < 0 || size_t(index) >= sizeof(pins)/sizeof(pins[0])) return 92;
    Manifest pin = pins[index];
    Digests hashes = {sha1, sha256, 0};
    uint32_t uid = 501;
    if (mode == 1) uid = 0;
    if (mode == 2) hashes.sha1 = unavailable;
    if (mode == 3) hashes.sha256 = unavailable;
    if (mode == 4) pin.cdhash[0] ^= 1;
    if (mode == 5) pin.image_sha256[0] ^= 1;
    if (mode == 6) pin.entitlements_length += 1;
    if (mode == 7) pin.identifier = Bytes{reinterpret_cast<const uint8_t *>("wrong"),5};
    VerifiedImage result = {Bytes{reinterpret_cast<const uint8_t *>("stale"),5},
                           Bytes{reinterpret_cast<const uint8_t *>("stale"),5},777,true,true};
    Error error = verify_image(Bytes{data.data(),data.size()}, pin, uid, hashes, &result);
    if (error != expected) {
        std::cerr << "expected error " << expected << ", received " << error << "\n";
        return 1;
    }
    if (error != Ok && (result.identifier.data || result.identifier.size ||
        result.entitlements_blob.data || result.entitlements_blob.size ||
        result.code_pages || result.platform_present || result.platform)) return 2;
    if(mode==8) {
        uint32_t state=0x42;
        for(unsigned i=0;i<10000;++i) {
            state=state*1664525U+1013904223U;
            const size_t offset=state%data.size();
            const uint8_t mask=uint8_t(1U<<(state>>29));
            data[offset]^=mask;
            VerifiedImage rejected={};
            Error mutated=verify_image(Bytes{data.data(),data.size()},pin,uid,hashes,&rejected);
            data[offset]^=mask;
            if(mutated==Ok || rejected.identifier.data || rejected.entitlements_blob.data ||
               rejected.code_pages || rejected.platform_present || rejected.platform) return 3;
        }
    }
    if (error == Ok) std::cout << result.code_pages << " " << result.platform_present << " "
                              << result.platform << " " << result.entitlements_blob.size << "\n";
    return 0;
}
