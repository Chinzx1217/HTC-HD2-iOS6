#ifndef IOS6_LEO_PHOTO_INTEGRITY_H
#define IOS6_LEO_PHOTO_INTEGRITY_H
/* Scoped local manifest authority. No Apple CMS validation or TCC decision.
 * C ABI shared by early MAC registration and the root integrity enforcement. */
#include <sys/types.h>
#include <sys/kernel_types.h>
#ifndef _KAUTH_CRED_T
#define _KAUTH_CRED_T
typedef struct ucred *kauth_cred_t;
typedef struct posix_cred *posix_cred_t;
#endif
#define LEO_PHOTOS_REQUIRE_MAIN_PAGES 1U
#define LEO_PHOTOS_REQUIRE_DEPENDENT_EXEC 2U
#define LEO_PHOTOS_REQUIRE_NO_CS_RELAX 4U
#define LEO_PHOTOS_REQUIRE_ALL 7U
struct LeoPhotosIntegrityProof {
    uint64_t epoch;
    uint32_t vnode_vid;
    uint32_t requirements;
    unsigned char cdhash[20];
};
struct LeoPhotosApprovedImage {
    const char *identifier;
    unsigned char image_sha256[32];
    unsigned char cdhash[20];
    unsigned char entitlements_sha1[20];
    uint32_t entitlements_length;
    uint32_t code_limit;
    uint32_t code_pages;
    uid_t effective_uid;
};
#ifdef __cplusplus
extern "C" {
#endif
/* Supplied by the actual enforcement module, never by untrusted clients.
 * ready==1 and return0 mean all documented protections really operate. */
int leo_photos_integrity_ready(void);
int leo_photos_integrity_exec_attest(struct vnode *,off_t,uid_t,struct LeoPhotosIntegrityProof *);
int leo_photos_integrity_credential_attest(kauth_cred_t,struct vnode *,off_t,const struct LeoPhotosIntegrityProof *);
int leo_photos_integrity_live_attest(struct proc *,kauth_cred_t,struct vnode *,off_t,const struct LeoPhotosIntegrityProof *);
const struct LeoPhotosApprovedImage *leo_photos_find_approved_image(const unsigned char cdhash[20]);
int ios6leo_photos_policy_register_early(void);
/* Explicit retry after root/cache attestation, outside vnode/proc/VM locks. */
int ios6leo_photos_integrity_publish_if_ready(void);
void leo_photos_invalidate_vnode(struct vnode *);
void leo_photos_invalidate_all(void);
#ifdef __cplusplus
}
#include <IOKit/IOService.h>
class OSDictionary;
class OSString;
extern "C" {
int ios6leo_photos_integrity_start(IOService *);
OSDictionary *leo_photos_copy_entitlements_for_proc(IOService *,struct proc *);
OSString *leo_photos_copy_signing_identifier_for_cred(IOService *,kauth_cred_t);
IOReturn leo_photos_get_boolean_for_cred(kauth_cred_t,const char *,bool *);
int leo_photos_copy_seatbelt_profiles(kauth_cred_t,char ***,int *);
void leo_photos_free_seatbelt_profiles(int,char **);
int leo_photos_initialize_manifest_authority(void);
extern const OSMetaClass *leo_photos_amfi_metaclass_global;
}
class AppleMobileFileIntegrity : public IOService {
    OSDeclareDefaultStructors(AppleMobileFileIntegrity)
public:
    virtual bool start(IOService *);
    virtual IOReturn newUserClient(task_t,void *,UInt32,OSDictionary *,IOUserClient **);
};
#endif
#endif
