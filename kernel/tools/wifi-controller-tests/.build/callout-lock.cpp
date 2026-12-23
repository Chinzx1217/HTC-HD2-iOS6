#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOCatalogue.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/storage/IOMedia.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSUnserialize.h>
#include <libkern/OSAtomic.h>
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include "IOS6LeoProcComm.h"
#include "IOS6LeoWiFiController.h"
#include "IOS6LeoBackgroundThread.h"
#include "IOS6LeoWiFiNetwork.h"
#include "leo_wifi_config.h"
#include "leo_wifi_sdio.h"
extern "C" {
#include <net/init.h>
#include <sys/errno.h>
void thread_terminate_self(void);
}
#if __has_include("IOS6LeoWiFiPayload.inc")
#include "IOS6LeoWiFiPayload.inc"
#define LEO_WIFI_PRIVATE_PAYLOAD 1
#else
#define LEO_WIFI_PRIVATE_PAYLOAD 0
#endif
/* IOBSD is published before ether_family_init in this XNU. The actual
 * net_init callback is the readiness barrier, not a guessed sleep interval. */
static volatile UInt32 networkInitialized;
static IOSimpleLock *controllerStateLock;
static LeoWiFiControllerState controllerState;
int ios6leo_wifi_controller_snapshot(LeoWiFiControllerState *out){
 if(!out||!controllerStateLock)return 0;
 IOInterruptState irq=IOSimpleLockLockDisableInterrupt(controllerStateLock);
 *out=controllerState;IOSimpleLockUnlockEnableInterrupt(controllerStateLock,irq);
 return out->sequence!=0;
}
static void networkReady(){OSMemoryBarrier();networkInitialized=1;}

