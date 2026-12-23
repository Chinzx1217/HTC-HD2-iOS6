#if defined(BOARD_CONFIG_QSD8250_LEO)
/* Genuine Leo SDCC2: ordinary raw media read-only; private owned-log writes only.
 * No DMA or SDCC IRQ registration. */
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOCatalogue.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSUnserialize.h>
#include <kern/debug.h>
#include <pexpert/pexpert.h>
#include "leo_sdcc.h"
#include "fat_locator.h"
#include "IOS6LeoProcComm.h"
#include "IOS7LeoSDLog.h"
#include "IOS7LabSDProtocol.h"
#include "IOS7LabStoragePersonalities.h"
#include "IOS7LeoIOStats.h"
extern "C" {
#include <mach/mach_time.h>
}
class IOS7LeoSDCC2;
struct ios7leo_sd_log_capability {
 IOS7LeoSDCC2 *owner;
 struct ios7leo_sd_log_extent extents[IOS7LEO_SD_LOG_MAX_EXTENTS];
 uint32_t extent_count,next_sector,first_verified;
 uint8_t nonce[16];
};
/* Single owned log for boot lifetime; compare opaque handles before dereference. */
static ios7leo_sd_log_capability *boundLogCapability;
/* Single SDCC2 instance; updated under its mutex, read unlocked by the logger. */
static struct ios7leo_io_stats ioStats;
class IOS7LeoSDCC2 : public IOBlockStorageDevice {
 OSDeclareDefaultStructors(IOS7LeoSDCC2)
 IOMemoryDescriptor *mmio[4];IOMemoryMap *maps[4];volatile UInt32 *regs[4];
 IOLock *mutex;struct leo_sd_card card;bool initialized;
 uint32_t *chunk; /* LEO_SD_MULTI_MAX*512 bytes, used under mutex */
 /* Read-ahead for sequential single-sector requests (FAT walks): one CMD18
  * of LEO_SD_AHEAD sectors, later sectors served from it. Under mutex. */
 uint32_t *ahead;UInt64 aheadBase,lastSingle;UInt32 aheadCount;bool aheadOn;
 static uint32_t readMMIO(void *,unsigned,unsigned);
 static void readFIFO(void *,uint32_t *,unsigned);
 static void writeMMIO(void *,unsigned,unsigned,uint32_t);
 static uint64_t nowNS(void *);
 static int delayUS(void *,uint32_t);
 static void clockMask(void *,uint32_t mask,uint32_t bits){(void)ios6leo_clock_mask(mask,bits);}
 static int rpc(void *,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){return ios6leo_proc_comm(cmd,a,b,status);}
 static IOReturn convert(int);
public:
 virtual bool init(OSDictionary *properties=0);
 virtual bool start(IOService *provider);
 void failurePanic(const char *reason);
 virtual void free();
 virtual IOReturn doAsyncReadWrite(IOMemoryDescriptor *,UInt64,UInt64,IOStorageAttributes *,IOStorageCompletion *);
 virtual IOReturn doEjectMedia(){return kIOReturnUnsupported;}
 virtual IOReturn doFormatMedia(UInt64){return kIOReturnUnsupported;}
 virtual UInt32 doGetFormatCapacities(UInt64 *,UInt32)const{return 0;}
 virtual IOReturn doLockUnlockMedia(bool){return kIOReturnUnsupported;}
 virtual IOReturn doSynchronizeCache(){return kIOReturnUnsupported;}
 virtual char *getVendorString();virtual char *getProductString();
 virtual char *getRevisionString();virtual char *getAdditionalDeviceInfoString();
 virtual IOReturn reportBlockSize(UInt64 *);
 virtual IOReturn reportMaxValidBlock(UInt64 *);
 virtual IOReturn reportEjectability(bool *);
 virtual IOReturn reportLockability(bool *);
 virtual IOReturn reportRemovability(bool *);
 virtual IOReturn reportMediaState(bool *,bool *);
 virtual IOReturn reportPollRequirements(bool *,bool *);
 virtual IOReturn reportWriteProtection(bool *);
 int describeLog(struct ios7leo_sd_log_info *);
 int bindLog(const struct ios7leo_sd_log_extent *,uint32_t,uint32_t,const uint8_t [16],ios7leo_sd_log_capability **);
 int writeLog(ios7leo_sd_log_capability *,uint32_t,const uint8_t [512]);
 static int slotRead(void *,uint64_t,uint8_t [512]);
 int slotOpen(unsigned,const uint8_t *,const uint8_t *,uint32_t *,int *);
 int slotWrite(unsigned,uint32_t,const uint8_t *);
 int slotFetch(unsigned,uint32_t,uint8_t *);
 void speed(uint32_t [8]);
};
#define LEO_SD_AHEAD 32U
/* Speed counters for ios6leo_sd_speed; single instance, updated under mutex. */
static uint32_t speedAheadHits,speedAheadFills,speedModes;
/* USB push slot: one existing file whose own sectors may be overwritten in
 * place. No directory or FAT sector is ever written. Guarded by the mutex. */
