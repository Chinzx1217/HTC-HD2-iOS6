/* leo_persist=1: changes to the root volume are kept in IOS6/HD2DATA.BIN.
 * Included into IOS7LeoHFSFile.cpp, behind initializeCow(). Without the boot
 * argument, without the file, or when anything about the file is wrong, nothing
 * here is used and the RAM overlay (leo_cow) works as before.
 *
 * Locks: `mutex` of IOS7LeoHFSFile guards everything in LeoPersistState. The
 * writer thread gives it back while it talks to the card and uses neither
 * `bulk` nor `bounce`, which belong to the readers. */
enum { PERSIST_RAM_PAGES=2048U, PERSIST_RAM_MIN=512U };
#define PERSIST_SECOND 1000000000ULL
struct LeoPersistState {
 leo_persist p;
 fl32_extent area[IOS6_LEO_PERSIST_AREAS];uint32_t areas,sectors;
 uint32_t mapBytes,usedBytes,arenaBytes,pageBytes,hashBytes,changeBytes,guardBytes;
 uint64_t started,lastRead,lastWrite,firstDirty,sealStart,startsSince;
 uint32_t starts,waiting;bool flush,settled,wasSealing;
 uint32_t sealUs,sealWorstUs,pageWorstUs,waitWorstMs,waits,guardHits,commitPages,commitMs;
 uint64_t cardNs,cardBytes,pagesBefore,commitCardNs,commitCardBytes;
 char room,work,done;                    /* only their addresses are used */
};
static IOS7LeoHFSFile *persistOwner;
static int persistMode,persistResult=-1;
static uint32_t persistMs;
extern "C" uint32_t ios6leo_springboard_starts(void);
static const char *persistWord(int r)
{
 static const char *const word[]={"ok","card error","wrong size","busy","overlay full","not an overlay file","made for another ROOTFS.HFS",
  "damaged","three starts did not settle","switched off for one start","idle","sealed file","moved on the card"};
 return r>=0&&(unsigned)r<sizeof(word)/sizeof(word[0])?word[r]:"no file";
}
int IOS7LeoHFSFile::persistPlace(LeoPersistState *s,uint32_t sector,uint32_t count,uint64_t *lba,uint32_t *run)
{
 for(uint32_t i=0;i<s->areas;++i){const fl32_extent *e=s->area+i;
  if(sector>=e->logical_lba&&sector-e->logical_lba<e->sectors){
   uint32_t in=sector-e->logical_lba;
   *lba=e->physical_lba+in;*run=e->sectors-in<count?e->sectors-in:count;
   if(*run>LEO_BULK_SECTORS)*run=LEO_BULK_SECTORS;
   return 0;
  }}
 return 1;
}
int IOS7LeoHFSFile::persistCardRead(void *cookie,uint32_t sector,uint32_t count,void *out)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)cookie;UInt8 *to=(UInt8 *)out;uint64_t lba;uint32_t run;
 while(count){
  if(persistPlace(f->persist,sector,count,&lba,&run)||ios6leo_persist_read(lba,run,to))return 1;
  sector+=run;count-=run;to+=run*512U;
 }
 return 0;
}
int IOS7LeoHFSFile::persistCardWrite(void *cookie,uint32_t sector,uint32_t count,const void *in)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)cookie;LeoPersistState *s=f->persist;
 const UInt8 *from=(const UInt8 *)in;uint64_t lba;uint32_t run,bytes=count*512U;UInt64 begin=mach_absolute_time();
 while(count){
  if(persistPlace(s,sector,count,&lba,&run)||ios6leo_persist_write(lba,run,from))return 1;
  sector+=run;count-=run;from+=run*512U;
 }
 begin=mach_absolute_time()-begin;s->cardNs+=begin;s->cardBytes+=bytes;
 if(bytes==4096U&&begin/1000U>s->pageWorstUs)s->pageWorstUs=(uint32_t)(begin/1000U);
 return 0;
}
int IOS7LeoHFSFile::persistBaseRead(void *cookie,uint32_t sector,uint32_t count,void *out)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)cookie;UInt8 *to=(UInt8 *)out;
 while(count){
  uint64_t lba=0;uint32_t run=0;
  if(fl32_translate(&f->image,f->extents,LEO_EXTENT_CAP,sector,&lba,&run)!=FL32_OK||!run)return 1;
  if(run>count)run=count;if(run>LEO_BULK_SECTORS)run=LEO_BULK_SECTORS;
  if(ios6leo_persist_read(lba,run,to))return 1;
  sector+=run;count-=run;to+=run*512U;
 }
 return 0;
}
void IOS7LeoHFSFile::persistLock(void *cookie){IOLockLock(((IOS7LeoHFSFile *)cookie)->mutex);}
void IOS7LeoHFSFile::persistUnlock(void *cookie){IOLockUnlock(((IOS7LeoHFSFile *)cookie)->mutex);}
/* While the read-ahead of start() is still there: the FAT walk of a 1 GB file
 * is several hundred sectors. */
