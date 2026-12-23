#ifndef LEO_PHOTOS_NATIVE_VERIFIER_HPP
#define LEO_PHOTOS_NATIVE_VERIFIER_HPP
#include <stddef.h>
#include <stdint.h>

namespace leo_photos {
struct Bytes { const uint8_t *data; size_t size; };
struct Manifest {
    uint8_t image_sha256[32], cdhash[20], entitlements_sha1[20];
    Bytes identifier;
    uint32_t expected_uid, entitlements_length;
    bool entitlements_present;
};
// Callbacks are supplied by the trusted platform adapter, never the client.
struct Digests {
    bool (*sha1)(Bytes, uint8_t out[20], void *);
    bool (*sha256)(Bytes, uint8_t out[32], void *);
    void *context;
};
struct VerifiedImage {
    Bytes identifier, entitlements_blob;
    uint32_t code_pages;
    bool platform_present, platform;
};
enum Error {
    Ok, InvalidManifest, WrongUID, ImageBounds, LoadCommands, SignatureExtent,
    Superblob, SlotBounds, DuplicateSlot, Overlap, Directory, Unsupported,
    Identifier, Coverage, DirectoryPin, SpecialSlot, EntitlementsPin,
    EntitlementsXML, EntitlementType, CodePage, ImagePin, CryptoUnavailable
};
// Output spans borrow immutable image storage. Clear output on every failure.
// No process/audit-token authentication, grant, or runtime page enforcement.
Error verify_image(Bytes image, const Manifest &, uint32_t uid,
                   const Digests &, VerifiedImage *output);
}
#endif