#define LEO_SLOT_EXTENTS 256U
static IOS7LeoSDCC2 *slotDevice;
/* Two slots: 0 = USB push and HD2WIFI.CFG, 1 = HD2SAVE.BIN only. Separate, so
 * that opening one can never redirect a write that is meant for the other. */
static struct fl32_extent slotExtents[2][LEO_SLOT_EXTENTS];
static uint32_t slotCount[2],slotSectors[2];
OSDefineMetaClassAndStructors(IOS7LeoSDCC2,IOBlockStorageDevice)
uint32_t IOS7LeoSDCC2::readMMIO(void *opaque,unsigned region,unsigned offset)
{
 IOS7LeoSDCC2 *s=(IOS7LeoSDCC2 *)opaque;
 __asm__ __volatile__("dsb sy":::"memory");UInt32 value=s->regs[region][offset/4];__asm__ __volatile__("dsb sy":::"memory");return value;
}
/* `words` reads of the data FIFO with one barrier pair around the burst
 * instead of one pair per word. The registers are mapped kIOMapInhibitCache,
 * which this pmap enters as strongly-ordered memory (osfmk/arm/pmap.c
 * pmap_set_cache_attributes, template 0): such reads happen once each, in
 * program order and never speculatively, so consecutive reads of the same
 * FIFO register need no barrier between them; the stores go to ordinary
 * memory whose ordering against the FIFO does not matter. The pair kept
 * here orders the burst against the status read before and after it. */
