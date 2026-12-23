#ifndef LEO_PHOTOS_VM_BRIDGE_H
#define LEO_PHOTOS_VM_BRIDGE_H
#include <stdint.h>
/* OSFMK-safe declarations: no BSD sys/types or credential namespace here. */
struct _vm_map;
int leo_photos_runtime_dependency_pager(void *);
int leo_photos_runtime_cache_pager(void *);
int leo_photos_runtime_page_cd_approved(void *,uint64_t);
int leo_photos_vm_enforcement_ready(void);
int leo_photos_vm_map_protected(struct _vm_map *);
int leo_photos_vm_pmap_protected(void *);
uintptr_t leo_photos_vnode_pager_cookie(void *,uint32_t *);
#endif
