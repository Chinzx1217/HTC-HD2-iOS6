#include "native_records.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <atomic>
using namespace leo_photos;
#include "record_pins.inc"
#define CHECK(x) do { if(!(x)) { std::cerr << "check failed at " << __LINE__ << ": " << #x << "\n"; return 1; } } while(0)
struct Stats { size_t allocations=0,frees=0,bytes=0,binding_refs=0; bool fail_alloc=false,fail_bind=false; };
static void *allocate(size_t size,void *opaque) {
    Stats &s=*static_cast<Stats *>(opaque);
    if(s.fail_alloc) return 0;
    void *p=std::malloc(size); if(p) { ++s.allocations; s.bytes+=size; } return p;
}
static void deallocate(void *p,size_t size,void *opaque) {
    Stats &s=*static_cast<Stats *>(opaque); ++s.frees; s.bytes-=size; std::free(p);
}
static bool bind_retain(ExecBinding b,void *opaque) {
    Stats &s=*static_cast<Stats *>(opaque);
    if(s.fail_bind || b.vnode_cookie!=0x1234 || b.text_offset!=0) return false;
    ++s.binding_refs; return true;
}
static void bind_release(ExecBinding,void *opaque) { --static_cast<Stats *>(opaque)->binding_refs; }
static bool sha1(Bytes b,uint8_t out[20],void *) { return CC_SHA1(b.data,CC_LONG(b.size),out)!=0; }
static bool sha256(Bytes b,uint8_t out[32],void *) { return CC_SHA256(b.data,CC_LONG(b.size),out)!=0; }
struct Environment {
    Stats stats;
    Digests hashes={sha1,sha256,0};
    RecordAllocator allocator={allocate,deallocate,&stats};
    BindingLifetime binding={bind_retain,bind_release,&stats};
    ExecBinding executable={0x1234,0};
    std::vector<uint8_t> image;
    RecordError exec(RecordLabel *label,Error *failure=0) {
        return label_exec_replace(label,Bytes{image.data(),image.size()},pins[0],501,
            hashes,executable,binding,allocator,failure);
    }
};
static bool metadata(const RecordLabel &label) {
    RecordView view={};
    return record_view(label.record,&view)==RecordOk && view.code_pages==2 &&
        view.identifier.size==13 && std::memcmp(view.identifier.data,"test.identity",13)==0 &&
        view.entitlements_blob.size==159 && view.platform_present && view.platform &&
        view.binding.vnode_cookie==0x1234;
}
int main(int argc,char **argv) {
    if(argc!=3) return 90;
    Environment e;
    std::ifstream input(argv[1],std::ios::binary);
    if(!input) return 91;
    e.image.assign(std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>());
    const std::string scenario=argv[2];
    RecordLabel parent={}; label_init(&parent);
    CHECK(e.exec(&parent)==RecordOk);
    CHECK(metadata(parent));
    if(scenario=="temporary-exec") {
        Record *old_identity=parent.record;
        RecordLabel temporary={},interned={};
        CHECK(label_associate(&temporary,&parent)==RecordOk);
        CHECK(e.exec(&temporary)==RecordOk);
        CHECK(temporary.record!=old_identity);
        CHECK(parent.record==old_identity && metadata(parent));
        CHECK(label_associate(&interned,&temporary)==RecordOk);
        Record *new_identity=interned.record;
        label_destroy(&temporary);
        CHECK(interned.record==new_identity && metadata(interned));
        CHECK(e.stats.frees==0);
        label_destroy(&parent);
        CHECK(e.stats.frees==1 && metadata(interned));
        label_destroy(&interned);
        CHECK(e.stats.frees==2);
    } else if(scenario=="shared-fork") {
        // Actual XNU fork shares the credential; it does not clone its label.
        struct Credential { RecordLabel label; unsigned references; } credential={parent,1};
        parent.record=0; // transfer ownership into the model credential
        Credential *child=&credential; ++child->references;
        CHECK(--credential.references==1);
        CHECK(metadata(child->label) && e.stats.frees==0);
        CHECK(--child->references==0);
        label_destroy(&child->label);
        CHECK(e.stats.frees==1);
    } else if(scenario=="allocation-failure") {
        RecordLabel temporary={}; CHECK(label_associate(&temporary,&parent)==RecordOk);
        e.stats.fail_alloc=true;
        CHECK(e.exec(&temporary)==RecordAllocationFailed);
        CHECK(!temporary.record && metadata(parent) && e.stats.frees==0);
        label_destroy(&temporary); label_destroy(&parent);
        CHECK(e.stats.frees==1);
    } else if(scenario=="binding-failure") {
        RecordLabel temporary={}; CHECK(label_associate(&temporary,&parent)==RecordOk);
        e.stats.fail_bind=true;
        CHECK(e.exec(&temporary)==RecordBindingFailed);
        CHECK(!temporary.record && metadata(parent) && e.stats.frees==1);
        label_destroy(&parent); CHECK(e.stats.frees==2);
    } else if(scenario=="bad-exec") {
        RecordLabel temporary={}; CHECK(label_associate(&temporary,&parent)==RecordOk);
        e.image[100]^=1;
        Error failure=Ok;
        CHECK(e.exec(&temporary,&failure)==RecordVerificationFailed && failure==CodePage);
        CHECK(!temporary.record && metadata(parent) && e.stats.allocations==1);
        label_destroy(&parent);
    } else if(scenario=="integrity-loss") {
        CHECK(must_deny_cs_relaxation(&parent));
        Record *held=0; CHECK(label_acquire(&parent,&held)==RecordOk);
        Record *stable_identity=parent.record;
        record_invalidate(held);
        CHECK(parent.record==stable_identity && must_deny_cs_relaxation(&parent));
        RecordView stale={Bytes{reinterpret_cast<const uint8_t *>("stale"),5},
            Bytes{reinterpret_cast<const uint8_t *>("stale"),5},ExecBinding{77,99},777,true,true};
        CHECK(record_view(held,&stale)==RecordIntegrityLost);
        CHECK(!stale.identifier.data && !stale.entitlements_blob.data && !stale.binding.vnode_cookie &&
              !stale.binding.text_offset && !stale.code_pages && !stale.platform_present && !stale.platform);
        Record *rejected=held;
        CHECK(label_acquire(&parent,&rejected)==RecordIntegrityLost && !rejected);
        label_destroy(&parent); CHECK(e.stats.frees==0);
        record_release(held); CHECK(e.stats.frees==1);
        CHECK(!must_deny_cs_relaxation(&parent));
    } else if(scenario=="owned-metadata") {
        // Discard the verifier's input snapshot; the record owns its metadata.
        e.image.clear();e.image.shrink_to_fit();
        CHECK(metadata(parent)); label_destroy(&parent);
    } else if(scenario=="association-replacement") {
        RecordLabel child={};
        CHECK(label_associate(&child,&parent)==RecordOk);
        CHECK(label_associate(&child,&child)==RecordOk);
        CHECK(metadata(child)); label_destroy(&parent);
        CHECK(metadata(child) && e.stats.frees==0);
        label_destroy(&child); label_destroy(&child); CHECK(e.stats.frees==1);
    } else if(scenario=="concurrent-retains") {
        Record *shared=parent.record;
        std::atomic<bool> failed(false);
        std::vector<std::thread> threads;
        for(unsigned t=0;t<4;++t) threads.emplace_back([&] {
            for(unsigned i=0;i<10000;++i) {
                if(!record_retain(shared)) { failed.store(true); return; }
                RecordView view={}; RecordError r=record_view(shared,&view);
                if(r!=RecordOk && r!=RecordIntegrityLost) failed.store(true);
                record_release(shared);
            }
        });
        record_invalidate(shared);
        for(auto &thread:threads) thread.join();
        CHECK(!failed.load() && e.stats.frees==0);
        label_destroy(&parent); CHECK(e.stats.frees==1);
    } else return 92;
    CHECK(!parent.record && e.stats.allocations==e.stats.frees &&
          e.stats.bytes==0 && e.stats.binding_refs==0);
    std::cout << "ok " << scenario << "\n";
}