void IOS7LeoSDCC2::readFIFO(void *opaque,uint32_t *out,unsigned words)
{
 volatile UInt32 *fifo=((IOS7LeoSDCC2 *)opaque)->regs[LEO_SDCC]+0x80U/4U;
 __asm__ __volatile__("dsb sy":::"memory");
 for(unsigned i=0;i<words;++i)out[i]=*fifo;
 __asm__ __volatile__("dsb sy":::"memory");
}
void IOS7LeoSDCC2::writeMMIO(void *opaque,unsigned region,unsigned offset,uint32_t value)
{
 IOS7LeoSDCC2 *s=(IOS7LeoSDCC2 *)opaque;
 __asm__ __volatile__("dsb sy":::"memory");s->regs[region][offset/4]=value;__asm__ __volatile__("dsb sy":::"memory");
}
uint64_t IOS7LeoSDCC2::nowNS(void *){return mach_absolute_time();}
int IOS7LeoSDCC2::delayUS(void *,uint32_t us)
{
 UInt64 start=mach_absolute_time(),limit=(UInt64)us*1000U;
 /* Uses actual GPT->ns clock, not a guessed CPU frequency/IODelay loop. */
 for(unsigned n=0;n<5000000U;++n){if(mach_absolute_time()-start>=limit)return 1;}
 return 0;
}
IOReturn IOS7LeoSDCC2::convert(int result)
{
 if(result==LEO_SD_OK)return kIOReturnSuccess;
 if(result==LEO_SD_TIMEOUT||result==LEO_SD_RPC_UNCERTAIN)return kIOReturnTimeout;
 if(result==LEO_SD_ARGUMENT)return kIOReturnBadArgument;
 if(result==LEO_SD_FAULTED||result==LEO_SD_RPC_BUSY)return kIOReturnNotReady;
 if(result==LEO_SD_SHORT)return kIOReturnUnderrun;
 return kIOReturnIOError;
}
bool IOS7LeoSDCC2::init(OSDictionary *properties)
{
 for(unsigned i=0;i<4;++i){mmio[i]=0;maps[i]=0;regs[i]=0;}
 mutex=0;initialized=false;chunk=0;ahead=0;aheadBase=lastSingle=0;aheadCount=0;aheadOn=false;
 struct leo_sd_io io={this,readMMIO,writeMMIO,nowNS,delayUS,3000000U,rpc,clockMask,readFIFO};leo_sd_init(&card,&io);
 return IOBlockStorageDevice::init(properties);
}
bool IOS7LeoSDCC2::start(IOService *provider)
{
 if(!IOBlockStorageDevice::start(provider))return false;
 if(!ios6leo_proc_comm_init())return false;
 const UInt32 physical[4]={0xa0400000U,0x00100000U,0xac100000U,0xa8600000U};
 card.stage=100;mutex=IOLockAlloc();if(!mutex)return false;
 for(unsigned i=0;i<4;++i){
  card.stage=101+i;
  mmio[i]=IOMemoryDescriptor::withPhysicalAddress(physical[i],4096,kIODirectionInOut);
  if(!mmio[i])return false;
  maps[i]=mmio[i]->map(kIOMapInhibitCache);if(!maps[i])return false;
  regs[i]=(volatile UInt32 *)maps[i]->getVirtualAddress();if(!regs[i])return false;
 }
 IOLog("Leo SDCC2: init read-only 144kHz one-bit begin\n");
 IOLockLock(mutex);
 int result=leo_sd_start(&card);UInt8 sector[512];
 if(result==LEO_SD_OK)result=leo_sd_read_sector(&card,0,sector);
 if(result==LEO_SD_OK)result=leo_sd_transfer_clock(&card,sector);
 IOLockUnlock(mutex);
 IOLog("Leo SDCC2: requested-clock=%uHz selector=%u CSD-max=%uHz slow-read0=%u fast-read0=%u result=%d\n",
  (unsigned)card.requested_clock_hz,(unsigned)card.requested_selector,(unsigned)card.csd_transfer_hz,
  (unsigned)card.slow_read0_ok,(unsigned)card.fast_read0_verified,result);
 if(result!=LEO_SD_OK){
  IOLog("Leo SDCC2: error=%d stage=%u command=%u status=%08x rpc=%u uncertain=%u\n",
   result,card.stage,card.command,card.status,card.rpc_status,(unsigned)card.rpc_uncertain);
  panic("Leo SDCC2 init/read0 error=%d stage=%u cmd=%u status=%08x RPC=%u arg=%08x:%08x reply=%08x uncertain=%u",
   result,card.stage,card.command,card.status,card.last_rpc_command,card.last_rpc_arg1,card.last_rpc_arg2,card.rpc_status,(unsigned)card.rpc_uncertain);
  return false;
 }
 UInt32 checksum=2166136261U;
 for(unsigned i=0;i<512;++i){checksum^=sector[i];checksum*=16777619U;}
 IOLog("Leo SDCC2: CID=%08x:%08x:%08x:%08x CSD=%08x:%08x:%08x:%08x\n",
  card.cid[0],card.cid[1],card.cid[2],card.cid[3],card.csd[0],card.csd[1],card.csd[2],card.csd[3]);
 IOLog("Leo SDCC2: sectors=%llu SDHC=%u CSD-WP=%u sector0-FNV=%08x MBRsig=%02x%02x readonly=1\n",
  (unsigned long long)card.sectors,(unsigned)card.high_capacity,(unsigned)card.csd_write_protected,
  checksum,(unsigned)sector[510],(unsigned)sector[511]);
 /* CMD18 read path, enabled only after a read-back self-test against
  * single-block reads; if rejected, the card is re-initialised along the
  * proven boot path and stays on single-block reads. */
 chunk=(uint32_t *)IOMalloc(LEO_SD_MULTI_MAX*512U);if(!chunk)return false;
 /* leo_sd_wide: bit 0 = 4-bit data bus (with the 16-word FIFO burst), bit 1 =
  * read-ahead for sequential single-sector requests. Default 3;
  * leo_sd_wide=0 keeps the driver exactly on its earlier 1-bit behaviour. */
 int modes=3;(void)PE_parse_boot_argn("leo_sd_wide",&modes,sizeof(modes));
 speedModes=(uint32_t)modes&3U;
 IOLockLock(mutex);card.wide_enable=(modes&1)?1:0;if(!card.wide_enable)card.wide_result=LEO_SD_WIDE_DISABLED;IOLockUnlock(mutex);
 if(card.fast_read0_verified){
  uint32_t *reference=(uint32_t *)IOMalloc(16U*512U);
  IOLockLock(mutex);int fast=reference?leo_sd_fast_setup(&card,reference,chunk,16U):LEO_SD_NO_MEMORY;IOLockUnlock(mutex);
  if(reference)IOFree(reference,16U*512U);
  ioStats.sd_fast_status=fast;ioStats.sd_fast_result=(uint32_t)card.fast_result;
  ioStats.sd_multi_ok=(uint32_t)card.multi_block_ok;ioStats.sd_restarts=card.restarts;
  ioStats.sd_last_multi_error=card.last_multi_error;ioStats.sd_diag_status=card.diag_status;
  ioStats.sd_diag_words=card.diag_words;ioStats.sd_diag_left=card.diag_left;ioStats.sd_diag_stop=card.diag_stop;
  IOLog("Leo SDCC2 CMD18: status=%d multi=%u rejected=%x restarts=%u cmd18-error=%d diag-status=%08x words=%u left=%u cmd12=%d stage=%u clock=%u width=%u wide=%d\n",
   fast,(unsigned)card.multi_block_ok,(unsigned)card.fast_result,(unsigned)card.restarts,card.last_multi_error,
   (unsigned)card.diag_status,(unsigned)card.diag_words,(unsigned)card.diag_left,card.diag_stop,(unsigned)card.stage,
   (unsigned)card.requested_clock_hz,(unsigned)card.bus_width,card.wide_result);
  /* Panic text avoids '=' and '@'-like glyphs the panic font cannot draw. */
  if(card.faulted)panic("Leo SDCC2 CMD18 setup error %d stage %u cmd %u status %08x rejected %u restarts %u diag %08x words %u left %u",
   fast,card.stage,card.command,card.status,(unsigned)card.fast_result,(unsigned)card.restarts,
   (unsigned)card.diag_status,(unsigned)card.diag_words,(unsigned)card.diag_left);
 }
 /* wide: 0 active, 1 boot-arg off, 2 not tried, 3 SCR read, 4 card has no
  * 4-bit, 5 ACMD6, 6 controller read-back, 7 4-bit read error, 8 4-bit data
  * mismatch, 9 runtime fallback, 10 test sectors too uniform. */
 IOLog("Leo SDCC2 bus: width=%u clock=%uHz selftest=%s wide=%d wide-error=%d wide-status=%08x SCR=%08x:%08x full-bursts=%u multi=%u leo_sd_wide=%d\n",
  (unsigned)card.bus_width,(unsigned)card.requested_clock_hz,
  card.bus_width==4U?"4bit-pass":card.multi_block_ok?"cmd18-pass":"single-block",
  card.wide_result,card.wide_error,(unsigned)card.wide_status,(unsigned)card.scr[0],(unsigned)card.scr[1],
  (unsigned)card.full_bursts,(unsigned)card.multi_block_ok,modes);
 if(modes&2){ahead=(uint32_t *)IOMalloc(LEO_SD_AHEAD*512U);aheadOn=ahead!=0;}
 initialized=true;slotDevice=this;
 /* Touch attention line GPIO 92: input + pull-up + 8 mA through TLMM
  * (proc_comm 37, same encoding as the SD pins above), as HTC Leo Linux does.
  * Without it the line floats low and the Type2A controller is read for its
  * ID instead of 0x5A touch packets (proven on hardware by leo-touchdiag).
  * All native clients share the broker; a failure is logged, not fatal. */
 {
  const uint32_t cfg=(92U<<4)|(0U<<14)|(3U<<15)|(3U<<17);
  uint32_t a=cfg,b=0U;
  IOLockLock(mutex);int r=leo_sd_rpc(&card,37U,&a,&b);IOLockUnlock(mutex);
  IOLog("Leo TLMM: GPIO92 input pull-up 8mA cfg=%05x result=%d rpc=%u\n",(unsigned)cfg,r,(unsigned)card.rpc_status);
 }
 return true;
}
void IOS7LeoSDCC2::failurePanic(const char *reason)
{panic("Leo SDCC2 mandatory startup %s stage=%u cmd=%u status=%08x RPC=%u arg=%08x:%08x reply=%08x uncertain=%u",
 reason,card.stage,card.command,card.status,card.last_rpc_command,card.last_rpc_arg1,card.last_rpc_arg2,card.rpc_status,(unsigned)card.rpc_uncertain);}
