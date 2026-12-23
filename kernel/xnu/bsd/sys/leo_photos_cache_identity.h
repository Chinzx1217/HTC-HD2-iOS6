#ifndef LEO_PHOTOS_CACHE_IDENTITY_H
#define LEO_PHOTOS_CACHE_IDENTITY_H
#include <stdint.h>

/* Exact reviewed LOCAL unsigned cache bytes. No Apple signature assertion.
 * Hash caller must be trusted kernel code, never selected by a client. */
#define LEO_PHOTOS_CACHE_FILE_BYTES 240625750ULL
#define LEO_PHOTOS_CACHE_EXEC_BYTES 153972736ULL
#define LEO_PHOTOS_CACHE_EXEC_PAGES 37591U
#ifdef __cplusplus
extern "C" {
#endif
extern const unsigned char leo_photos_cache_file_sha256[32];
extern const unsigned char leo_photos_dyld_file_sha256[32];
extern const unsigned char leo_photos_dyld_cdhash[20];
extern const unsigned char leo_photos_cache_exec_sha1[LEO_PHOTOS_CACHE_EXEC_PAGES][20];
/* Second accepted local cache: system sounds restored (leo_photos_cache_alt.inc). */
#define LEO_PHOTOS_CACHE_ALT_PAGES 2U
extern const unsigned int leo_photos_cache_alt_page[LEO_PHOTOS_CACHE_ALT_PAGES];
extern const unsigned char leo_photos_cache_alt_sha1[LEO_PHOTOS_CACHE_ALT_PAGES][20];
#ifdef __cplusplus
}
#endif
static inline int leo_photos_local_cache_digest_matches(uint64_t offset,uint32_t bytes,const unsigned char *digest)
{
 unsigned i,diff=0;
 if(!digest||bytes!=4096U||(offset&4095U)||offset>=LEO_PHOTOS_CACHE_EXEC_BYTES)return 0;
 for(i=0;i<20;i++)diff|=digest[i]^leo_photos_cache_exec_sha1[offset/4096U][i];
 if(diff==0)return 1;
 {unsigned k;for(k=0;k<LEO_PHOTOS_CACHE_ALT_PAGES;k++)if(leo_photos_cache_alt_page[k]==(unsigned)(offset/4096U)){
  for(i=0,diff=0;i<20;i++)diff|=digest[i]^leo_photos_cache_alt_sha1[k][i];
  return diff==0;
 }}
 return 0;
}
#endif
