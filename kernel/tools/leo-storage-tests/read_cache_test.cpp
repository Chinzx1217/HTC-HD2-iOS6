#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "leo_read_cache.h"
#include "leo_cow.h"
struct Backend { unsigned calls, sectors; int error, media_error; unsigned generation; };
static int read_one(void *p,uint64_t sector,uint8_t out[512]) {
 Backend *b=(Backend *)p;b->calls++;b->sectors++;
 if(b->error)return b->error;
 memset(out,(unsigned)(sector+b->generation),512);return 0;
}
static int media(void *p) { return ((Backend *)p)->media_error; }
static void check(const uint8_t *p,unsigned byte) { for(unsigned i=0;i<512;i++)assert(p[i]==byte); }
static void media_failure_discards_old_generation() {
 leo_read_cache c;Backend b={};uint8_t out[512];leo_read_cache_init(&c,1024);
 assert(!leo_read_cache_read(&c,3,out,&b,read_one,media,-1));
 b.media_error=-7;assert(leo_read_cache_read(&c,3,out,&b,read_one,media,-1)==-7);
 b.media_error=0;b.generation=10;
 assert(!leo_read_cache_read(&c,3,out,&b,read_one,media,-1));
 check(out,13);assert(b.calls==2);
}
static int read_run(void *p,uint64_t sector,uint32_t count,uint8_t *out) {
 Backend *b=(Backend *)p;b->calls++;b->sectors+=count;
 if(b->error){memset(out,0xDD,512);return b->error;}
 for(unsigned i=0;i<count;i++)memset(out+i*512,(unsigned)(sector+i+b->generation),512);
 return 0;
}
static void bulk_fill_is_reused_and_skips_cached_suffix() {
 leo_read_cache c;Backend b={};uint8_t out[8*512];uint32_t done=0;leo_read_cache_init(&c,1024);
 assert(!leo_read_cache_read_run(&c,16,8,out,&done,&b,read_run,media,-1));
 assert(done==8&&b.calls==1&&b.sectors==8);check(out,16);check(out+7*512,23);
 memset(out,0,sizeof(out));
 assert(!leo_read_cache_read_run(&c,16,8,out,&done,&b,read_run,media,-1));
 assert(done==8&&b.calls==1&&c.hits==8);check(out+7*512,23);
 assert(!leo_read_cache_read_run(&c,14,8,out,&done,&b,read_run,media,-1));
 assert(done==2&&b.calls==2&&b.sectors==10);check(out,14);check(out+512,15);
 assert(!leo_read_cache_read_run(&c,16,6,out,&done,&b,read_run,media,-1));
 assert(done==6&&b.calls==2);check(out,16);check(out+5*512,21);
}
static void failed_bulk_does_not_publish_and_range_does_not_read() {
 leo_read_cache c;Backend b={};uint8_t out[8*512];uint32_t done=99;leo_read_cache_init(&c,32);
 b.error=-8;assert(leo_read_cache_read_run(&c,8,8,out,&done,&b,read_run,media,-1)==-8);
 assert(done==0);b.error=0;
 assert(!leo_read_cache_read_run(&c,8,8,out,&done,&b,read_run,media,-1));
 assert(done==8&&b.calls==2);check(out+7*512,15);
 assert(leo_read_cache_read_run(&c,31,2,out,&done,&b,read_run,media,-1)==-1);
 assert(done==0&&b.calls==2);
}
static void bulk_media_failure_discards_all_cached_sectors() {
 leo_read_cache c;Backend b={};uint8_t out[8*512];uint32_t done;leo_read_cache_init(&c,1024);
 assert(!leo_read_cache_read_run(&c,16,8,out,&done,&b,read_run,media,-1));
 b.media_error=-7;memset(out,0xEE,sizeof(out));
 assert(leo_read_cache_read_run(&c,16,8,out,&done,&b,read_run,media,-1)==-7);
 assert(done==0&&b.calls==1);check(out,0xEE);
 b.media_error=0;b.generation=10;
 assert(!leo_read_cache_read_run(&c,16,8,out,&done,&b,read_run,media,-1));
 assert(done==8&&b.calls==2);check(out,26);check(out+7*512,33);
}
static void bounded_eviction_and_age_wrap_preserve_bytes() {
 leo_read_cache c;Backend b={};uint8_t out[128*512];uint32_t done;leo_read_cache_init(&c,1024);
 assert(!leo_read_cache_read_run(&c,0,128,out,&done,&b,read_run,media,-1));
 assert(done==128&&b.calls==1);check(out+127*512,127);
 assert(!leo_read_cache_read(&c,127,out,&b,read_one,media,-1));assert(b.calls==1);check(out,127);
 assert(!leo_read_cache_read(&c,0,out,&b,read_one,media,-1));assert(b.calls==2);check(out,0);
 c.clock=UINT64_MAX;
 assert(!leo_read_cache_read_run(&c,0,2,out,&done,&b,read_run,media,-1));
 assert(done==1&&b.calls==2);check(out,0);
 assert(!leo_read_cache_read_run(&c,1,1,out,&done,&b,read_run,media,-1));
 assert(done==1&&b.calls==3);check(out,1);
 assert(leo_read_cache_read_run(&c,0,129,out,&done,&b,read_run,media,-1)==-1);
 assert(done==0&&b.calls==3);
}
struct CowBackend { leo_read_cache cache; Backend disk; };
static int cow_base(void *p,uint64_t sector,uint8_t out[512]) {
 CowBackend *b=(CowBackend *)p;
 return leo_read_cache_read(&b->cache,sector,out,&b->disk,read_one,media,-1);
}
static void overlay_page_wins_over_bulk_cached_base() {
 CowBackend b={};leo_cow cow;uint8_t arena[4096],out[8*512];leo_cow_entry entries[2];uint32_t pending[1],done;
 leo_read_cache_init(&b.cache,128);
 assert(!leo_read_cache_read_run(&b.cache,16,8,out,&done,&b.disk,read_run,media,-1));
 assert(leo_cow_init(&cow,128,1,2,arena,entries,pending,&b,cow_base)==LEO_COW_OK);
 assert(leo_cow_prepare_write(&cow,17,1)==LEO_COW_OK);
 assert(b.disk.calls==1);memset(out,0xAB,512);
 assert(leo_cow_write_prepared_sector(&cow,17,out)==LEO_COW_OK);
 assert(leo_cow_overlay(&cow,16)&&leo_cow_overlay(&cow,23)&&!leo_cow_overlay(&cow,24));
 assert(leo_cow_read_sector(&cow,17,out)==LEO_COW_OK);check(out,0xAB);
 assert(leo_cow_read_sector(&cow,16,out)==LEO_COW_OK);check(out,16);
 assert(leo_cow_read_sector(&cow,23,out)==LEO_COW_OK);check(out,23);assert(b.disk.calls==1);
}
int main() {
 media_failure_discards_old_generation();
 bulk_fill_is_reused_and_skips_cached_suffix();
 failed_bulk_does_not_publish_and_range_does_not_read();
 bulk_media_failure_discards_all_cached_sectors();
 bounded_eviction_and_age_wrap_preserve_bytes();
 overlay_page_wins_over_bulk_cached_base();
 puts("read-cache tests passed");
}