void IOS7LeoSDCC2::free()
{
 /* No mailbox/controller reset after uncertain completion; only owned mappings freed. */
 for(unsigned i=0;i<4;++i){if(maps[i])maps[i]->release();if(mmio[i])mmio[i]->release();}
 if(chunk)IOFree(chunk,LEO_SD_MULTI_MAX*512U);
 if(ahead)IOFree(ahead,LEO_SD_AHEAD*512U);
 if(mutex)IOLockFree(mutex);IOBlockStorageDevice::free();
}
IOReturn IOS7LeoSDCC2::doAsyncReadWrite(IOMemoryDescriptor *buffer,UInt64 block,UInt64 count,
 IOStorageAttributes *attributes,IOStorageCompletion *completion)
{
 UInt64 bytes=0;
 if(!buffer||!completion||!completion->action||!initialized||!chunk||
  !ios7lab_sd_request_range(card.sectors,block,count,buffer->getLength(),&bytes))return kIOReturnBadArgument;
 if(buffer->getDirection()!=kIODirectionIn)return kIOReturnNotWritable;
 if(attributes&&(attributes->options&~(IOStorageOptions)kIOStorageOptionIsStatic))return kIOReturnUnsupported;
 IOStorageCompletion saved=*completion;UInt64 completed=0;IOReturn result=kIOReturnSuccess;
 IOLockLock(mutex);
 if(card.faulted){IOLockUnlock(mutex);return kIOReturnNotReady;}
 UInt64 begin=mach_absolute_time();
 /* Single-sector requests that follow each other (FAT and directory walks)
  * cost one CMD17 with its settle delays and card access time each. The
  * second one in a row reads LEO_SD_AHEAD sectors with one CMD18 instead and
  * the following requests are copied from that window. Ordinary media is
  * read-only; the two private write paths drop the window if they hit it. */
 bool served=false;
 if(count==1&&aheadOn){
  if(aheadCount&&block>=aheadBase&&block-aheadBase<aheadCount){
   if(buffer->writeBytes(0,ahead+128U*(UInt32)(block-aheadBase),512U)!=512U)result=kIOReturnUnderrun;else completed=512U;
   served=true;speedAheadHits++;
  }else if(block==lastSingle+1&&card.multi_block_ok&&card.sectors-block>=LEO_SD_AHEAD+256U){
   aheadCount=0;
   int r=leo_sd_read_sectors(&card,block,LEO_SD_AHEAD,ahead);
   if(r==LEO_SD_OK){
    aheadBase=block;aheadCount=LEO_SD_AHEAD;speedAheadFills++;
    if(buffer->writeBytes(0,ahead,512U)!=512U)result=kIOReturnUnderrun;else completed=512U;
   }else result=convert(r);
   served=true;
  }
  lastSingle=block;
 }
 /* Up to LEO_SD_MULTI_MAX sectors per card transfer (CMD18 when enabled). */
 for(UInt64 i=0;!served&&i<count;){
  UInt32 n=count-i>LEO_SD_MULTI_MAX?LEO_SD_MULTI_MAX:(UInt32)(count-i);
  result=convert(leo_sd_read_sectors(&card,block+i,n,chunk));if(result!=kIOReturnSuccess)break;
  if(buffer->writeBytes((IOByteCount)completed,chunk,n*512U)!=n*512U){result=kIOReturnUnderrun;break;}
  completed+=n*512U;i+=n;
 }
 ioStats.sd_requests++;ioStats.sd_sectors+=completed/512U;ioStats.sd_busy_ns+=mach_absolute_time()-begin;
 ioStats.sd_multi_reads=card.multi_reads;ioStats.sd_multi_failures=card.multi_failures;
 ioStats.sd_multi_ok=(uint32_t)card.multi_block_ok;ioStats.sd_last_multi_error=card.last_multi_error;
 ioStats.sd_restarts=card.restarts;ioStats.sd_diag_status=card.diag_status;ioStats.sd_diag_words=card.diag_words;
 ioStats.sd_diag_left=card.diag_left;ioStats.sd_diag_stop=card.diag_stop;
 IOLockUnlock(mutex);IOStorage::complete(&saved,result,completed);return kIOReturnSuccess;
}
/* Speed counters for a debug command. Sampled without the lock (diagnostic).
 * out[0] data bus width (1 or 4)
 * out[1] requested card clock in Hz
 * out[2] sectors delivered by ordinary reads (low 32 bits)
 * out[3] time spent in those reads, ms (wall time under the driver lock)
 * out[4] last CMD18 error (leo_sd_result, as uint32; 0 = none)
 * out[5] fallback reason (enum leo_sd_wide: 0 = 4-bit active, 1 boot-arg
 *        off, 2 not tried, 3 SCR, 4 card has no 4-bit, 5 ACMD6, 6 controller
 *        read-back, 7 4-bit read error, 8 4-bit data mismatch, 9 runtime
 *        fallback to 1-bit, 10 test sectors too uniform)
 * out[6] flags: bit0 CMD18 on, bit1 4-bit requested, bit2 read-ahead on,
 *        bit3 card faulted, bits 8-15 restarts, bits 16-31 CMD18 failures
 * out[7] single-sector requests served from the read-ahead window */
