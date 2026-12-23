#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/OSAtomic.h>
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>
#include <machine/machine_routines.h>
#include "IOS6LeoProcComm.h"
#include "IOS6LeoWiFiDiagnostic.h"
extern "C" void thread_terminate_self(void);
static volatile UInt32 snapshotGuard;
static uint32_t snapshotState;
static leo_wifi_report snapshotReport;
static leo_bootargs_evidence bootargsEvidence;
static volatile UInt32 bootargsCaptureState;
static void publish(uint32_t state,const leo_wifi_report *r){
 while(!OSCompareAndSwap(0,1,&snapshotGuard))IOSleep(1);
 snapshotState=state;if(r)snapshotReport=*r;OSMemoryBarrier();snapshotGuard=0;
}
int ios6leo_wifi_snapshot(uint32_t *state,leo_wifi_report *r){
 if(!state||!r||!OSCompareAndSwap(0,1,&snapshotGuard))return 0;
 *state=snapshotState;*r=snapshotReport;OSMemoryBarrier();snapshotGuard=0;return 1;
}
/* State 0 empty,1 publisher owns storage,2 immutable. Neither side waits. */
static void captureBootArgs(const char *args,int present,int value,unsigned mode){
 if(!OSCompareAndSwap(0,1,&bootargsCaptureState))return;
 leo_bootargs_capture(&bootargsEvidence,args,present,value);bootargsEvidence.mode=mode;
 OSMemoryBarrier();bootargsCaptureState=2;
}
int ios6leo_bootargs_snapshot(leo_bootargs_evidence *out){
 if(!out||bootargsCaptureState!=2)return 0;
 OSMemoryBarrier();*out=bootargsEvidence;return 1;
}
class IOS6LeoWiFiDiagnostic:public IOService {
 OSDeclareDefaultStructors(IOS6LeoWiFiDiagnostic)
 IOMemoryDescriptor *device[3];IOMemoryMap *mapping[3];volatile uint32_t *regs[3];
 static uint32_t read(void *p,unsigned off){IOS6LeoWiFiDiagnostic *s=(IOS6LeoWiFiDiagnostic*)p;__asm__ __volatile__("dsb sy":::"memory");uint32_t v=s->regs[0][off/4];__asm__ __volatile__("dsb sy":::"memory");return v;}
 static void write(void *p,unsigned off,uint32_t value){IOS6LeoWiFiDiagnostic *s=(IOS6LeoWiFiDiagnostic*)p;s->regs[0][off/4]=value;__asm__ __volatile__("dsb sy":::"memory");}
 static uint64_t now(void *){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
 static int delay(void *p,uint32_t us){
  uint64_t start=now(p),limit=(uint64_t)us*1000U;
  if(us>=1000)IOSleep(us/1000);
  for(unsigned n=0;n<5000000;n++)if(now(p)-start>=limit)return 1;
  return 0;
 }
 static int rpc(void *,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){return ios6leo_proc_comm(cmd,a,b,status);}
 static uint32_t masked(volatile uint32_t *addr,uint32_t mask,uint32_t bits){
  boolean_t irq=ml_set_interrupts_enabled(FALSE);__asm__ __volatile__("dsb sy":::"memory");uint32_t old=*addr;
  *addr=(old&~mask)|(bits&mask);__asm__ __volatile__("dsb sy":::"memory");ml_set_interrupts_enabled(irq);return old&mask;
 }
 static void shutdown(void *p,int on){IOS6LeoWiFiDiagnostic *s=(IOS6LeoWiFiDiagnostic*)p;(void)masked(s->regs[2]+0x814/4,1U<<7,on?1U<<7:0);}
 static uint32_t gate(void *,int on){return ios6leo_clock_mask(1U<<7,on?1U<<7:0);}
 static uint32_t irq(void *p){IOS6LeoWiFiDiagnostic *s=(IOS6LeoWiFiDiagnostic*)p;__asm__ __volatile__("dsb sy":::"memory");uint32_t v=(s->regs[2][0x864/4]>>30)&1U;__asm__ __volatile__("dsb sy":::"memory");return v;}
 static void worker(void *p,wait_result_t){
  IOS6LeoWiFiDiagnostic *s=(IOS6LeoWiFiDiagnostic*)p;IOSleep(2000);publish(2,0);
  const leo_wifi_io io={s,read,write,now,delay,rpc,shutdown,gate,irq,3000000U};leo_wifi_report r;
  (void)leo_wifi_probe(&io,&r);publish(3,&r);
  s->setProperty("ProbeCompleted",true);s->setProperty("IdentityValid",r.result==0);
  s->setProperty("LastResult",(unsigned long long)(int64_t)r.result,64);
  s->setProperty("ChipID",r.chipid,32);s->setProperty("VendorID",r.vendor,32);s->setProperty("DeviceID",r.device,32);
  s->setProperty("CoreInventoryAttempted",r.inventory_attempted!=0);
  s->setProperty("CoreInventoryValid",r.inventory_attempted!=0&&r.inventory_result==0);
  s->setProperty("CoreInventoryResult",(unsigned long long)(int64_t)r.inventory_result,64);
  s->setProperty("ChipRevision",r.chip_revision,32);s->setProperty("AdvertisedCoreCount",r.advertised_cores,32);
  s->setProperty("CoreCount",r.core_count,32);s->setProperty("RAMSizeKnown",r.ram_known!=0);s->setProperty("RAMSize",r.ram_size,32);
  s->setProperty("CorePrepareAttempted",r.runtime.attempted!=0);
  s->setProperty("CorePrepareResult",(unsigned long long)(int64_t)r.runtime.result,64);
  s->setProperty("PreparedRAMSize",r.runtime.ram_size,32);
  s->setProperty("FirmwareBytesVerified",r.runtime.firmware_verified,32);
  s->setProperty("DownloadTokenVerified",r.runtime.token_verified!=0);
  s->setProperty("FirmwareBootAttempted",r.boot.attempted!=0);
  s->setProperty("FirmwareBootResult",(unsigned long long)(int64_t)r.boot.result,64);
  s->setProperty("ARMReleaseAttempted",r.boot.arm_release_attempted!=0);
  s->setProperty("FirmwareVersionValid",r.boot.version_valid!=0);
  s->setProperty("FirmwareMACMatchesConfiguration",r.boot.mac_valid!=0);
  s->setProperty("MACConfigurationPolicy",r.boot.mac_policy,32);
  s->setProperty("CleanupResult",(unsigned long long)(int64_t)r.cleanup_result,64);
  char text[436];for(unsigned part=0;part<LEO_WIFI_REPORT_PARTS;part++){int n=leo_wifi_format_report(text,sizeof(text),part,3,&r);if(n>0)IOLog("%s",text);}
  /* Object retains immutable registry evidence; mapped MMIO stays valid for
   * boot lifetime, but the one-shot worker performs no later radio polling. */
  s->release();thread_terminate_self();
 }
public:
 virtual bool init(OSDictionary *p=0){for(unsigned i=0;i<3;i++){device[i]=0;mapping[i]=0;regs[i]=0;}return IOService::init(p);}
 virtual bool start(IOService *provider){
  if(!IOService::start(provider))return false;
  const uint32_t physical[3]={0xa0300000U,0xa8600000U,0xa9000000U};
  for(unsigned i=0;i<3;i++){
   device[i]=IOMemoryDescriptor::withPhysicalAddress(physical[i],4096,kIODirectionInOut);
   mapping[i]=device[i]?device[i]->map(kIOMapInhibitCache):0;
   regs[i]=mapping[i]?(volatile uint32_t*)mapping[i]->getAddress():0;if(!regs[i])return false;
  }
  setName("IOS6LeoBCM4329Diagnostic");setProperty("FirmwareLoaded",false);setProperty("NetworkConnected",false);
  setProperty("ProbeCompleted",false);setProperty("OneShotDiagnostic",true);
  publish(1,0);retain();thread_t thread=THREAD_NULL;kern_return_t kr=kernel_thread_start(worker,this,&thread);
  if(kr!=KERN_SUCCESS){release();return false;}thread_deallocate(thread);return true;
 }
 virtual void free(){for(unsigned i=0;i<3;i++){if(mapping[i])mapping[i]->release();if(device[i])device[i]->release();}IOService::free();}
};
OSDefineMetaClassAndStructors(IOS6LeoWiFiDiagnostic,IOService)
void ios6leo_register_wifi_diagnostic(IOService *platform){
 int value=0;int present=PE_parse_boot_argn("leo_wifi_diag",&value,sizeof(value));
 char rel_path[64]={0};int pathPresent=PE_parse_boot_argn("rel_path",rel_path,sizeof(rel_path));
 unsigned mode=leo_wifi_boot_mode(present,value,pathPresent?rel_path:0,sizeof(rel_path));
 /* Preserve the parser's actual numeric presence/value and raw command line.
  * Folder selection is a separate, explicit opt-in for MAGLDR AD SD boot. */
 captureBootArgs(PE_boot_args(),present,value,mode);
 if(!leo_wifi_boot_enabled(mode))return; /* No mapping, RPC, GPIO, thread. */
 IOS6LeoWiFiDiagnostic *s=new IOS6LeoWiFiDiagnostic;bool attached=false;
 if(s){attached=s->init()&&s->attach(platform);if(attached&&s->start(platform)){s->registerService();s->release();return;}}
 leo_wifi_report r={};r.result=-13;publish(4,&r);
 if(s){if(attached)s->detach(platform);s->release();}
 IOLog("BOOTWIFI setup failed; optional radio skipped; root/display policy unchanged\n");
}
#endif
