#ifndef LEO_PHOTOS_PAGE_POLICY_H
#define LEO_PHOTOS_PAGE_POLICY_H
/* Pure decision only. The VM adapter must authenticate pager identity, compute
 * the actual page digest and supply real VM flags while the object is locked.
 * No claim that this header alone installs any runtime protection. */
struct LeoPhotosPageFacts {
 unsigned protected_map,execute,write,cache_rx_page,cache_hash_matched;
 unsigned native_signed,native_validated,native_tainted,write_mapped,internal,approved_cd;
};
enum LeoPhotosPageDecision {
 LEO_PHOTOS_PAGE_ALLOW=0,LEO_PHOTOS_PAGE_DENY=1,LEO_PHOTOS_PAGE_LOCAL_CACHE_VALIDATED=2
};
static inline int leo_photos_page_decide(const struct LeoPhotosPageFacts *f)
{
 if(!f)return LEO_PHOTOS_PAGE_DENY;
 /* Shared cache PTEs can be populated by launchd and nested without another
  * protected-process fault. Enforce this exact sealed RX object for all maps. */
 if(f->cache_rx_page){
  if(f->write)return LEO_PHOTOS_PAGE_DENY;
  if(f->execute){
   if(!f->cache_hash_matched||f->native_tainted||f->write_mapped||f->internal)
    return LEO_PHOTOS_PAGE_DENY;
   return LEO_PHOTOS_PAGE_LOCAL_CACHE_VALIDATED;
  }
 }
 if(f->protected_map&&f->execute&&
    (!f->native_signed||!f->native_validated||f->native_tainted||
     f->write_mapped||f->internal||!f->approved_cd))return LEO_PHOTOS_PAGE_DENY;
 return LEO_PHOTOS_PAGE_ALLOW;
}
#endif