class IOS6LeoWiFiController:public IOService {
 OSDeclareDefaultStructors(IOS6LeoWiFiController)
 IOMedia *raw;IOBufferMemoryDescriptor *bounce;bool rawOpened;
 IOMemoryDescriptor *device[3];IOMemoryMap *mapping[3];volatile uint32_t *regs[3];
 IOLock *backendLock;void *sessionMemory;uint32_t sessionBytes;
 leo_wifi_session *session;LeoWiFiNetworkHandle *network;
 leo_wifi_config configuration;leo_wifi_report report;
 volatile UInt32 stopRequested;uint8_t receiveFrame[LEO_WIFI_ETHERNET_MAX];
 char interfaceName[16];uint64_t generation;bool publishedReady,publishedLink,hasPublication;
 static uint64_t now(void *){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
 static uint32_t read(void *p,unsigned off){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;
  __asm__ __volatile__("dsb sy":::"memory");uint32_t v=s->regs[0][off/4];
  __asm__ __volatile__("dsb sy":::"memory");return v;
 }
 static void write(void *p,unsigned off,uint32_t value){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;s->regs[0][off/4]=value;
  __asm__ __volatile__("dsb sy":::"memory");
 }
 static int delay(void *p,uint32_t us){
  uint64_t start=now(p),limit=(uint64_t)us*1000U;
  if(us>=1000)IOSleep(us/1000);
  for(unsigned n=0;n<5000000;n++)if(now(p)-start>=limit)return 1;
  return 0;
 }
 static int rpc(void *,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){return ios6leo_proc_comm(cmd,a,b,status);}
 static uint32_t masked(volatile uint32_t *addr,uint32_t mask,uint32_t bits){
  boolean_t irq=ml_set_interrupts_enabled(FALSE);__asm__ __volatile__("dsb sy":::"memory");
  uint32_t old=*addr;*addr=(old&~mask)|(bits&mask);
  __asm__ __volatile__("dsb sy":::"memory");ml_set_interrupts_enabled(irq);return old&mask;
 }
 static void shutdown(void *p,int on){IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;(void)masked(s->regs[2]+0x814/4,1U<<7,on?1U<<7:0);}
 static uint32_t gate(void *,int on){return ios6leo_clock_mask(1U<<7,on?1U<<7:0);}
 static uint32_t irq(void *p){IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;
  __asm__ __volatile__("dsb sy":::"memory");uint32_t v=(s->regs[2][0x864/4]>>30)&1U;
  __asm__ __volatile__("dsb sy":::"memory");return v;
 }
 static int read512(void *p,uint64_t lba,uint8_t bytes[512]){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;
  if(!s->rawOpened||!s->bounce||lba>=s->raw->getSize()/512U)return (int)kIOReturnBadArgument;
  UInt64 actual=0;IOReturn result=s->raw->read(s,lba<<9,s->bounce,&actual);
  if(result==kIOReturnSuccess&&(actual!=512||s->bounce->readBytes(0,bytes,512)!=512))result=kIOReturnUnderrun;
  return (int)result;
 }
 void closeConfigurationMedia(){
  if(bounce){bzero(bounce->getBytesNoCopy(),512);bounce->release();bounce=0;}
  if(rawOpened&&raw){raw->close(this);rawOpened=false;}
 }
 int loadConfiguration(){
  if(!raw||raw->getPreferredBlockSize()!=512||!raw->getSize()||(raw->getSize()&511U))return LEO_WIFI_CONFIG_STORAGE;
  rawOpened=raw->open(this,0,kIOStorageAccessReader);if(!rawOpened)return LEO_WIFI_CONFIG_STORAGE;
  bounce=IOBufferMemoryDescriptor::withOptions(kIODirectionIn,512,4);
  leo_wifi_config_work *work=(leo_wifi_config_work*)IOMalloc(sizeof(*work));
  int result=LEO_WIFI_CONFIG_STORAGE,storage=FL32_OK;
  if(work&&bounce){
   fl32_io io={this,read512,raw->getSize()/512U};fl32_limits limits={4096U,32U,0ULL};
   result=leo_wifi_config_load(&io,&limits,work,&configuration,&storage);
  }
  if(work){/* load also wipes every secret-containing scratch sector. */bzero(work,sizeof(*work));IOFree(work,sizeof(*work));}
  setProperty("ConfigurationResult",(unsigned long long)(int64_t)result,64);
  setProperty("ConfigurationStorageResult",(unsigned long long)(int64_t)storage,64);
  closeConfigurationMedia();return result;
 }
 bool mapRadio(){
  const uint32_t physical[3]={0xa0300000U,0xa8600000U,0xa9000000U};
  for(unsigned i=0;i<3;i++){
   device[i]=IOMemoryDescriptor::withPhysicalAddress(physical[i],4096,kIODirectionInOut);
   mapping[i]=device[i]?device[i]->map(kIOMapInhibitCache):0;
   regs[i]=mapping[i]?(volatile uint32_t*)mapping[i]->getAddress():0;if(!regs[i])return false;
  }
  return true;
 }
 void publishConfiguration(bool ready,bool link){
  if(hasPublication&&publishedReady==ready&&publishedLink==link)return;
  OSDictionary *d=OSDictionary::withCapacity(5);OSNumber *v=OSNumber::withNumber(1,32);
  OSNumber *g=OSNumber::withNumber(generation+1U,64);
  OSString *name=OSString::withCString(interfaceName);
  bool valid=d&&v&&g&&name;
  if(valid)valid=d->setObject("Version",v)&&d->setObject("Ready",ready?kOSBooleanTrue:kOSBooleanFalse)&&
   d->setObject("AssociationQualified",link?kOSBooleanTrue:kOSBooleanFalse)&&
   d->setObject("InterfaceName",name)&&d->setObject("Generation",g);
  /* One immutable snapshot: the launcher must not combine individual fields
   * from different association generations. No credentials are published. */
  if(valid&&setProperty("NetworkConfiguration",d)){
   ++generation;publishedReady=ready;publishedLink=link;hasPublication=true;
  }else{
   /* Allocation/publication failure must not leave a previous qualified
    * snapshot visible. Retry from the next worker iteration. */
   removeProperty("NetworkConfiguration");hasPublication=false;
  }
  if(name)name->release();if(g)g->release();if(v)v->release();if(d)d->release();
 }
 static bool ready(void *p,uint8_t mac[6]){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;IOLockLock(s->backendLock);
  bool ok=!s->stopRequested&&s->session&&leo_wifi_session_ready(s->session,mac);
  IOLockUnlock(s->backendLock);return ok;
 }
 static int enable(void *p){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;IOLockLock(s->backendLock);
  int result=!s->stopRequested&&s->session?leo_wifi_session_enable(s->session,1):-1;
  IOLockUnlock(s->backendLock);return result;
 }
 static void disable(void *p){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;IOLockLock(s->backendLock);
  if(s->session)(void)leo_wifi_session_enable(s->session,0);
  IOLockUnlock(s->backendLock);
 }
 static int transmit(void *p,const uint8_t *bytes,uint32_t length){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;
  /* BSD output cannot wait for a worker inside SDIO/CDC. Keep the mbuf queued
   * in the adapter and retry on the next worker credit notification. */
  if(!IOLockTryLock(s->backendLock))return LEO_WIFI_TX_RETRY;
  int result=!s->stopRequested&&s->session?leo_wifi_session_enqueue(s->session,bytes,length):-1;
  IOLockUnlock(s->backendLock);return result;
 }
 void note(uint32_t stage,int result,const leo_wifi_session_stats *stats=0){
  if(!controllerStateLock)return;
  LeoWiFiControllerState next={};next.stage=stage;next.result=result;
  next.chipid=report.chipid;next.ram_size=report.ram_size;
  next.inventory_attempted=report.inventory_attempted;next.inventory_result=report.inventory_result;
  next.prepare_result=report.runtime.result;next.boot_attempted=report.boot.attempted;next.boot_result=report.boot.result;
  if(stats){next.active=stats->active;next.link=stats->link_up;next.attempt=stats->association_attempt;
   next.association=stats->association;next.cdc=stats->association_cdc_status;next.supplicant=stats->supplicant_status;
   next.tx=stats->tx_completed;next.rx=stats->rx_received;next.command=stats->command;next.address=stats->address;
   next.association_result=stats->association_result;next.fault=stats->fault;next.candidate_flags=stats->candidate_flags;next.qualification_phase=stats->qualification_phase;next.last_cdc_command=stats->last_cdc_command;}
  IOInterruptState irq=IOSimpleLockLockDisableInterrupt(controllerStateLock);
  next.sequence=controllerState.sequence+1U;if(!next.sequence)next.sequence=1;
  controllerState=next;IOSimpleLockUnlockEnableInterrupt(controllerStateLock,irq);
 }
 void record(const leo_wifi_session_stats &stats,int result){
  note(stats.fault?9U:(stats.link_up?8U:7U),result,&stats);
  setProperty("LastResult",(unsigned long long)(int64_t)result,64);
  setProperty("AssociationResult",(unsigned long long)(int64_t)stats.association_result,64);
  setProperty("AssociationCDCStatus",stats.association_cdc_status,32);
  setProperty("SupplicantStatus",stats.supplicant_status,32);
  setProperty("AssociationStatus",stats.association_status,32);
  setProperty("AssociationReason",stats.association_reason,32);
  IOLog("BOOTWIFI controller result=%d active=%u link=%u attempt=%u assoc=%u cdc=%u supp=%u tx=%u rx=%u fault=%d flags=%x phase=%u control=%u\n",
   result,stats.active,stats.link_up,stats.association_attempt,stats.association,stats.association_cdc_status,
   stats.supplicant_status,stats.tx_completed,stats.rx_received,stats.fault,stats.candidate_flags,stats.qualification_phase,stats.last_cdc_command);
 }
 void cleanup(){
  publishConfiguration(false,false);
  setProperty("FirmwareSessionReady",false);setProperty("NativeInterfaceReady",false);
  /* Worker is sole issuer of external callouts. Stop the native adapter
   * outside the backend lock BEFORE closing its real transport context. */
  if(network){leo_wifi_network_physical_link(network,false);leo_wifi_network_stop(network);network=0;}
  if(backendLock)IOLockLock(backendLock);
  if(session){(void)leo_wifi_session_close(session,&report);session=0;}
  if(backendLock)IOLockUnlock(backendLock);
  leo_wifi_config_clear(&configuration);closeConfigurationMedia();
  if(sessionMemory){bzero(sessionMemory,sessionBytes);IOFree(sessionMemory,sessionBytes);sessionMemory=0;sessionBytes=0;}
  for(unsigned i=0;i<3;i++){
   if(mapping[i]){mapping[i]->release();mapping[i]=0;regs[i]=0;}
   if(device[i]){device[i]->release();device[i]=0;}
  }
 }
 void run(){
  int cfg=loadConfiguration();note(2,cfg);
  if(cfg!=LEO_WIFI_CONFIG_OK){
   IOLog("BOOTWIFI controller config=%d; radio remains off\n",cfg);return;
  }
  if(!LEO_WIFI_PRIVATE_PAYLOAD){note(3,-13);IOLog("BOOTWIFI private payload absent; radio remains off\n");return;}
  /* The observer thread does not delay the root volume or SpringBoard. */
  for(unsigned n=0;n<900&&!networkInitialized&&!stopRequested;n++)IOSleep(100);
  OSMemoryBarrier();
  if(stopRequested||!networkInitialized){note(4,-13);setProperty("NetworkInitializationReady",false);return;}
  setProperty("NetworkInitializationReady",true);
#if LEO_WIFI_PRIVATE_PAYLOAD
  note(5,0);
  if(!mapRadio()){note(5,-13);setProperty("LastResult",(unsigned long long)(int64_t)-13,64);return;}
  sessionBytes=leo_wifi_session_size();sessionMemory=IOMalloc(sessionBytes);
  if(!sessionMemory){setProperty("LastResult",(unsigned long long)(int64_t)-13,64);return;}
  bzero(sessionMemory,sessionBytes);
  leo_wifi_firmware fw={leo_wifi_port_firmware,leo_wifi_port_nvram,
   sizeof(leo_wifi_port_firmware),sizeof(leo_wifi_port_nvram),{0,0,0,0,0,0}};
  bcopy(leo_wifi_port_mac,fw.mac,6);
  leo_wifi_io io={this,read,write,now,delay,rpc,shutdown,gate,irq,3000000U};
  IOLockLock(backendLock);
  int result=leo_wifi_session_open(sessionMemory,sessionBytes,&io,&fw,LEO_WIFI_MAC_LOCAL_CONFIG,&session,&report);
  IOLockUnlock(backendLock);
  note(6,result);setProperty("FirmwareSessionReady",result==0);
  char line[436];for(unsigned part=0;part<LEO_WIFI_REPORT_PARTS;part++){
   int n=leo_wifi_format_report(line,sizeof(line),part,3,&report);if(n>0)IOLog("%s",line);
  }
  if(result||stopRequested)return;
  LeoWiFiNetworkBackend ops={LEO_WIFI_NETWORK_BACKEND_VERSION,ready,enable,disable,transmit,0,0};
  network=leo_wifi_network_start(this,&ops,this);
  if(!network||!leo_wifi_network_copy_name(network,interfaceName,sizeof(interfaceName))){note(7,-13);setProperty("NativeInterfaceReady",false);return;}
  setProperty("NativeInterfaceReady",true);publishConfiguration(true,false);
  uint64_t nextJoin=0;unsigned attempts=0;bool lastLink=false;
  leo_wifi_session_stats stats={};uint32_t lastAttempt=0;int lastAssociationResult=0;uint32_t lastCandidateFlags=0,lastQualificationPhase=0;
  while(!stopRequested){
   IOLockLock(backendLock);
   (void)leo_wifi_session_snapshot(session,&stats,0);
   if(!stats.fault&&!stats.link_up&&!stats.association&&now(this)>=nextJoin){
    result=leo_wifi_session_join(session,configuration.ssid,configuration.ssid_length,
     configuration.security,configuration.security==LEO_WIFI_SECURITY_WPA2_PSK?configuration.pmk:0);
    ++attempts;nextJoin=now(this)+(attempts<3?10000000000ULL:60000000000ULL);
   }
   if(!stats.fault)result=leo_wifi_session_poll(session,8,1000000U);
   if(result>=0){int qualified=leo_wifi_session_qualify(session,2000000U);if(qualified<0)result=qualified;}
   (void)leo_wifi_session_snapshot(session,&stats,0);
   /* mutation: lock still held */
   if(stats.fault){record(stats,result);break;}
   /* Never hold backendLock across ifnet reentry/callouts. Real event+SSID+
    * BSSID(+keyed supplicant for WPA2), not raw LINK, supplies this value. */
   bool link=stats.link_up!=0;
   if(link!=lastLink){leo_wifi_network_physical_link(network,link);record(stats,result);lastLink=link;}
   publishConfiguration(true,link);
   if(stats.association_attempt!=lastAttempt||stats.association_result!=lastAssociationResult||stats.candidate_flags!=lastCandidateFlags||stats.qualification_phase!=lastQualificationPhase){
    record(stats,result);lastAttempt=stats.association_attempt;lastAssociationResult=stats.association_result;lastCandidateFlags=stats.candidate_flags;lastQualificationPhase=stats.qualification_phase;
   }
   for(unsigned n=0;n<LEO_WIFI_SESSION_QUEUE;n++){
    uint32_t bytes=0;IOLockLock(backendLock);
    int got=leo_wifi_session_receive(session,receiveFrame,sizeof(receiveFrame),&bytes);
    IOLockUnlock(backendLock);if(got!=1)break;
    (void)leo_wifi_network_receive_ethernet(network,receiveFrame,bytes);
   }
   leo_wifi_network_tx_ready(network);
   IOSleep(20); /* Poll remains active before administrative data enable. */
  }
#endif
 }
 static void worker(void *p,wait_result_t){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;s->run();s->cleanup();
  s->setProperty("WorkerStopped",true);s->release();thread_terminate_self();
 }
public:
 virtual bool init(OSDictionary *p=0){
  raw=0;bounce=0;rawOpened=false;backendLock=0;sessionMemory=0;sessionBytes=0;session=0;network=0;stopRequested=0;
  generation=0;publishedReady=publishedLink=hasPublication=false;
  bzero(interfaceName,sizeof(interfaceName));bzero(&configuration,sizeof(configuration));bzero(&report,sizeof(report));
  for(unsigned i=0;i<3;i++){device[i]=0;mapping[i]=0;regs[i]=0;}
  if(!IOService::init(p))return false;backendLock=IOLockAlloc();return backendLock!=0;
 }
 virtual IOService *probe(IOService *provider,SInt32 *){
  IOMedia *media=OSDynamicCast(IOMedia,provider);if(!media||!media->isWhole())return 0;
  IOBlockStorageDriver *driver=OSDynamicCast(IOBlockStorageDriver,media->getProvider());
  IOService *device=driver?driver->getProvider():0;
  return device&&device->metaCast("IOS7LeoSDCC2")?this:0;
 }
 virtual bool start(IOService *provider){
  if(!IOService::start(provider))return false;
  raw=OSDynamicCast(IOMedia,provider);if(!raw)return false;raw->retain();
  setProperty("PrivatePayloadPresent",LEO_WIFI_PRIVATE_PAYLOAD!=0);setProperty("FirmwareSessionReady",false);
  setProperty("NativeInterfaceReady",false);setProperty("WorkerStopped",false);publishConfiguration(false,false);
  /* Firmware PIO and periodic radio work must not inherit kernel81 above
   * SpringBoard/rendering. Native backend IOLock retains priority inheritance. */
  retain();thread_t thread=THREAD_NULL;kern_return_t kr=kernel_thread_start_priority(worker,this,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&thread);
  if(kr!=KERN_SUCCESS){release();return false;}thread_deallocate(thread);registerService();return true;
 }
 virtual void stop(IOService *provider){stopRequested=1;OSMemoryBarrier();IOService::stop(provider);}
 virtual void free(){
  /* The worker's retain spans every backend/native callback and cleanup. */
  leo_wifi_config_clear(&configuration);closeConfigurationMedia();if(raw)raw->release();
  if(sessionMemory){bzero(sessionMemory,sessionBytes);IOFree(sessionMemory,sessionBytes);}
  for(unsigned i=0;i<3;i++){if(mapping[i])mapping[i]->release();if(device[i])device[i]->release();}
  if(backendLock)IOLockFree(backendLock);IOService::free();
 }
};
OSDefineMetaClassAndStructors(IOS6LeoWiFiController,IOService)
void ios6leo_prepare_wifi_controller(){
 controllerStateLock=IOSimpleLockAlloc();
 int error=net_init_add(networkReady);
 if(error==EALREADY)networkReady();
 else if(error)IOLog("BOOTWIFI network initialization observer failed=%d; radio stays off\n",error);
 static const char personalities[]=
  "<array><dict><key>IOClass</key><string>IOS6LeoWiFiController</string>"
  "<key>IOProviderClass</key><string>IOMedia</string><key>IOMatchCategory</key><string>IOS6LeoWiFiController</string>"
  "<key>IOPropertyMatch</key><dict><key>Whole</key><true/></dict><key>IOProbeScore</key><integer>1000</integer></dict></array>";
 OSObject *decoded=OSUnserializeXML(personalities);OSArray *drivers=OSDynamicCast(OSArray,decoded);
 if(!drivers||!gIOCatalogue->addDrivers(drivers,false))IOLog("BOOTWIFI optional controller registration failed\n");
 if(decoded)decoded->release();
}
#endif
