#include "native_records.hpp"
namespace leo_photos {
// Header-visible Record is opaque. Identity, owned metadata, binding and
// callbacks never change after publication; only refcount/valid are atomic.
struct Record {
    uint32_t references, valid;
    size_t allocation_size;
    RecordAllocator allocator;
    BindingLifetime binding_lifetime;
    ExecBinding binding;
    Bytes identifier, entitlements_blob;
    uint32_t code_pages;
    bool platform_present, platform;
    uint8_t cdhash[20], image_sha256[32];
};
namespace {
void copy_bytes(uint8_t *destination,const uint8_t *source,size_t length) {
    for(size_t i=0;i<length;++i) destination[i]=source[i];
}
bool equal_bytes(const uint8_t *a,const uint8_t *b,size_t length) {
    uint8_t difference=0;
    for(size_t i=0;i<length;++i) difference|=a[i]^b[i];
    return difference==0;
}
bool valid(const Record *record) {
    return record && __atomic_load_n(&record->valid,__ATOMIC_ACQUIRE)!=0;
}
}
RecordError create_record(Bytes image,const Manifest &manifest,uint32_t uid,
    const Digests &hashes,ExecBinding binding,const BindingLifetime &binding_lifetime,
    const RecordAllocator &allocator,Record **output,Error *verification_error) {
    if(output) *output=0;
    if(verification_error) *verification_error=Ok;
    if(!output || !allocator.allocate || !allocator.deallocate || !binding_lifetime.retain ||
       !binding_lifetime.release || !binding.vnode_cookie) return RecordArguments;
    VerifiedImage verified={};
    Error error=verify_image(image,manifest,uid,hashes,&verified);
    if(error!=Ok) {
        if(verification_error) *verification_error=error;
        return RecordVerificationFailed;
    }
    if(verified.identifier.size>SIZE_MAX-sizeof(Record) ||
       verified.entitlements_blob.size>SIZE_MAX-sizeof(Record)-verified.identifier.size)
        return RecordAllocationFailed;
    size_t size=sizeof(Record)+verified.identifier.size+verified.entitlements_blob.size;
    void *memory=allocator.allocate(size,allocator.context);
    if(!memory) return RecordAllocationFailed;
    if(reinterpret_cast<uintptr_t>(memory)%alignof(Record)) {
        allocator.deallocate(memory,size,allocator.context);
        return RecordAllocationFailed;
    }
    // Record is a trivially copyable POD in allocator-supplied aligned storage.
    Record *record=static_cast<Record *>(memory);
    record->references=1; record->valid=1; record->allocation_size=size;
    record->allocator=allocator; record->binding_lifetime=binding_lifetime;
    record->binding=binding; record->code_pages=verified.code_pages;
    record->platform_present=verified.platform_present; record->platform=verified.platform;
    copy_bytes(record->cdhash,manifest.cdhash,20);
    copy_bytes(record->image_sha256,manifest.image_sha256,32);
    uint8_t *owned=reinterpret_cast<uint8_t *>(record+1);
    copy_bytes(owned,verified.identifier.data,verified.identifier.size);
    record->identifier=Bytes{owned,verified.identifier.size};
    owned+=verified.identifier.size;
    record->entitlements_blob=Bytes{0,0};
    if(verified.entitlements_blob.size) {
        copy_bytes(owned,verified.entitlements_blob.data,verified.entitlements_blob.size);
        record->entitlements_blob=Bytes{owned,verified.entitlements_blob.size};
    }
    // Verify the copied metadata too. The adapter must still ensure immutable
    // image snapshots and continuous live executable/dependency enforcement.
    if(!equal_bytes(record->identifier.data,manifest.identifier.data,manifest.identifier.size)) {
        allocator.deallocate(memory,size,allocator.context);
        if(verification_error) *verification_error=Identifier;
        return RecordVerificationFailed;
    }
    if(record->entitlements_blob.size) {
        uint8_t digest[20];
        bool success=hashes.sha1(record->entitlements_blob,digest,hashes.context);
        if(!success || !equal_bytes(digest,manifest.entitlements_sha1,20)) {
            allocator.deallocate(memory,size,allocator.context);
            if(verification_error) *verification_error=success ? EntitlementsPin:CryptoUnavailable;
            return RecordVerificationFailed;
        }
    }
    if(!binding_lifetime.retain(binding,binding_lifetime.context)) {
        allocator.deallocate(memory,size,allocator.context);
        return RecordBindingFailed;
    }
    *output=record;
    return RecordOk;
}
bool record_retain(Record *record) {
    if(!record) return false;
    // Caller already owns a record/credential reference, so storage is alive.
    uint32_t count=__atomic_load_n(&record->references,__ATOMIC_RELAXED);
    for(;;) {
        if(!count || count==UINT32_MAX) return false;
        if(__atomic_compare_exchange_n(&record->references,&count,count+1,false,
                                      __ATOMIC_RELAXED,__ATOMIC_RELAXED)) return true;
    }
}
void record_release(Record *record) {
    if(!record) return;
    if(__atomic_fetch_sub(&record->references,1,__ATOMIC_ACQ_REL)==1) {
        RecordAllocator allocator=record->allocator;
        BindingLifetime lifetime=record->binding_lifetime;
        ExecBinding binding=record->binding;
        size_t size=record->allocation_size;
        lifetime.release(binding,lifetime.context);
        allocator.deallocate(record,size,allocator.context);
    }
}
void record_invalidate(Record *record) {
    if(record) __atomic_store_n(&record->valid,0,__ATOMIC_RELEASE);
}
RecordError record_view(const Record *record,RecordView *output) {
    if(!output) return RecordArguments;
    *output=RecordView{};
    if(!record) return RecordMissing;
    if(!valid(record)) return RecordIntegrityLost;
    RecordView snapshot={record->identifier,record->entitlements_blob,record->binding,
        record->code_pages,record->platform_present,record->platform};
    if(!valid(record)) return RecordIntegrityLost;
    *output=snapshot;
    return RecordOk;
}
void label_init(RecordLabel *label) {
    if(label) label->record=0; // only fresh storage; use destroy for an owned label
}
void label_destroy(RecordLabel *label) {
    if(!label) return;
    Record *record=label->record;
    label->record=0;
    record_release(record);
}
RecordError label_associate(RecordLabel *destination,const RecordLabel *source) {
    if(!destination || !source) return RecordArguments;
    if(destination==source) return RecordOk;
    Record *record=source->record;
    if(record && !record_retain(record)) {
        label_destroy(destination);
        return RecordReferenceOverflow;
    }
    label_destroy(destination);
    destination->record=record;
    return RecordOk;
}
RecordError label_acquire(const RecordLabel *label,Record **output) {
    if(output) *output=0;
    if(!label || !output) return RecordArguments;
    Record *record=label->record;
    if(!record) return RecordMissing;
    if(!record_retain(record)) return RecordReferenceOverflow;
    if(!valid(record)) {
        record_release(record);
        return RecordIntegrityLost;
    }
    *output=record;
    return RecordOk;
}
RecordError label_exec_replace(RecordLabel *temporary,Bytes image,const Manifest &manifest,
    uint32_t uid,const Digests &hashes,ExecBinding binding,const BindingLifetime &lifetime,
    const RecordAllocator &allocator,Error *verification_error) {
    if(!temporary) return RecordArguments;
    Record *replacement=0;
    RecordError result=create_record(image,manifest,uid,hashes,binding,lifetime,allocator,
                                    &replacement,verification_error);
    label_destroy(temporary);
    temporary->record=replacement;
    return result;
}
bool must_deny_cs_relaxation(const RecordLabel *label) {
    return label && label->record;
}
}