extern "C" void ios6leo_sd_speed(uint32_t out[8])
{
 if(!out)return;
 for(unsigned i=0;i<8;++i)out[i]=0;
 IOS7LeoSDCC2 *device=slotDevice;if(!device)return;
 device->speed(out);
}
void IOS7LeoSDCC2::speed(uint32_t out[8])
{
 uint32_t restarts=card.restarts>255U?255U:card.restarts;
 uint64_t failures=ioStats.sd_multi_failures>65535U?65535U:ioStats.sd_multi_failures;
 out[0]=card.bus_width;out[1]=card.requested_clock_hz;
 out[2]=(uint32_t)ioStats.sd_sectors;out[3]=(uint32_t)(ioStats.sd_busy_ns/1000000ULL);
 out[4]=(uint32_t)card.last_multi_error;out[5]=(uint32_t)card.wide_result;
 out[6]=(card.multi_block_ok?1U:0U)|((speedModes&1U)?2U:0U)|(aheadOn?4U:0U)|(card.faulted?8U:0U)|
        (restarts<<8)|((uint32_t)failures<<16);
 out[7]=speedAheadHits;
}
extern "C" void ios7leo_sd_io_snapshot(struct ios7leo_io_stats *out)
{
 if(!out)return;
 out->sd_requests=ioStats.sd_requests;out->sd_sectors=ioStats.sd_sectors;out->sd_busy_ns=ioStats.sd_busy_ns;
 out->sd_multi_reads=ioStats.sd_multi_reads;out->sd_multi_failures=ioStats.sd_multi_failures;
 out->sd_restarts=ioStats.sd_restarts;out->sd_multi_ok=ioStats.sd_multi_ok;
 out->sd_fast_result=ioStats.sd_fast_result;out->sd_fast_status=ioStats.sd_fast_status;
 out->sd_last_multi_error=ioStats.sd_last_multi_error;out->sd_diag_status=ioStats.sd_diag_status;
 out->sd_diag_words=ioStats.sd_diag_words;out->sd_diag_left=ioStats.sd_diag_left;out->sd_diag_stop=ioStats.sd_diag_stop;
}
char *IOS7LeoSDCC2::getVendorString(){static char t[]="HTC";return t;}
char *IOS7LeoSDCC2::getProductString(){static char t[]="Leo SDCC2 SD";return t;}
char *IOS7LeoSDCC2::getRevisionString(){static char t[]="PIO RO";return t;}
char *IOS7LeoSDCC2::getAdditionalDeviceInfoString(){static char t[]="QSD8250 GPIO62-67 GP6";return t;}
IOReturn IOS7LeoSDCC2::reportBlockSize(UInt64 *v){if(!v)return kIOReturnBadArgument;*v=512;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportMaxValidBlock(UInt64 *v){if(!v||!initialized)return kIOReturnNotReady;*v=card.sectors-1;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportEjectability(bool *v){if(!v)return kIOReturnBadArgument;*v=false;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportLockability(bool *v){if(!v)return kIOReturnBadArgument;*v=false;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportRemovability(bool *v){if(!v)return kIOReturnBadArgument;*v=true;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportMediaState(bool *present,bool *changed)
{
 if(!present||!changed)return kIOReturnBadArgument;
 IOLockLock(mutex);*present=initialized&&!card.faulted;*changed=false;IOLockUnlock(mutex);
 /* Presence derives from successful protocol, not a claimed GPIO153 measurement.
  * Runtime transport errors latch unavailable; insertion/hotplug is unsupported. */
 return kIOReturnSuccess;
}
IOReturn IOS7LeoSDCC2::reportPollRequirements(bool *required,bool *expensive)
{if(!required||!expensive)return kIOReturnBadArgument;*required=false;*expensive=false;return kIOReturnSuccess;}
IOReturn IOS7LeoSDCC2::reportWriteProtection(bool *v){if(!v)return kIOReturnBadArgument;*v=true;return kIOReturnSuccess;}
int IOS7LeoSDCC2::describeLog(struct ios7leo_sd_log_info *info)
{
 if(!info||!mutex)return LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 info->card_sectors=card.sectors;for(unsigned i=0;i<4;++i)info->cid[i]=card.cid[i];
 info->csd_write_protected=(uint32_t)card.csd_write_protected;info->initialized=initialized;
 info->faulted=(uint32_t)card.faulted;info->stage=card.stage;info->command=card.command;info->status=card.status;
 info->write_attempts=card.write_attempts;info->write_words=card.write_words;info->write_completed=card.write_completed;info->write_result=card.write_result;
 info->first_write_verified=0;info->next_file_sector=0;
 if(boundLogCapability&&boundLogCapability->owner==this){info->first_write_verified=boundLogCapability->first_verified;info->next_file_sector=boundLogCapability->next_sector;}
 IOLockUnlock(mutex);return LEO_SD_OK;
}
int IOS7LeoSDCC2::bindLog(const struct ios7leo_sd_log_extent *extents,uint32_t count,
 uint32_t first,const uint8_t nonce[16],ios7leo_sd_log_capability **out)
{
 if(!out){return LEO_SD_ARGUMENT;}
 *out=0;
 if(!mutex||!extents||!nonce||!count||count>IOS7LEO_SD_LOG_MAX_EXTENTS||!first||first>IOS7LEO_SD_LOG_FILE_SECTORS)return LEO_SD_ARGUMENT;
 unsigned nonzero=0;for(unsigned i=0;i<16;++i)nonzero|=nonce[i];if(!nonzero)return LEO_SD_ARGUMENT;
 /* Allocate before taking the hardware mutex: no allocation during root I/O. */
 ios7leo_sd_log_capability *cap=(ios7leo_sd_log_capability *)IOMalloc(sizeof(*cap));
 if(!cap)return LEO_SD_NO_MEMORY;
 bzero(cap,sizeof(*cap));int result=LEO_SD_OK;uint64_t cursor=0;
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else if(card.csd_write_protected)result=LEO_SD_WRITE_PROTECTED;
 else if(boundLogCapability)result=LEO_SD_ARGUMENT;
 for(unsigned i=0;result==LEO_SD_OK&&i<count;++i){
  const struct ios7leo_sd_log_extent *e=extents+i;
  if(!e->sectors||e->file_sector!=cursor||cursor>IOS7LEO_SD_LOG_FILE_SECTORS||e->sectors>IOS7LEO_SD_LOG_FILE_SECTORS-cursor||
     !e->card_sector||e->card_sector>=card.sectors||e->sectors>card.sectors-e->card_sector){result=LEO_SD_ARGUMENT;break;}
  for(unsigned j=0;j<i;++j){const struct ios7leo_sd_log_extent *p=extents+j;
   if(e->card_sector<p->card_sector+p->sectors&&p->card_sector<e->card_sector+e->sectors){result=LEO_SD_ARGUMENT;break;}}
  cap->extents[i]=*e;cursor+=e->sectors;
 }
 if(result==LEO_SD_OK&&cursor!=IOS7LEO_SD_LOG_FILE_SECTORS)result=LEO_SD_ARGUMENT;
 if(result==LEO_SD_OK){
  cap->owner=this;cap->extent_count=count;cap->next_sector=first;
  for(unsigned i=0;i<16;++i)cap->nonce[i]=nonce[i];
  retain(); /* A bounded boot-lifetime capability owns this real service. */
  boundLogCapability=cap;*out=cap;
 }
 IOLockUnlock(mutex);if(result!=LEO_SD_OK)IOFree(cap,sizeof(*cap));return result;
}
int IOS7LeoSDCC2::writeLog(ios7leo_sd_log_capability *cap,uint32_t logical,const uint8_t bytes[512])
{
 if(!mutex||!cap||!bytes||!logical||logical>=IOS7LEO_SD_LOG_FILE_SECTORS||cap!=boundLogCapability)return LEO_SD_ARGUMENT;
 uint64_t physical=0;int result=LEO_SD_ARGUMENT;uint8_t verified[512];
 IOLockLock(mutex);
 if(cap!=boundLogCapability||cap->owner!=this||logical!=cap->next_sector){IOLockUnlock(mutex);return LEO_SD_ARGUMENT;}
 if(!initialized||card.faulted||card.rpc_uncertain){IOLockUnlock(mutex);return LEO_SD_FAULTED;}
 for(unsigned i=0;i<cap->extent_count;++i){const struct ios7leo_sd_log_extent *e=cap->extents+i;
  if(logical>=e->file_sector&&(uint64_t)logical-e->file_sector<e->sectors){physical=e->card_sector+((uint64_t)logical-e->file_sector);result=LEO_SD_OK;break;}}
 if(result==LEO_SD_OK&&aheadCount&&physical>=aheadBase&&physical-aheadBase<aheadCount)aheadCount=0;
 if(result==LEO_SD_OK)result=leo_sd_write_sector(&card,physical,bytes);
 if(result==LEO_SD_OK&&!cap->first_verified){
  result=leo_sd_read_sector(&card,physical,verified);
  if(result==LEO_SD_OK)for(unsigned i=0;i<512;++i)if(verified[i]!=bytes[i]){result=LEO_SD_PROTOCOL;card.faulted=1;break;}
  if(result==LEO_SD_OK)cap->first_verified=1;
 }
 card.write_result=result;
 if(result==LEO_SD_OK)++cap->next_sector;
 IOLockUnlock(mutex);return result;
}
int IOS7LeoSDCC2::slotRead(void *opaque,uint64_t lba,uint8_t out[512])
{return leo_sd_read_sector(&((IOS7LeoSDCC2 *)opaque)->card,lba,out);}
int IOS7LeoSDCC2::slotOpen(unsigned which,const uint8_t *dir,const uint8_t *name,uint32_t *sectors,int *detail)
{
 struct fl32_work *work=(struct fl32_work *)IOMalloc(sizeof(*work));if(!work)return LEO_SD_NO_MEMORY;
 int result=LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 slotCount[which]=0;slotSectors[which]=0;
 if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else if(card.csd_write_protected)result=LEO_SD_WRITE_PROTECTED;
 else{
  struct fl32_io io={this,slotRead,card.sectors};struct fl32_limits limits={8192U,FL32_DIRECTORY_CAP,0};
  uint32_t n=0,s=0;int located=fl32_locate_file(&io,&limits,work,dir,name,slotExtents[which],LEO_SLOT_EXTENTS,&n,&s);
  *detail=located;
  if(located==FL32_OK){slotCount[which]=n;slotSectors[which]=s;result=LEO_SD_OK;}
 }
 *sectors=slotSectors[which];
 IOLockUnlock(mutex);IOFree(work,sizeof(*work));return result;
}
int IOS7LeoSDCC2::slotWrite(unsigned which,uint32_t logical,const uint8_t *bytes)
{
 uint64_t physical=0;int result=LEO_SD_ARGUMENT;uint8_t verified[512];
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain){IOLockUnlock(mutex);return LEO_SD_FAULTED;}
 if(logical<slotSectors[which])for(unsigned i=0;i<slotCount[which];++i){const struct fl32_extent *e=slotExtents[which]+i;
  if(logical>=e->logical_lba&&logical-e->logical_lba<e->sectors){physical=e->physical_lba+(logical-e->logical_lba);result=LEO_SD_OK;break;}}
 if(result==LEO_SD_OK&&(!physical||physical>=card.sectors))result=LEO_SD_ARGUMENT;
 if(result==LEO_SD_OK&&aheadCount&&physical>=aheadBase&&physical-aheadBase<aheadCount)aheadCount=0;
 if(result==LEO_SD_OK)result=leo_sd_write_sector(&card,physical,bytes);
 if(result==LEO_SD_OK)result=leo_sd_read_sector(&card,physical,verified);
 if(result==LEO_SD_OK)for(unsigned i=0;i<512;++i)if(verified[i]!=bytes[i]){result=LEO_SD_PROTOCOL;break;}
 IOLockUnlock(mutex);return result;
}
int IOS7LeoSDCC2::slotFetch(unsigned which,uint32_t logical,uint8_t *bytes)
{
 int result=LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else if(logical<slotSectors[which])for(unsigned i=0;i<slotCount[which];++i){const struct fl32_extent *e=slotExtents[which]+i;
  if(logical>=e->logical_lba&&logical-e->logical_lba<e->sectors){result=leo_sd_read_sector(&card,e->physical_lba+(logical-e->logical_lba),bytes);break;}}
 IOLockUnlock(mutex);return result;
}
/* HD2SAVE.BIN for sysctl kern.leosave (bsd/kern/kern_exec.c): 0 open, 1 read, 2 write. */
extern "C" int ios6leo_save_io(unsigned op,uint32_t sector,uint8_t *bytes,uint32_t *sectors)
{
 static const uint8_t name[11]={'H','D','2','S','A','V','E',' ','B','I','N'};int detail=0;
 if(!slotDevice||!bytes||!sectors)return LEO_SD_ARGUMENT;
 if(op==0){if(slotSectors[1]){*sectors=slotSectors[1];return LEO_SD_OK;}return slotDevice->slotOpen(1,0,name,sectors,&detail);}
 *sectors=slotSectors[1];
 return op==1?slotDevice->slotFetch(1,sector,bytes):op==2?slotDevice->slotWrite(1,sector,bytes):LEO_SD_ARGUMENT;
}
extern "C" int ios6leo_sd_slot_open(const uint8_t *dir,const uint8_t *name,uint32_t *sectors,int *detail)
{
 if(sectors)*sectors=0;if(detail)*detail=0;
 if(!slotDevice||!name||!sectors||!detail)return LEO_SD_ARGUMENT;
 return slotDevice->slotOpen(0,dir,name,sectors,detail);
}
extern "C" int ios6leo_sd_slot_write(uint32_t logical,const uint8_t *bytes)
{
 if(!slotDevice||!bytes)return LEO_SD_ARGUMENT;
 return slotDevice->slotWrite(0,logical,bytes);
}
extern "C" int ios7leo_sd_log_describe(void *service,struct ios7leo_sd_log_info *info)
{
 IOS7LeoSDCC2 *device=service?OSDynamicCast(IOS7LeoSDCC2,(OSObject *)service):0;
 return device?device->describeLog(info):LEO_SD_ARGUMENT;
}
extern "C" int ios7leo_sd_log_bind(void *service,const struct ios7leo_sd_log_extent *extents,
 uint32_t count,uint32_t first,const uint8_t nonce[16],ios7leo_sd_log_capability **out)
{
 if(out)*out=0;
 IOS7LeoSDCC2 *device=service?OSDynamicCast(IOS7LeoSDCC2,(OSObject *)service):0;
 return device?device->bindLog(extents,count,first,nonce,out):LEO_SD_ARGUMENT;
}
extern "C" int ios7leo_sd_log_write(ios7leo_sd_log_capability *cap,uint32_t logical,const uint8_t bytes[512])
{
 if(!cap||cap!=boundLogCapability)return LEO_SD_ARGUMENT;
 return cap->owner->writeLog(cap,logical,bytes);
}
void ios7leo_register_sd(IOService *platform)
{
 IOS7LeoSDCC2 *device=new IOS7LeoSDCC2;if(!device){panic("Leo SDCC2 mandatory object allocation failed");return;}
 bool attached=false,success=false;
 if(device->init())attached=device->attach(platform);
 if(attached&&device->start(platform)){
  OSObject *decoded=OSUnserializeXML(ios7labStoragePersonalities);
  OSArray *drivers=OSDynamicCast(OSArray,decoded);
  if(drivers&&gIOCatalogue->addDrivers(drivers,false)){device->registerService();success=true;}
  else IOLog("Leo SDCC2: original storage catalogue registration failed\n");
  if(decoded)decoded->release();
 }
 if(!success)device->failurePanic("object init/attach/map/start/catalogue failed");
 if(attached&&!success)device->detach(platform);
 device->release();
}
#endif
