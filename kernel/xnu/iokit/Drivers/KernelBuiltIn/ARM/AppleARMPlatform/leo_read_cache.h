#ifndef LEO_DEMAND_READ_CACHE_H
#define LEO_DEMAND_READ_CACHE_H
#include <stdint.h>
#include <string.h>
#define LEO_READ_CACHE_SLOTS 64U
typedef int (*leo_read_cache_read_fn)(void *,uint64_t,uint8_t[512]);
typedef int (*leo_read_cache_media_fn)(void *);
typedef struct {uint64_t sector,age;uint8_t bytes[512];} leo_read_cache_entry;
typedef struct {
 uint64_t sectors,clock,hits,misses,base_reads;
 leo_read_cache_entry entry[LEO_READ_CACHE_SLOTS];
} leo_read_cache;
static inline void leo_read_cache_invalidate(leo_read_cache *c)
{for(uint32_t i=0;i<LEO_READ_CACHE_SLOTS;i++)c->entry[i].age=0;c->clock=0;}
static inline void leo_read_cache_init(leo_read_cache *c,uint64_t sectors)
{memset(c,0,sizeof(*c));c->sectors=sectors;}
/* Caller serializes under the existing root-file mutex. The raw immutable
 * base and COW overlay are separate: caller checks overlay before this hook.
 * One miss issues exactly one original demand read, never prefetch. */
static inline int leo_read_cache_read(leo_read_cache *c,uint64_t sector,uint8_t out[512],
 void *cookie,leo_read_cache_read_fn reader,leo_read_cache_media_fn media,int range_error)
{
 uint32_t i,victim=0;int error;
 if(!c||!out||!reader||!media||!c->sectors||sector>=c->sectors)return range_error;
 for(i=0;i<LEO_READ_CACHE_SLOTS;i++){
  leo_read_cache_entry *e=c->entry+i;
  if(e->age&&e->sector==sector){
   error=media(cookie);if(error){leo_read_cache_invalidate(c);return error;}
   memcpy(out,e->bytes,512);c->hits++;
   if(c->clock==UINT64_MAX){for(uint32_t j=0;j<LEO_READ_CACHE_SLOTS;j++)c->entry[j].age=0;c->clock=0;}
   e->age=++c->clock;return 0;
  }
 }
 c->misses++;c->base_reads++;error=reader(cookie,sector,out);
 if(error)return error; /* Failed/short backend reads never become valid. */
 for(i=0;i<LEO_READ_CACHE_SLOTS;i++){
  if(!c->entry[i].age){victim=i;break;}
  if(c->entry[i].age<c->entry[victim].age)victim=i;
 }
 if(c->clock==UINT64_MAX){for(i=0;i<LEO_READ_CACHE_SLOTS;i++)c->entry[i].age=0;c->clock=0;victim=0;}
 c->entry[victim].sector=sector;memcpy(c->entry[victim].bytes,out,512);
 c->entry[victim].age=++c->clock;return 0;
}
typedef int (*leo_read_cache_run_fn)(void *,uint64_t,uint32_t,uint8_t *);
/* Returns one cached prefix or one uncached prefix, never reads past count.
 * Caller bounds this to its contiguous, overlay-free base run and serializes
 * it with sector reads. No allocation or speculative reads are performed. */
static inline int leo_read_cache_read_run(leo_read_cache *c,uint64_t sector,uint32_t count,
 uint8_t *out,uint32_t *done,void *cookie,leo_read_cache_run_fn reader,
 leo_read_cache_media_fn media,int range_error)
{
 uint32_t i,n=0;int error;
 if(done)*done=0;
 if(!c||!out||!done||!reader||!media||!count||count>128U||
    sector>=c->sectors||count>c->sectors-sector)return range_error;
 for(i=0;i<LEO_READ_CACHE_SLOTS;i++)
  if(c->entry[i].age&&c->entry[i].sector==sector)break;
 if(i<LEO_READ_CACHE_SLOTS){
  error=media(cookie);if(error){leo_read_cache_invalidate(c);return error;}
  do{
   leo_read_cache_entry *e=c->entry+i;
   memcpy(out+(size_t)n*512U,e->bytes,512);c->hits++;
   if(c->clock==UINT64_MAX)leo_read_cache_invalidate(c);
   e->age=++c->clock;n++;
   if(n==count)break;
   for(i=0;i<LEO_READ_CACHE_SLOTS;i++)
    if(c->entry[i].age&&c->entry[i].sector==sector+n)break;
  }while(i<LEO_READ_CACHE_SLOTS);
  *done=n;return 0;
 }
 /* Stop before the next cached sector so it is not reread from the card. */
 n=count;
 for(i=0;i<LEO_READ_CACHE_SLOTS;i++)
  if(c->entry[i].age&&c->entry[i].sector>sector&&c->entry[i].sector-sector<n)
   n=(uint32_t)(c->entry[i].sector-sector);
 c->misses+=n;c->base_reads++;error=reader(cookie,sector,n,out);
 if(error)return error; /* Includes short reads: no part is published. */
 for(uint32_t k=0;k<n;k++){
  uint32_t victim=0;
  for(i=0;i<LEO_READ_CACHE_SLOTS;i++){
   if(!c->entry[i].age){victim=i;break;}
   if(c->entry[i].age<c->entry[victim].age)victim=i;
  }
  if(c->clock==UINT64_MAX){leo_read_cache_invalidate(c);victim=0;}
  c->entry[victim].sector=sector+k;
  memcpy(c->entry[victim].bytes,out+(size_t)k*512U,512);
  c->entry[victim].age=++c->clock;
 }
 *done=n;return 0;
}
#endif