void IOS7LeoHFSFile::persistLocate(const fl32_io *io)
{
 static const uint8_t dir[11]={'I','O','S','6',' ',' ',' ',' ',' ',' ',' '},name[11]={'H','D','2','D','A','T','A',' ','B','I','N'};
 int mode=0;if(PE_parse_boot_argn("leo_persist",&mode,sizeof(mode)))persistMode=mode;
 if(persistMode!=1&&persistMode!=2)return;
 UInt64 begin=mach_absolute_time();
 fl32_limits limits={32768U,128U,0ULL};uint32_t count=0,sectors=0;
 LeoPersistState *s=(LeoPersistState *)IOMalloc(sizeof(*s));
 fl32_work *w=(fl32_work *)IOMalloc(sizeof(*w));
 if(s&&w){
  bzero(s,sizeof(*s));
  int r=fl32_locate_file(io,&limits,w,dir,name,s->area,IOS6_LEO_PERSIST_AREAS,&count,&sectors);
  /* apart from ROOTFS.HFS, sector by sector; the card driver checks the rest */
  for(uint32_t i=0;r==FL32_OK&&i<count;++i)for(uint32_t j=0;j<image.extent_count;++j)
   if(s->area[i].physical_lba<extents[j].physical_lba+extents[j].sectors&&extents[j].physical_lba<s->area[i].physical_lba+s->area[i].sectors)r=FL32_CHAIN;
  if(r==FL32_OK){s->areas=count;s->sectors=sectors;persist=s;s=0;}
  else IOLog("Leo persist: HD2DATA.BIN not used, locator=%d; changes stay in RAM\n",r);
 }
 if(w)IOFree(w,sizeof(*w));
 if(s)IOFree(s,sizeof(*s));
 persistMs=(uint32_t)((mach_absolute_time()-begin)/1000000ULL);
}
/* CRC of the volume header and of the allocation bitmap of the base. */
bool IOS7LeoHFSFile::persistBaseId(uint32_t *id)
{
 UInt8 *b=(UInt8 *)IOMalloc(LEO_BULK_SECTORS*512U);uint32_t crc=0,left,block,n;bool ok=false;fl32_extent run[8];
 if(!b)return false;
 if(!persistBaseRead(this,2,1,b)){
  crc=leo_persist_crc(0,b,512);
  #define PERSIST_BE(p) ((uint32_t)(p)[0]<<24|(uint32_t)(p)[1]<<16|(uint32_t)(p)[2]<<8|(p)[3])
  block=PERSIST_BE(b+40)>>9;left=PERSIST_BE(b+112+12);
  for(unsigned i=0;i<8;++i){run[i].logical_lba=PERSIST_BE(b+128+i*8);run[i].sectors=PERSIST_BE(b+132+i*8);}
  #undef PERSIST_BE
  if(left<=4096U&&block&&block<=128U){
   ok=true;
   for(unsigned i=0;ok&&left&&i<8;++i){
    if(run[i].sectors>left)ok=false;
    for(uint32_t at=run[i].logical_lba*block,to=at+run[i].sectors*block;ok&&at<to;at+=n){
     n=to-at<LEO_BULK_SECTORS?to-at:LEO_BULK_SECTORS;
     if(persistBaseRead(this,at,n,b))ok=false;else crc=leo_persist_crc(crc,b,n*512U);
    }
    if(ok)left-=run[i].sectors;
   }
   if(left)ok=false;
  }
 }
 IOFree(b,LEO_BULK_SECTORS*512U);*id=crc;return ok;
}
void IOS7LeoHFSFile::persistRelease()
{
 LeoPersistState *s=persist;if(!s)return;
 persist=0;
 if(s->p.map)IOFree(s->p.map,s->mapBytes);if(s->p.used)IOFree(s->p.used,s->usedBytes);if(s->p.arena)IOFree(s->p.arena,s->arenaBytes);
 if(s->p.pages)IOFree(s->p.pages,s->pageBytes);if(s->p.hash)IOFree(s->p.hash,s->hashBytes);
 if(s->p.changes)IOFree(s->p.changes,s->changeBytes);if(s->p.guards)IOFree(s->p.guards,s->guardBytes);
 IOFree(s,sizeof(*s));
}
bool IOS7LeoHFSFile::initializePersist()
{
 LeoPersistState *s=persist;if(!s)return false;
 UInt64 begin=mach_absolute_time();uint32_t place=0,id=0,first=0,length=0;int r;
 const uint32_t spc=image.sectors_per_cluster;
 /* where the file lies, as (cluster, clusters) runs, against what the PC tool saw */
 for(uint32_t i=0;i<=s->areas;++i){
  uint32_t cluster=0,clusters=0;
  if(i<s->areas){cluster=(uint32_t)((s->area[i].physical_lba-image.data_lba)/spc)+2U;clusters=(s->area[i].sectors+spc-1U)/spc;}
  if(length&&i<s->areas&&first+length==cluster){length+=clusters;continue;}
  if(length){uint8_t le[8];for(unsigned k=0;k<4;++k){le[k]=(uint8_t)(first>>(8U*k));le[4+k]=(uint8_t)(length>>(8U*k));}place=leo_persist_crc(place,le,8);}
  first=cluster;length=clusters;
 }
 const leo_persist_io io={this,persistCardRead,persistCardWrite,persistBaseRead,persistLock,persistUnlock};
 r=(s->sectors&7U)||(image.image_sectors&7U)?LEO_PERSIST_RANGE:!persistBaseId(&id)?LEO_PERSIST_IO:
   leo_persist_probe(&s->p,&io,s->sectors>>3,image.image_sectors>>3,id,place);
 if(r==LEO_PERSIST_OK){
  const leo_persist_super *u=&s->p.super;
  uint64_t guard=((uint64_t)sane_size>>14)+(uint64_t)vm_page_free_reserved+vm_page_free_target;
  uint32_t pages=PERSIST_RAM_PAGES;
  s->mapBytes=u->volume_pages*4U;s->usedBytes=(u->slots+7U)/8U;s->guardBytes=((u->guard_count+511U)&~511U)*8U;if(!s->guardBytes)s->guardBytes=4096U;
  while(pages>PERSIST_RAM_MIN&&(uint64_t)vm_page_free_count<guard+pages+(pages>>3)+((s->mapBytes+s->usedBytes)>>12)+16U)pages>>=1;
  s->p.page_count=pages;s->p.hash_size=pages*2U;s->p.change_limit=pages*3U;
  s->arenaBytes=pages*4096U;s->pageBytes=pages*sizeof(leo_persist_page);s->hashBytes=s->p.hash_size*4U;s->changeBytes=s->p.change_limit*sizeof(leo_persist_change);
  s->p.map=(uint32_t *)IOMalloc(s->mapBytes);s->p.used=(uint8_t *)IOMalloc(s->usedBytes);s->p.arena=(uint8_t *)IOMalloc(s->arenaBytes);
  s->p.pages=(leo_persist_page *)IOMalloc(s->pageBytes);s->p.hash=(uint32_t *)IOMalloc(s->hashBytes);
  s->p.changes=(leo_persist_change *)IOMalloc(s->changeBytes);s->p.guards=(leo_persist_guard *)IOMalloc(s->guardBytes);
  r=!s->p.map||!s->p.used||!s->p.arena||!s->p.pages||!s->p.hash||!s->p.changes||!s->p.guards?LEO_PERSIST_BUSY:
    ios6leo_persist_bind(s->area,s->areas)?LEO_PERSIST_PLACE:
    leo_persist_open(&s->p,persistMode==2?LEO_PERSIST_MODE_EMPTY:LEO_PERSIST_MODE_ON);
  if(r==LEO_PERSIST_OK){
   thread_t t=THREAD_NULL;
   s->started=s->startsSince=mach_absolute_time();persistOwner=this;cowReady=true;
   IOInterruptState saved=IOSimpleLockLockDisableInterrupt(statusLock);cowStatusOwner=this;rootStatus.cow_ready=1;rootStatus.cow_cap=pages;
   IOSimpleLockUnlockEnableInterrupt(statusLock,saved);
   if(kernel_thread_start_priority(persistThread,this,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
   else{persistOwner=0;cowReady=false;r=LEO_PERSIST_BUSY;}
  }
 }
 persistResult=r;persistMs+=(uint32_t)((mach_absolute_time()-begin)/1000000ULL);
 if(r!=LEO_PERSIST_OK){
  IOLog("Leo persist: HD2DATA.BIN not used (%d, %s), %u ms; changes stay in RAM\n",r,persistWord(r),(unsigned)persistMs);
  persistRelease();return false;
 }
 IOLog("Leo persist: ON mode=%d generation=%llu volume=%u MiB slots=%u free=%u ram-pages=%u map=%u KiB areas=%u start=%u ms\n",persistMode,
  (unsigned long long)s->p.super.generation,(unsigned)(s->p.super.volume_pages>>8),(unsigned)s->p.super.slots,(unsigned)s->p.free_slots,
  (unsigned)s->p.page_count,(unsigned)(s->mapBytes>>10),(unsigned)s->areas,(unsigned)persistMs);
 return true;
}
UInt64 IOS7LeoHFSFile::volumeSectors()const{return persist?(UInt64)persist->p.super.volume_pages*8U:image.image_sectors;}
IOReturn IOS7LeoHFSFile::persistReadWrite(IOMemoryDescriptor *buffer,UInt64 block,UInt64 count,IOStorageCompletion *completion)
{
 LeoPersistState *s=persist;const bool in=buffer->getDirection()==kIODirectionIn;
 IOStorageCompletion saved=*completion;UInt64 index=0;IOReturn result=kIOReturnSuccess;UInt8 bytes[512];bool guarded=false;
 IOLockLock(mutex);if(faulted){IOLockUnlock(mutex);return kIOReturnNotReady;}
 if(in){fileStats.file_requests++;s->lastRead=mach_absolute_time();}
 while(result==kIOReturnSuccess&&index<count){
  uint32_t sector=(uint32_t)(block+index),most=count-index>LEO_BULK_SECTORS?LEO_BULK_SECTORS:(uint32_t)(count-index),run=1,at=0;
  IOByteCount offset=(IOByteCount)index*512U;
  if(!in){
   if(buffer->readBytes(offset,bytes,512)!=512){result=kIOReturnUnderrun;break;}
   int r=leo_persist_write(&s->p,sector,bytes);
   if(r==LEO_PERSIST_BUSY){                /* RAM is full: wait until the writer has put some pages on the card */
    UInt64 begin=mach_absolute_time();
    s->waiting++;s->waits++;IOLockWakeup(mutex,&s->work,false);
    (void)IOLockSleep(mutex,&s->room,THREAD_UNINT);
    uint32_t ms=(uint32_t)((mach_absolute_time()-begin)/1000000ULL);if(ms>s->waitWorstMs)s->waitWorstMs=ms;
    continue;
   }
   if(r==LEO_PERSIST_GUARDED){guarded=!s->guardHits++;result=kIOReturnNotPermitted;}
   else if(r!=LEO_PERSIST_OK)result=r==LEO_PERSIST_FULL?kIOReturnNoSpace:kIOReturnIOError;
   else{index++;s->lastWrite=mach_absolute_time();if(!s->firstDirty)s->firstDirty=s->lastWrite;}
   continue;
  }
  const uint8_t *ram=0,*output=(const uint8_t *)(bulk?bulk->getBytesNoCopy():bytes);uint64_t lba=0;uint32_t next=0;
  switch(leo_persist_find(&s->p,sector,bulk?most:1U,&run,&at,&ram)){
  case LEO_PERSIST_IN_RAM:output=ram;fileStats.file_overlay_sectors++;break;
  case LEO_PERSIST_IN_ZERO:bzero((void *)output,run*512U);break;
  case LEO_PERSIST_IN_FILE:
   if(persistPlace(s,at,run,&lba,&next)){result=kIOReturnIOError;break;}
   run=next;
   if(run==1U){result=readPhysical(lba,bytes);output=bytes;}
   else result=readPhysicalRun(lba,run);
   break;
  case LEO_PERSIST_IN_BASE:
   if(fl32_translate(&image,extents,LEO_EXTENT_CAP,at,&lba,&next)!=FL32_OK||!next){result=kIOReturnIOError;break;}
   if(run>next)run=next;
   if(run==1U){result=readImage(at,bytes);output=bytes;fileStats.file_single_sectors++;}
   else if(readCache){uint32_t got=run;result=(IOReturn)leo_read_cache_read_run(readCache,at,run,(uint8_t *)output,&got,this,readImageBaseRun,readCacheMedia,(int)kIOReturnBadArgument);run=got;}
   else result=(IOReturn)readImageBaseRun(this,at,run,(uint8_t *)output);
   break;
  }
  if(result!=kIOReturnSuccess){faulted=true;break;}
  if(!run||buffer->writeBytes(offset,output,(IOByteCount)run*512U)!=run*512U){result=kIOReturnUnderrun;break;}
  index+=run;
 }
 if(in)fileStats.file_sectors+=index;
 cow.used=cow.dirty=s->p.open_pages+s->p.sealed_pages;
 cowStatus(result,!in&&index,false);
 IOLockUnlock(mutex);
 if(guarded)IOLog("Leo persist: write into a sealed file refused, sector %llu\n",(unsigned long long)(block+index));
 if(faulted)phase(StorageFailed,0,result);
 IOStorage::complete(&saved,result,index*512U);return kIOReturnSuccess;
}
void IOS7LeoHFSFile::persistThread(void *owner,wait_result_t){((IOS7LeoHFSFile *)owner)->persistLoop();}
/* Commits after 5 quiet seconds, or 30 seconds after the first change. Between
 * two pages it sleeps, longer while something is being read, so Wi-Fi, touch
 * and sound keep the processor and the card. Only a writer that waits for room,
 * or switching off, makes it go at full speed. */
void IOS7LeoHFSFile::persistLoop()
{
 LeoPersistState *s=persist;leo_persist *p=&s->p;bool told=false;
 IOLockLock(mutex);
 for(;;){
  UInt64 now=mach_absolute_time();const bool dirty=p->open_pages||p->change_count;
  if(dirty&&!s->firstDirty)s->firstDirty=now;
  if(!p->sealing&&dirty&&(s->flush||now-s->lastWrite>=5U*PERSIST_SECOND||now-s->firstDirty>=30U*PERSIST_SECOND)){
   /* before the step below gives the lock away: what is written then is a new first change */
   UInt64 begin=mach_absolute_time();if(leo_persist_seal(p)==LEO_PERSIST_OK){s->firstDirty=0;s->wasSealing=true;s->sealStart=begin;}
   s->sealUs=(uint32_t)((mach_absolute_time()-begin)/1000U);if(s->sealUs>s->sealWorstUs)s->sealWorstUs=s->sealUs;
  }
  const uint64_t commits=p->commits;
  const int r=leo_persist_step(p,s->waiting||s->flush||p->open_pages>p->page_count/2U);
  if(p->sealing&&!s->wasSealing){            /* step() sealed: it does nothing else in that call */
   s->firstDirty=0;s->sealStart=mach_absolute_time();}
  s->wasSealing=p->sealing!=0;
  if(s->waiting){s->waiting=0;IOLockWakeup(mutex,&s->room,false);}
  if(p->commits!=commits){
   uint32_t pages=(uint32_t)(p->pages_written-s->pagesBefore),ms=(uint32_t)((mach_absolute_time()-s->sealStart)/1000000ULL);
   uint64_t ns=s->cardNs-s->commitCardNs,bytes=s->cardBytes-s->commitCardBytes;
   s->pagesBefore=p->pages_written;s->commitCardNs=s->cardNs;s->commitCardBytes=s->cardBytes;s->commitPages=pages;s->commitMs=ms;
   if(p->commits<=5U||pages>=256U||s->sealUs>10000U){
    uint64_t number=p->commits;uint32_t seal=s->sealUs,worst=s->pageWorstUs;
    IOLockUnlock(mutex);
    IOLog("Leo persist: commit %llu pages=%u in %u ms, card %u KiB/s, worst page %u us, seal held the disk %u us\n",(unsigned long long)number,(unsigned)pages,
     (unsigned)ms,ns?(unsigned)(bytes*1000000ULL/1024ULL*1000ULL/ns):0U,(unsigned)worst,(unsigned)seal);
    IOLockLock(mutex);
   }
   continue;
  }
  if(r==LEO_PERSIST_IO&&!told){
   told=true;IOLockUnlock(mutex);IOLog("Leo persist: card error, nothing more is kept from this start; the last commit stays valid\n");IOLockLock(mutex);
   continue;
  }
  if(r==LEO_PERSIST_IDLE||r==LEO_PERSIST_IO){
   if(s->flush){
    if(r==LEO_PERSIST_IDLE&&!s->settled){s->settled=true;IOLockUnlock(mutex);(void)leo_persist_settled(p);IOLockLock(mutex);continue;}
    s->flush=false;IOLockWakeup(mutex,&s->done,false);
   }
   uint32_t starts=ios6leo_springboard_starts();
   if(starts!=s->starts){s->starts=starts;s->startsSince=now;}
   if(r==LEO_PERSIST_IDLE&&!s->settled&&starts&&now-s->started>=120U*PERSIST_SECOND&&now-s->startsSince>=90U*PERSIST_SECOND){
    s->settled=true;IOLockUnlock(mutex);int failed=leo_persist_settled(p);
    IOLog("Leo persist: this start counts as good%s\n",failed?", but that could not be written":"");IOLockLock(mutex);continue;
   }
   AbsoluteTime deadline;clock_interval_to_deadline(1000,kMillisecondScale,&deadline);
   if(!s->waiting&&!s->flush)(void)IOLockSleepDeadline(mutex,&s->work,deadline,THREAD_UNINT);
   continue;
  }
  if(!s->waiting&&!s->flush){
   const uint32_t pause=now-s->lastRead<PERSIST_SECOND/10U?20U:5U;
   IOLockUnlock(mutex);IOSleep(pause);IOLockLock(mutex);
  }
 }
}
/* Switching off: everything the file system has written goes onto the card. */
void IOS7LeoHFSFile::persistFlush()
{
 LeoPersistState *s=persist;UInt64 begin=mach_absolute_time();uint32_t left;AbsoluteTime deadline;
 clock_interval_to_deadline(40,kSecondScale,&deadline);
 IOLockLock(mutex);s->flush=true;IOLockWakeup(mutex,&s->work,false);
 while(s->flush&&IOLockSleepDeadline(mutex,&s->done,deadline,THREAD_UNINT)!=THREAD_TIMED_OUT){}
 left=s->p.open_pages+s->p.sealed_pages;IOLockUnlock(mutex);
 IOLog("Leo persist: flush for switching off %u ms, pages not kept=%u\n",(unsigned)((mach_absolute_time()-begin)/1000000ULL),(unsigned)left);
}
extern "C" void ios6leo_persist_flush(void){if(persistOwner)persistOwner->persistFlush();}
void IOS7LeoHFSFile::persistText(char *out,unsigned cap)
{
 LeoPersistState *s=persist;IOLockLock(mutex);const leo_persist *p=&s->p;
 snprintf(out,cap,"persist on, generation=%llu commits=%llu ram=%u+%u/%u free=%u/%u settled=%u broken=%u start=%u ms\n"
  "last commit pages=%u %u ms, card %u KiB/s, worst page %u us, seal worst %u us, waits=%u worst %u ms, sealed-file writes refused=%u\n",
  (unsigned long long)p->super.generation,(unsigned long long)p->commits,(unsigned)p->open_pages,(unsigned)p->sealed_pages,(unsigned)p->page_count,
  (unsigned)p->free_slots,(unsigned)p->super.slots,s->settled?1U:0U,(unsigned)p->broken,(unsigned)persistMs,(unsigned)s->commitPages,(unsigned)s->commitMs,
  s->cardNs?(unsigned)(s->cardBytes*1000000ULL/1024ULL*1000ULL/s->cardNs):0U,(unsigned)s->pageWorstUs,(unsigned)s->sealWorstUs,(unsigned)s->waits,
  (unsigned)s->waitWorstMs,(unsigned)s->guardHits);
 IOLockUnlock(mutex);
}
extern "C++" void ios6leo_persist_command(char *out,unsigned cap)
{
 if(persistOwner)persistOwner->persistText(out,cap);
 else snprintf(out,cap,"persist off, leo_persist=%d, result %d (%s)\n",persistMode,persistResult,persistMode?persistWord(persistResult):"boot argument not set");
}
