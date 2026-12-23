// Host substitutes only unavailable IOKit/media/descriptor boundaries.
// Actual wrapper routing, cache, COW and FAT extent translation are compiled.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdexcept>
#include <vector>
#include <algorithm>
#include "leo_cow.h"
#include "leo_read_cache.h"
#include "fat_locator.h"
#define REQUIRE(x) do { if(!(x)) throw std::runtime_error(#x); } while(0)
typedef uint64_t UInt64; typedef uint32_t UInt32; typedef uint8_t UInt8;
typedef size_t IOByteCount; typedef unsigned IOStorageOptions; typedef int IOReturn;
enum { kIOReturnSuccess=0,kIOReturnBadArgument=-1,kIOReturnNoSpace=-2,kIOReturnUnderrun=-3,kIOReturnNotReady=-4,kIOReturnUnsupported=-5 };
enum IODirection { kIODirectionIn=1,kIODirectionOut=2 };
#define kIOStorageOptionIsStatic 1U
#define LEO_EXTENT_CAP 4096U
#define LEO_BULK_SECTORS 128U
enum { StorageFailed=8 };
struct IOStorageAttributes { unsigned options; };
struct IOStorageCompletion { void (*action)(void *,IOReturn,UInt64); void *target; };
struct IOStorage { static void complete(IOStorageCompletion *c,IOReturn s,UInt64 n){c->action(c->target,s,n);} };
struct IOMemoryDescriptor {
 std::vector<UInt8> data; IODirection direction; unsigned fail_sector; size_t short_bytes;
 IOMemoryDescriptor(size_t n,IODirection d):data(n,0xA7),direction(d),fail_sector(UINT32_MAX),short_bytes(0){}
 size_t getLength(){return data.size();} IODirection getDirection(){return direction;}
 size_t readBytes(size_t at,void *out,size_t n){size_t take=at/512==fail_sector?std::min(n,short_bytes):n;REQUIRE(at+take<=data.size());memcpy(out,data.data()+at,take);return take;}
 size_t writeBytes(size_t at,const void *in,size_t n){REQUIRE(at+n<=data.size());memcpy(data.data()+at,in,n);return n;}
};
struct IOBufferMemoryDescriptor { UInt8 bytes[128*512]; void *getBytesNoCopy(){return bytes;} };
static void IOLockLock(int *){} static void IOLockUnlock(int *){}
static void phase(unsigned,int,int){} static void ios7leo_root_file_status(){}
template<class... T> static void IOLog(const char *,T...){}
static struct { unsigned cow_writes; } rootStatus;
static struct { uint64_t file_requests,file_sectors,file_bulk_reads,file_bulk_sectors,file_single_sectors,file_overlay_sectors; } fileStats;
struct Result { int status; UInt64 done; unsigned calls; static void finish(void *p,int s,UInt64 n){Result *r=(Result *)p;r->status=s;r->done=n;r->calls++;} };
class IOS7LeoHFSFile {
public:
 bool initialized=true,cowReady=true,faulted=false; int *mutex=nullptr;
 fl32_image image={}; fl32_extent extents[2]; leo_cow cow;
 std::vector<UInt8> arena; std::vector<leo_cow_entry> entries; std::vector<uint32_t> pending;
 leo_read_cache cache; leo_read_cache *readCache=nullptr; IOBufferMemoryDescriptor bulk_storage; IOBufferMemoryDescriptor *bulk=&bulk_storage;
 unsigned backend_calls=0,backend_sectors=0,generation=0; int error=0,media_error=0;
 explicit IOS7LeoHFSFile(unsigned capacity=8,bool cached=false):arena(capacity*4096,0xCD),entries(32),pending(capacity){
  image.magic=FL32_IMAGE_MAGIC;image.image_sectors=256;image.file_bytes=256*512;image.extent_count=1;image.card_sectors=1024;image.partition_lba=1;image.partition_sectors=1023;image.data_lba=100;
  unsigned slots=1;while(slots<capacity*2)slots<<=1;
  extents[0]={100,0,256};REQUIRE(leo_cow_init(&cow,256,capacity,slots,arena.data(),entries.data(),pending.data(),this,readCowBase)==0);
  leo_read_cache_init(&cache,256);if(cached)readCache=&cache;rootStatus.cow_writes=0;memset(&fileStats,0,sizeof(fileStats));
 }
 static UInt8 baseByte(uint64_t s,unsigned g=0){return (UInt8)(s+1+g);}
 int disk(uint64_t physical,unsigned n,uint8_t *out){
  REQUIRE(physical>=100&&physical+n<=356);backend_calls++;backend_sectors+=n;
  if(error){memset(out,0xE5,std::min(n*512U,511U));return error;}
  for(unsigned i=0;i<n;i++)memset(out+i*512,baseByte(physical-100+i,generation),512);return 0;
 }
 IOReturn readPhysical(UInt64 s,UInt8 out[512]){return disk(s,1,out);}
 IOReturn readPhysicalRun(UInt64 s,UInt32 n){return disk(s,n,bulk->bytes);}
 static int readCacheMedia(void *p){return ((IOS7LeoHFSFile *)p)->media_error;}
 static int readCowBase(void *,uint64_t,uint8_t[512]);
 static int readImageBase(void *,uint64_t,uint8_t[512]);
 static int readImageBaseRun(void *,uint64_t,uint32_t,uint8_t *);
 IOReturn readImage(UInt64,UInt8[512]);
 void cowStatus(int,bool wrote,bool){if(wrote)rootStatus.cow_writes++;}
 bool readCacheStatus(){return false;}
 IOReturn doAsyncReadWrite(IOMemoryDescriptor *,UInt64,UInt64,IOStorageAttributes *,IOStorageCompletion *);
 Result request(IOMemoryDescriptor &d,unsigned sector){Result r={999,0,0};IOStorageCompletion c={Result::finish,&r};int returned=doAsyncReadWrite(&d,sector,d.data.size()/512,nullptr,&c);if(returned){REQUIRE(r.calls==0);r.status=returned;}else REQUIRE(r.calls==1);return r;}
};
