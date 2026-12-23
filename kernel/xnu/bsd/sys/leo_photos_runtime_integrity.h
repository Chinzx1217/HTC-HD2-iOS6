#ifndef LEO_PHOTOS_RUNTIME_INTEGRITY_H
#define LEO_PHOTOS_RUNTIME_INTEGRITY_H
#include <sys/types.h>
#include <sys/kernel_types.h>
#include <stdint.h>
struct vnode;struct proc;struct _vm_map;
/* LOCAL exact-byte authority only. This header grants no Apple signature,
 * entitlement, Sandbox token or TCC decision. No weak success definitions. */
#ifdef __cplusplus
extern "C" {
#endif
int leo_photos_runtime_policy_register_early(void);
/* Attest actual pid0 MAC_ALL_ENFORCE before bsd_utaskbootstrap/cloneproc.
 * Root sets the bits; this only verifies them and initproc==NULL. Native fork
 * copies p_mac_enforce to init and every descendant. Failure stays closed. */
int leo_photos_runtime_attest_bootstrap(void);
/* One-shot bootstrap: after root mount, still in kernproc before init exists
 * and ANY userspace dependency mappings, outside vnode/proc/VM locks. */
int leo_photos_runtime_prepare(void);
/* Restriction scope: the3 metadata images plus the sealed sandboxd server. */
int leo_photos_runtime_candidate(struct vnode *);
/* Metadata admission ONLY: the original3 images, excluding sandboxd/dyld/cache.
 * Provider rejection markers must use this predicate, never restriction scope. */
int leo_photos_runtime_metadata_candidate(struct vnode *);
/* Classification helpers are non-sleeping and allocate nothing. Pager helper
 * called with its VM object lock held uses only root's borrowed cookie+VID.
 * 0=unknown,1=sealed authenticated signed main/dyld/sandboxd,2=sealed local cache.
 * Cache classification remains2 after revocation so WRITE denial persists;
 * it is a denial scope, NEVER independent proof/readiness or an exec grant. */
int leo_photos_runtime_signed_cd_approved(const unsigned char[20]);
int leo_photos_runtime_dependency(struct vnode *);
int leo_photos_runtime_dependency_pager(void *);
int leo_photos_runtime_cache_pager(void *);
/* No target proc/VM locks held by caller; helper may reference the task map. */
int leo_photos_runtime_protected_proc(struct proc *);
int leo_photos_runtime_deny_cs_relax(struct proc *);
int leo_photos_runtime_forbid_cs_relax(struct proc *);
/* Permanent fail-closed revocation; no allocation, sleeping, VFS/provider
 * callbacks. PassingNULL revokes globally, otherwise only sealed dependencies. */
void leo_photos_runtime_revoke(struct vnode *);
int leo_photos_integrity_sha256(const void *,size_t,unsigned char[32]);
/* Root-owned real enforcement. Link failure until real definitions exist. */
int leo_photos_vm_enforcement_ready(void);
int leo_photos_vm_map_protected(struct _vm_map *);
uintptr_t leo_photos_vnode_pager_cookie(void *,uint32_t *);
int leo_photos_runtime_page_cd_approved(void *,uint64_t);
#ifdef __cplusplus
}
#endif
#endif
