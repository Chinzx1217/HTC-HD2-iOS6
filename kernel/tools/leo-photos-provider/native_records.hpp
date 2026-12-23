#ifndef LEO_PHOTOS_NATIVE_RECORDS_HPP
#define LEO_PHOTOS_NATIVE_RECORDS_HPP
#include "native_verifier.hpp"
namespace leo_photos {
struct Record;
struct ExecBinding { uintptr_t vnode_cookie; uint64_t text_offset; };
struct RecordAllocator {
    void *(*allocate)(size_t,void *);
    void (*deallocate)(void *,size_t,void *);
    void *context;
};
struct BindingLifetime {
    bool (*retain)(ExecBinding,void *);
    void (*release)(ExecBinding,void *);
    void *context;
};
// One pointer is the credential label's immutable interning identity. Mutate
// only a new/temporary label before interning, or at final credential destroy.
struct RecordLabel { Record *record; };
struct RecordView {
    Bytes identifier, entitlements_blob;
    ExecBinding binding;
    uint32_t code_pages;
    bool platform_present, platform;
};
enum RecordError { RecordOk, RecordArguments, RecordVerificationFailed,
    RecordAllocationFailed, RecordBindingFailed, RecordMissing,
    RecordIntegrityLost, RecordReferenceOverflow };
RecordError create_record(Bytes,const Manifest &,uint32_t,const Digests &,
    ExecBinding,const BindingLifetime &,const RecordAllocator &,Record **,Error *);
bool record_retain(Record *);
void record_release(Record *);
void record_invalidate(Record *);
RecordError record_view(const Record *,RecordView *);
void label_init(RecordLabel *);
RecordError label_associate(RecordLabel *destination,const RecordLabel *source);
void label_destroy(RecordLabel *);
RecordError label_acquire(const RecordLabel *,Record **);
// Always clear old temporary-label metadata if verification/allocation fails.
RecordError label_exec_replace(RecordLabel *,Bytes,const Manifest &,uint32_t,
    const Digests &,ExecBinding,const BindingLifetime &,const RecordAllocator &,Error *);
// Denial requirement only; false means no protected record, never an allow grant.
bool must_deny_cs_relaxation(const RecordLabel *);
}
#endif
