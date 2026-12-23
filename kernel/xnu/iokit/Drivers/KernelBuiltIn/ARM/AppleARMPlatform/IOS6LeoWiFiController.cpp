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
#include "leo_wifi_runtime.h"
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/crypto/sha1.h>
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

/* ---- runtime interface (leo_wifi_runtime.h) ----
 * File-static state under one short IOLock, never the controller instance:
 * callers (USB monitor thread, setProperties) need no object lifetime and are
 * never behind backendLock, which the worker may hold for seconds of CDC. */
static IOLock *runtimeLock;
static struct {
 uint32_t worker,requests,count;
 leo_wifi_config join; /* valid only while PENDING_JOIN is queued */
 leo_wifi_runtime_status status;
 leo_wifi_runtime_network networks[LEO_WIFI_RUNTIME_SCAN_MAX];
} runtimeShared;
static volatile UInt32 runtimeRssiWanted;
static int runtimeQueue(uint32_t set,uint32_t clear){
 if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);int result=LEO_WIFI_RUNTIME_UNAVAILABLE;
 if(runtimeShared.worker){
  if((set&LEO_WIFI_RUNTIME_PENDING_SCAN)&&((runtimeShared.requests&LEO_WIFI_RUNTIME_PENDING_SCAN)||runtimeShared.status.scanning))result=LEO_WIFI_RUNTIME_ALREADY;
  else{
   if(clear&LEO_WIFI_RUNTIME_PENDING_JOIN)leo_wifi_config_clear(&runtimeShared.join);
   runtimeShared.requests=(runtimeShared.requests&~clear)|set;result=LEO_WIFI_RUNTIME_OK;
  }
 }
 IOLockUnlock(runtimeLock);return result;
}
extern "C" int leo_wifi_runtime_get_status(struct leo_wifi_runtime_status *out){
 if(!out)return LEO_WIFI_RUNTIME_INVALID;
 bzero(out,sizeof(*out));if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);*out=runtimeShared.status;out->pending=runtimeShared.requests;
 uint32_t worker=runtimeShared.worker;IOLockUnlock(runtimeLock);
 runtimeRssiWanted=1;return worker?LEO_WIFI_RUNTIME_OK:LEO_WIFI_RUNTIME_UNAVAILABLE;
}
extern "C" int leo_wifi_runtime_scan(void){return runtimeQueue(LEO_WIFI_RUNTIME_PENDING_SCAN,0);}
extern "C" int leo_wifi_runtime_get_networks(struct leo_wifi_runtime_network *out,uint32_t capacity,uint32_t *count,uint32_t *generation){
 if(count)*count=0;if(generation)*generation=0;
 if(!count||(!out&&capacity))return LEO_WIFI_RUNTIME_INVALID;
 if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);uint32_t n=runtimeShared.count<capacity?runtimeShared.count:capacity;
 for(uint32_t i=0;i<n;i++)out[i]=runtimeShared.networks[i];
 *count=n;if(generation)*generation=runtimeShared.status.scan_generation;
 IOLockUnlock(runtimeLock);return LEO_WIFI_RUNTIME_OK;
}
extern "C" int leo_wifi_runtime_join(const uint8_t *ssid,uint32_t ssid_length,unsigned security,const uint8_t *pmk){
 if(!ssid||!ssid_length||ssid_length>32U||(security!=LEO_WIFI_SECURITY_OPEN&&security!=LEO_WIFI_SECURITY_WPA2_PSK)||
    (security==LEO_WIFI_SECURITY_WPA2_PSK&&!pmk))return LEO_WIFI_RUNTIME_INVALID;
 if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);int result=LEO_WIFI_RUNTIME_UNAVAILABLE;
 if(runtimeShared.worker){
  leo_wifi_config_clear(&runtimeShared.join);
  bcopy(ssid,runtimeShared.join.ssid,ssid_length);runtimeShared.join.ssid_length=ssid_length;runtimeShared.join.security=security;
  if(security==LEO_WIFI_SECURITY_WPA2_PSK)bcopy(pmk,runtimeShared.join.pmk,32);
  runtimeShared.requests=(runtimeShared.requests&~(uint32_t)(LEO_WIFI_RUNTIME_PENDING_DISCONNECT|LEO_WIFI_RUNTIME_PENDING_RECONNECT))|LEO_WIFI_RUNTIME_PENDING_JOIN;
  result=LEO_WIFI_RUNTIME_OK;
 }
 IOLockUnlock(runtimeLock);return result;
}
extern "C" int leo_wifi_runtime_disconnect(void){
 return runtimeQueue(LEO_WIFI_RUNTIME_PENDING_DISCONNECT,LEO_WIFI_RUNTIME_PENDING_JOIN|LEO_WIFI_RUNTIME_PENDING_RECONNECT);
}
extern "C" int leo_wifi_runtime_reconnect(void){
 return runtimeQueue(LEO_WIFI_RUNTIME_PENDING_RECONNECT,LEO_WIFI_RUNTIME_PENDING_DISCONNECT);
}
/* RFC 2898 PBKDF2 with HMAC-SHA1 (RFC 2104), IEEE 802.11i H.4: 4096 rounds,
 * 256 bits, salt = SSID. Key pads are absorbed once; passphrase <= 63 bytes
 * never needs the long-key pre-hash. */
extern "C" int leo_wifi_runtime_pmk(const char *passphrase,uint32_t length,const uint8_t *ssid,uint32_t ssid_length,uint8_t pmk[32]){
 if(!passphrase||length<8U||length>63U||!ssid||!ssid_length||ssid_length>32U||!pmk)return LEO_WIFI_RUNTIME_INVALID;
 SHA1_CTX inner,outer,work;uint8_t pad[64],u[20],t[20],out[40];unsigned i,k;
 for(i=0;i<64;i++)pad[i]=(uint8_t)((i<length?(uint8_t)passphrase[i]:0)^0x36U);
 SHA1Init(&inner);SHA1Update(&inner,pad,64);
 for(i=0;i<64;i++)pad[i]^=(uint8_t)(0x36U^0x5cU);
 SHA1Init(&outer);SHA1Update(&outer,pad,64);
 for(unsigned block=1;block<=2;block++){
  uint8_t index[4]={0,0,0,(uint8_t)block};
  work=inner;SHA1Update(&work,ssid,ssid_length);SHA1Update(&work,index,4);SHA1Final(u,&work);
  work=outer;SHA1Update(&work,u,20);SHA1Final(u,&work);
  for(k=0;k<20;k++)t[k]=u[k];
  for(i=1;i<4096;i++){
   work=inner;SHA1Update(&work,u,20);SHA1Final(u,&work);
   work=outer;SHA1Update(&work,u,20);SHA1Final(u,&work);
   for(k=0;k<20;k++)t[k]^=u[k];
  }
  for(k=0;k<20;k++)out[20U*(block-1U)+k]=t[k];
 }
 bcopy(out,pmk,32);
 bzero(&inner,sizeof(inner));bzero(&outer,sizeof(outer));bzero(&work,sizeof(work));
 bzero(pad,sizeof(pad));bzero(u,sizeof(u));bzero(t,sizeof(t));bzero(out,sizeof(out));
 return LEO_WIFI_RUNTIME_OK;
}

extern "C" int ios6leo_sd_slot_open(const uint8_t *dir11,const uint8_t *name11,uint32_t *sectors,int *detail);
extern "C" int ios6leo_sd_slot_write(uint32_t logical,const uint8_t *bytes);
extern "C" int ios6leo_display_is_dark(void);
class IOS6LeoWiFiController:public IOService {
 OSDeclareDefaultStructors(IOS6LeoWiFiController)
 IOMedia *raw;IOBufferMemoryDescriptor *bounce;bool rawOpened;
 IOMemoryDescriptor *device[3];IOMemoryMap *mapping[3];volatile uint32_t *regs[3];
 IOLock *backendLock;void *sessionMemory;uint32_t sessionBytes;
 leo_wifi_session *session;LeoWiFiNetworkHandle *network;
 leo_wifi_config configuration,savedConfiguration;leo_wifi_report report;
 volatile UInt32 stopRequested;uint8_t receiveFrame[LEO_WIFI_ETHERNET_MAX];
 char interfaceName[16];uint64_t generation;bool publishedReady,publishedLink,hasPublication;
 /* Runtime interface, worker thread only. joinEnabled: `configuration` holds
  * a network to keep joined. scanPhase: 0 idle, 1 requested, 2 waiting. */
 bool radioMapped,joinEnabled,forceJoin,forceDisconnect,scanPublish,rssiUnsupported,statusPublished;
 uint32_t scanPhase,scanMode,scanSeen,scanFetches,scanCount,scanGeneration;
 uint64_t scanDeadline,scanNextFetch,nextRssi;
 /* After a radio fault the same network is joined again by itself (3 s, 10 s,
  * 30 s, then every minute, after ten failures every 5 minutes; at once when
  * the screen comes on). Only an explicit disconnect stops that. */
 bool retryWanted;uint32_t retryCount;uint64_t retryAt;
 int scanResult,rssi,lastFault,configResult;
 leo_wifi_scan_entry scanScratch[LEO_WIFI_RUNTIME_SCAN_MAX];
 leo_wifi_runtime_network scanTable[LEO_WIFI_RUNTIME_SCAN_MAX];
 leo_wifi_runtime_status lastStatus;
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
 void unmapRadio(){
  for(unsigned i=0;i<3;i++){
   if(mapping[i]){mapping[i]->release();mapping[i]=0;regs[i]=0;}
   if(device[i]){device[i]->release();device[i]=0;}
  }
  radioMapped=false;
 }
 /* Radio off and interface gone. Mappings, session storage and the remembered
  * network stay for a later runtime request. */
 void teardown(){
  publishConfiguration(false,false);
  setProperty("FirmwareSessionReady",false);setProperty("NativeInterfaceReady",false);
  /* Worker is sole issuer of external callouts. Stop the native adapter
   * outside the backend lock BEFORE closing its real transport context. */
  if(network){leo_wifi_network_physical_link(network,false);leo_wifi_network_stop(network);network=0;}
  if(backendLock)IOLockLock(backendLock);
  if(session){(void)leo_wifi_session_close(session,&report);session=0;}
  if(backendLock)IOLockUnlock(backendLock);
 }
 void cleanup(){
  teardown();
  leo_wifi_config_clear(&configuration);closeConfigurationMedia();
  if(sessionMemory){bzero(sessionMemory,sessionBytes);IOFree(sessionMemory,sessionBytes);sessionMemory=0;sessionBytes=0;}
  unmapRadio();
 }
 /* ---- runtime interface, worker side ---- */
 static void putNumber(OSDictionary *d,const char *key,uint32_t value){
  OSNumber *n=OSNumber::withNumber(value,32);if(n){d->setObject(key,n);n->release();}
 }
 static void putData(OSDictionary *d,const char *key,const void *bytes,unsigned size){
  OSData *o=OSData::withBytes(bytes,size);if(o){d->setObject(key,o);o->release();}
 }
 /* Signed values are 32-bit two's complement: user space reads SInt32. */
 void publishStatusProperty(const leo_wifi_runtime_status &s){
  static const char *const names[6]={"off","starting","idle","joining","connected","fault"};
  OSDictionary *d=OSDictionary::withCapacity(16);if(!d)return;
  char bsdName[17];bcopy(s.interface_name,bsdName,16);bsdName[16]=0;
  OSString *name=OSString::withCString(names[s.state<6U?s.state:0U]),*bsd=OSString::withCString(bsdName);
  putNumber(d,"State",s.state);if(name)d->setObject("StateName",name);
  putData(d,"SSID",s.ssid,s.ssid_length<=32U?s.ssid_length:0U);putNumber(d,"Security",s.security);
  putNumber(d,"RSSI",(uint32_t)s.rssi);putNumber(d,"Fault",(uint32_t)s.fault);
  putNumber(d,"BootConfiguration",(uint32_t)s.boot_config);
  putNumber(d,"JoinAttempt",s.join_attempt);putNumber(d,"JoinResult",(uint32_t)s.join_result);
  putNumber(d,"AssociationStatus",s.association_status);putNumber(d,"AssociationReason",s.association_reason);
  putNumber(d,"SupplicantStatus",s.supplicant_status);
  d->setObject("Scanning",s.scanning?kOSBooleanTrue:kOSBooleanFalse);
  putNumber(d,"ScanGeneration",s.scan_generation);putNumber(d,"ScanCount",s.scan_count);putNumber(d,"ScanResult",(uint32_t)s.scan_result);
  if(bsd)d->setObject("InterfaceName",bsd);
  setProperty("HD2WiFiStatus",d);
  if(bsd)bsd->release();if(name)name->release();d->release();
 }
 /* Beacon data only (what any station in range receives); never a key. */
 void publishScanProperty(){
  OSDictionary *d=OSDictionary::withCapacity(3);OSArray *list=OSArray::withCapacity(scanCount?scanCount:1U);
  if(d&&list){
   for(uint32_t i=0;i<scanCount;i++){
    OSDictionary *n=OSDictionary::withCapacity(5);if(!n)break;
    const leo_wifi_runtime_network &v=scanTable[i];
    putData(n,"SSID",v.ssid,v.ssid_length<=32U?v.ssid_length:0U);putData(n,"BSSID",v.bssid,6);
    putNumber(n,"Channel",v.channel);putNumber(n,"RSSI",(uint32_t)(int32_t)v.rssi);putNumber(n,"Security",v.security);
    list->setObject(n);n->release();
   }
   putNumber(d,"Generation",scanGeneration);putNumber(d,"Result",(uint32_t)scanResult);d->setObject("Networks",list);
   setProperty("HD2WiFiScan",d);
  }
  if(list)list->release();if(d)d->release();
 }
 /* One publication per worker iteration: the status and (after a finished
  * scan) the table change together under runtimeLock, so a reader's
  * scan_generation always belongs to the table it copies. */
 void publishRuntime(uint32_t state,const leo_wifi_session_stats *stats){
  leo_wifi_runtime_status next;bzero(&next,sizeof(next));
  next.state=state;next.fault=lastFault;next.boot_config=configResult;
  if(joinEnabled&&configuration.ssid_length&&configuration.ssid_length<=32U){
   next.security=configuration.security;next.ssid_length=configuration.ssid_length;
   bcopy(configuration.ssid,next.ssid,configuration.ssid_length);
  }
  if(stats){
   next.join_attempt=stats->association_attempt;next.join_result=stats->association_result;
   next.association_status=stats->association_status;next.association_reason=stats->association_reason;
   next.supplicant_status=stats->supplicant_status;
  }
  if(state==LEO_WIFI_RUNTIME_CONNECTED)next.rssi=rssi;
  next.scanning=scanPhase!=0;next.scan_generation=scanGeneration;next.scan_result=scanResult;
  if(state>=LEO_WIFI_RUNTIME_IDLE&&state<=LEO_WIFI_RUNTIME_CONNECTED)bcopy(interfaceName,next.interface_name,sizeof(next.interface_name));
  bool table=scanPublish;
  IOLockLock(runtimeLock);
  if(table){
   for(uint32_t i=0;i<scanCount;i++)runtimeShared.networks[i]=scanTable[i];
   runtimeShared.count=scanCount;
  }
  next.scan_count=runtimeShared.count;runtimeShared.status=next;
  IOLockUnlock(runtimeLock);
  if(table){publishScanProperty();scanPublish=false;}
  if(!statusPublished||bcmp(&next,&lastStatus,sizeof(next))){publishStatusProperty(next);lastStatus=next;statusPublished=true;}
 }
 /* Requests leave the shared slot exactly once. A join replaces the
  * remembered network; its PMK is wiped from the slot here. */
 uint32_t takeRequests(){
  IOLockLock(runtimeLock);uint32_t r=runtimeShared.requests;runtimeShared.requests=0;
  if(r&LEO_WIFI_RUNTIME_PENDING_JOIN){configuration=runtimeShared.join;leo_wifi_config_clear(&runtimeShared.join);}
  /* The request stops being `pending` here but its first real publication
   * comes only after the CDC work: never let a reader pair pending==0 with
   * the previous network's CONNECTED / join result / finished scan. */
  if((r&LEO_WIFI_RUNTIME_PENDING_JOIN)||((r&LEO_WIFI_RUNTIME_PENDING_RECONNECT)&&!(r&LEO_WIFI_RUNTIME_PENDING_DISCONNECT)&&configuration.ssid_length)){
   runtimeShared.status.state=session?LEO_WIFI_RUNTIME_JOINING:LEO_WIFI_RUNTIME_STARTING;
   runtimeShared.status.join_result=0;runtimeShared.status.rssi=0;runtimeShared.status.fault=0;
  }
  if(r&LEO_WIFI_RUNTIME_PENDING_SCAN)runtimeShared.status.scanning=1;
  IOLockUnlock(runtimeLock);
  if(r&LEO_WIFI_RUNTIME_PENDING_JOIN){joinEnabled=true;forceJoin=true;forceDisconnect=false;}
  else if(r&LEO_WIFI_RUNTIME_PENDING_DISCONNECT){joinEnabled=false;forceJoin=false;forceDisconnect=true;}
  else if((r&LEO_WIFI_RUNTIME_PENDING_RECONNECT)&&configuration.ssid_length){joinEnabled=true;forceJoin=true;forceDisconnect=false;}
  if((r&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!scanPhase)scanPhase=1;
  return r;
 }
 void scanFinish(int code){
  /* Strongest first; the table is small, insertion sort is enough. */
  for(uint32_t i=1;i<scanCount;i++){
   leo_wifi_runtime_network v=scanTable[i];uint32_t k=i;
   while(k&&scanTable[k-1].rssi<v.rssi){scanTable[k]=scanTable[k-1];--k;}
   scanTable[k]=v;
  }
  scanPhase=0;scanResult=code;++scanGeneration;scanPublish=true;
 }
 void scanMerge(uint32_t n){
  for(uint32_t i=0;i<n&&i<LEO_WIFI_RUNTIME_SCAN_MAX;i++){
   const leo_wifi_scan_entry &e=scanScratch[i];uint32_t slot=scanCount;
   for(uint32_t k=0;k<scanCount;k++)if(!bcmp(scanTable[k].bssid,e.bssid,6)){slot=k;break;}
   if(slot==scanCount){
    if(scanCount<LEO_WIFI_RUNTIME_SCAN_MAX)++scanCount;
    else{ /* Full: only a stronger network replaces the weakest one. */
     slot=0;for(uint32_t k=1;k<scanCount;k++)if(scanTable[k].rssi<scanTable[slot].rssi)slot=k;
     if(scanTable[slot].rssi>=e.rssi)continue;
    }
   }
   leo_wifi_runtime_network &v=scanTable[slot];bzero(&v,sizeof(v));
   bcopy(e.ssid,v.ssid,32);bcopy(e.bssid,v.bssid,6);v.ssid_length=e.ssid_size<=32U?e.ssid_size:32U;
   v.security=e.security;v.channel=e.channel;v.rssi=e.rssi;v.capability=e.capability;
  }
 }
 /* Under backendLock, at most one scan CDC exchange group per worker
  * iteration. "iscan" first (pinned wl_iw.c: partial results fit the 1500-byte
  * control buffer); WLC_SCAN + WLC_SCAN_RESULTS only when the firmware
  * refuses the iovar. Session faults are seen by the caller's snapshot. */
 void scanStep(){
  uint64_t t=now(this);leo_wifi_session_stats s={};int e;uint32_t n=0,state=4;
  if(scanPhase==1){
   scanCount=0;scanFetches=0;scanMode=0;
   e=leo_wifi_session_scan_request(session,0);
   if(e==-19){scanMode=2;e=leo_wifi_session_scan_request(session,2);}
   if(e){scanFinish(e);return;}
   (void)leo_wifi_session_snapshot(session,&s,0);
   scanSeen=s.scan_generation;scanPhase=2;scanDeadline=t+20000000000ULL;scanNextFetch=t+1000000000ULL;return;
  }
  if(scanPhase!=2)return;
  (void)leo_wifi_session_snapshot(session,&s,0);
  if(scanMode==2){
   /* The session ends scan_pending by SCAN_COMPLETE or its own 30 s bound. */
   if(s.scan_pending){if(t>=scanDeadline+15000000000ULL)scanFinish(-2);return;}
   e=leo_wifi_session_scan_results(session,scanScratch,LEO_WIFI_RUNTIME_SCAN_MAX,&n);
   if(e>=0)scanMerge(n);
   scanFinish(e<0?e:0);return;
  }
  if(s.scan_generation==scanSeen&&t<scanNextFetch)return;
  scanSeen=s.scan_generation;++scanFetches;
  e=leo_wifi_session_iscan_results(session,scanScratch,LEO_WIFI_RUNTIME_SCAN_MAX,&n,&state);
  if(e<0){scanFinish(e);return;}
  scanMerge(n);
  if(state==0U){scanFinish(0);return;}
  if(state==1U){
   e=leo_wifi_session_scan_request(session,1);if(e){scanFinish(e);return;}
   (void)leo_wifi_session_snapshot(session,&s,0);scanSeen=s.scan_generation;scanNextFetch=t+300000000ULL;
  }else if(state==2U)scanNextFetch=t+700000000ULL;
  else{scanFinish(state==3U?-3:-4);return;}
  if(t>=scanDeadline||scanFetches>=24U)scanFinish(scanCount?0:-2);
 }
 /* Under backendLock. Only when somebody asked for the status and at most
  * every 3 s: a control exchange shares the 4-frame RX queue with data. */
 void rssiStep(const leo_wifi_session_stats &stats){
  if(!stats.link_up){rssi=0;return;}
  if(rssiUnsupported||!runtimeRssiWanted||now(this)<nextRssi)return;
  uint8_t b[12];uint32_t n=0;bzero(b,sizeof(b)); /* zeroed scb_val_t, as pinned wl_iw.c */
  runtimeRssiWanted=0;nextRssi=now(this)+3000000000ULL;
  int e=leo_wifi_session_ioctl(session,127,0,b,sizeof(b),&n,2000000U);
  if(e==-19)rssiUnsupported=true;
  else if(!e&&n>=4U)rssi=(int)(int32_t)((uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24));
 }
 static uint32_t putHex(uint8_t *out,const uint8_t *in,uint32_t n){
  static const char digits[]="0123456789ABCDEF";
  for(uint32_t i=0;i<n;i++){out[2*i]=digits[in[i]>>4];out[2*i+1]=digits[in[i]&15];}
  return 2*n;
 }
 /* Remember a network that really connected: rewrite the one sector of the
  * existing HD2WIFI.CFG in place, so it is joined again at the next boot. Only
  * when the network or its key changed; a missing file is never created. */
 void rememberNetwork(){
  if(!configuration.ssid_length||configuration.ssid_length>32U||!bcmp(&configuration,&savedConfiguration,sizeof(configuration)))return;
  static const uint8_t name[11]={'H','D','2','W','I','F','I',' ','C','F','G'};
  uint8_t text[512];uint32_t n=0,sectors=0;int detail=0;
  for(unsigned i=0;i<sizeof(text);i++)text[i]=0x0a; /* blank lines are allowed */
  bcopy("SSID_HEX=",text,9);n=9+putHex(text+9,configuration.ssid,configuration.ssid_length)+1;
  if(configuration.security==LEO_WIFI_SECURITY_WPA2_PSK){
   bcopy("SECURITY=WPA2_PSK",text+n,17);n+=18;bcopy("PMK_HEX=",text+n,8);(void)putHex(text+n+8,configuration.pmk,32);
  }else bcopy("SECURITY=OPEN",text+n,13);
  int result=ios6leo_sd_slot_open(0,name,&sectors,&detail);
  if(!result)result=sectors==1U?ios6leo_sd_slot_write(0,text):-100;
  bzero(text,sizeof(text));
  savedConfiguration=configuration; /* one attempt per network, also after an error */
  setProperty("RememberResult",(unsigned long long)(int64_t)result,64);
  IOLog("BOOTWIFI network remembered for the next boot: result=%d fat=%d sectors=%u\n",result,detail,(unsigned)sectors);
 }
 /* One powered radio session: bring-up, then the poll loop until a fault or
  * stop. The caller tears down. Returns with lastFault set on any failure. */
 void live(){
  lastFault=0;rssi=0;rssiUnsupported=false;nextRssi=0;
  publishRuntime(LEO_WIFI_RUNTIME_STARTING,0);
#if LEO_WIFI_PRIVATE_PAYLOAD
  note(5,0);
  if(!radioMapped){
   if(!mapRadio()){unmapRadio();note(5,-13);lastFault=-13;setProperty("LastResult",(unsigned long long)(int64_t)-13,64);return;}
   radioMapped=true;
  }
  if(!sessionMemory){
   sessionBytes=leo_wifi_session_size();sessionMemory=IOMalloc(sessionBytes);
   if(!sessionMemory){sessionBytes=0;lastFault=-13;setProperty("LastResult",(unsigned long long)(int64_t)-13,64);return;}
  }
  bzero(sessionMemory,sessionBytes); /* open requires zeroed storage, also on a restart */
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
  if(result||stopRequested){if(result)lastFault=result;return;}
  LeoWiFiNetworkBackend ops={LEO_WIFI_NETWORK_BACKEND_VERSION,ready,enable,disable,transmit,0,0};
  network=leo_wifi_network_start(this,&ops,this);
  if(!network||!leo_wifi_network_copy_name(network,interfaceName,sizeof(interfaceName))){note(7,-13);lastFault=-13;setProperty("NativeInterfaceReady",false);return;}
  setProperty("NativeInterfaceReady",true);publishConfiguration(true,false);
  uint64_t nextJoin=0;unsigned attempts=0;bool lastLink=false;
  bool dark=false,saving=false;uint32_t normalPower=0;
  leo_wifi_session_stats stats={};uint32_t lastAttempt=0;int lastAssociationResult=0;uint32_t lastCandidateFlags=0,lastQualificationPhase=0;
  while(!stopRequested){
   /* A runtime join/reconnect starts the 10 s/60 s retry schedule again. */
   if(takeRequests()&(LEO_WIFI_RUNTIME_PENDING_JOIN|LEO_WIFI_RUNTIME_PENDING_RECONNECT)){attempts=0;nextJoin=0;}
   bool nowDark=ios6leo_display_is_dark()!=0;
   if(dark&&!nowDark){attempts=0;nextJoin=0;} /* screen on: reconnect now, not at the next retry */
   dark=nowDark;
   IOLockLock(backendLock);
   (void)leo_wifi_session_snapshot(session,&stats,0);
   if(!stats.fault&&forceDisconnect){
    result=leo_wifi_session_disconnect(session);forceDisconnect=false;
    if(scanPhase==2)scanFinish(-3); /* WLC_DOWN ends a running scan */
    (void)leo_wifi_session_snapshot(session,&stats,0);
   }
   /* Same join call for HD2WIFI.CFG and for a runtime request. The periodic
    * retry waits for a running scan; an explicit join does not. */
   if(!stats.fault&&joinEnabled&&(forceJoin||(!scanPhase&&!stats.link_up&&!stats.association&&now(this)>=nextJoin))){
    if(scanPhase==2)scanFinish(-3);
    result=leo_wifi_session_join(session,configuration.ssid,configuration.ssid_length,
     configuration.security,configuration.security==LEO_WIFI_SECURITY_WPA2_PSK?configuration.pmk:0);
    forceJoin=false;++attempts;nextJoin=now(this)+(attempts<3?10000000000ULL:60000000000ULL);
   }
   if(!stats.fault)result=leo_wifi_session_poll(session,8,1000000U);
   if(result>=0){int qualified=leo_wifi_session_qualify(session,2000000U);if(qualified<0)result=qualified;}
   (void)leo_wifi_session_snapshot(session,&stats,0);
   if(result>=0&&!stats.fault){
    if(scanPhase)scanStep();
    rssiStep(stats);
    if(!stats.link_up)saving=false;
    else if(dark!=saving&&!scanPhase){
     int power=leo_wifi_session_power_save(session,dark?1:0,&normalPower);
     if(power&&power!=-19)result=power;
     saving=dark;
    }
    (void)leo_wifi_session_snapshot(session,&stats,0);
   }
   IOLockUnlock(backendLock);
   if(stats.fault){if(result>=0)result=stats.fault;lastFault=stats.fault;record(stats,result);break;}
   /* Never hold backendLock across ifnet reentry/callouts. Real event+SSID+
    * BSSID(+keyed supplicant for WPA2), not raw LINK, supplies this value. */
   bool link=stats.link_up!=0;
   if(link!=lastLink){leo_wifi_network_physical_link(network,link);record(stats,result);lastLink=link;if(link){retryCount=0;rememberNetwork();}}
   publishConfiguration(true,link);
   if(stats.association_attempt!=lastAttempt||stats.association_result!=lastAssociationResult||stats.candidate_flags!=lastCandidateFlags||stats.qualification_phase!=lastQualificationPhase){
    record(stats,result);lastAttempt=stats.association_attempt;lastAssociationResult=stats.association_result;lastCandidateFlags=stats.candidate_flags;lastQualificationPhase=stats.qualification_phase;
   }
   publishRuntime(link?LEO_WIFI_RUNTIME_CONNECTED:(stats.association?LEO_WIFI_RUNTIME_JOINING:LEO_WIFI_RUNTIME_IDLE),&stats);
   for(unsigned n=0;n<LEO_WIFI_SESSION_QUEUE;n++){
    uint32_t bytes=0;IOLockLock(backendLock);
    int got=leo_wifi_session_receive(session,receiveFrame,sizeof(receiveFrame),&bytes);
    IOLockUnlock(backendLock);if(got!=1)break;
    (void)leo_wifi_network_receive_ethernet(network,receiveFrame,bytes);
   }
   leo_wifi_network_tx_ready(network);
   IOSleep(dark?60:20); /* Poll remains active before administrative data enable. */
  }
#else
  lastFault=-13;
#endif
 }
 void run(){
  int cfg=loadConfiguration();configResult=cfg;savedConfiguration=configuration;note(2,cfg);
  if(cfg!=LEO_WIFI_CONFIG_OK)IOLog("BOOTWIFI controller config=%d; radio remains off until a runtime scan/join\n",cfg);
  if(!LEO_WIFI_PRIVATE_PAYLOAD){note(3,-13);IOLog("BOOTWIFI private payload absent; radio remains off\n");return;}
  /* The observer thread does not delay the root volume or SpringBoard. */
  for(unsigned n=0;n<900&&!networkInitialized&&!stopRequested;n++)IOSleep(100);
  OSMemoryBarrier();
  if(stopRequested||!networkInitialized){note(4,-13);setProperty("NetworkInitializationReady",false);return;}
  setProperty("NetworkInitializationReady",true);
  if(!runtimeLock)return;
  /* HD2WIFI.CFG keeps its meaning: a valid file is joined at boot. Without
   * it the radio stays off until somebody explicitly asks for a scan or a
   * join. After a fault the radio is powered off as before; it is started
   * again by the next explicit request or, if it was joined, by the bounded
   * retry above. */
  joinEnabled=cfg==LEO_WIFI_CONFIG_OK;
  IOLockLock(runtimeLock);runtimeShared.worker=1;IOLockUnlock(runtimeLock);
  bool darkBefore=false;
  while(!stopRequested){
   (void)takeRequests();
   if(forceDisconnect)retryWanted=false;
   bool nowDark=ios6leo_display_is_dark()!=0,woken=darkBefore&&!nowDark;darkBefore=nowDark;
   if(retryWanted&&(scanPhase||woken||now(this)>=retryAt))joinEnabled=true;
   if(joinEnabled)retryWanted=false;
   if(!joinEnabled&&!scanPhase){
    forceJoin=forceDisconnect=false;
    publishRuntime(lastFault?LEO_WIFI_RUNTIME_FAULT:LEO_WIFI_RUNTIME_OFF,0);IOSleep(100);continue;
   }
   forceDisconnect=false;
   live();
   if(scanPhase)scanFinish(lastFault?lastFault:-3);
   retryWanted=joinEnabled&&lastFault&&configuration.ssid_length&&!stopRequested;
   teardown();
   if(retryWanted){
    static const uint32_t waits[4]={3,10,30,60};
    uint32_t wait=retryCount>=10U?300U:waits[retryCount<3U?retryCount:3U];
    ++retryCount;retryAt=now(this)+(uint64_t)wait*1000000000ULL;
    IOLog("BOOTWIFI radio fault %d, network is joined again in %u s\n",lastFault,wait);
   }
   joinEnabled=false;forceJoin=forceDisconnect=false;
   publishRuntime(lastFault?LEO_WIFI_RUNTIME_FAULT:LEO_WIFI_RUNTIME_OFF,0);
  }
  IOLockLock(runtimeLock);runtimeShared.worker=0;runtimeShared.requests=0;leo_wifi_config_clear(&runtimeShared.join);
  runtimeShared.status.state=LEO_WIFI_RUNTIME_OFF;runtimeShared.status.scanning=0;IOLockUnlock(runtimeLock);
 }
 static void worker(void *p,wait_result_t){
  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;s->run();s->cleanup();
  s->setProperty("WorkerStopped",true);s->release();thread_terminate_self();
 }
public:
 virtual bool init(OSDictionary *p=0){
  raw=0;bounce=0;rawOpened=false;backendLock=0;sessionMemory=0;sessionBytes=0;session=0;network=0;stopRequested=0;
  generation=0;publishedReady=publishedLink=hasPublication=false;
  retryWanted=false;retryCount=0;retryAt=0;
  radioMapped=joinEnabled=forceJoin=forceDisconnect=scanPublish=rssiUnsupported=statusPublished=false;
  scanPhase=scanMode=scanSeen=scanFetches=scanCount=scanGeneration=0;scanDeadline=scanNextFetch=nextRssi=0;
  scanResult=rssi=lastFault=0;configResult=LEO_WIFI_CONFIG_NONE;
  bzero(scanScratch,sizeof(scanScratch));bzero(scanTable,sizeof(scanTable));bzero(&lastStatus,sizeof(lastStatus));
  bzero(interfaceName,sizeof(interfaceName));bzero(&configuration,sizeof(configuration));bzero(&savedConfiguration,sizeof(savedConfiguration));bzero(&report,sizeof(report));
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
 /* User-space side of leo_wifi_runtime.h: IORegistryEntrySetCFProperties on
  * this service with a dictionary. No user client, no entitlement; results
  * are the HD2WiFiStatus / HD2WiFiScan properties. Only queues a request.
  *  HD2WiFiCommand = "scan" | "disconnect" | "reconnect" | "refresh" | "join"
  *  join: SSID = data 1..32 bytes; PMK = data 32 bytes, or Passphrase =
  *  string 8..63 bytes (PBKDF2 here); neither = open network. */
 virtual IOReturn setProperties(OSObject *properties){
  OSDictionary *d=OSDynamicCast(OSDictionary,properties);if(!d)return kIOReturnBadArgument;
  OSString *command=OSDynamicCast(OSString,d->getObject("HD2WiFiCommand"));if(!command)return kIOReturnUnsupported;
  int result=LEO_WIFI_RUNTIME_INVALID;
  if(command->isEqualTo("scan"))result=leo_wifi_runtime_scan();
  else if(command->isEqualTo("disconnect"))result=leo_wifi_runtime_disconnect();
  else if(command->isEqualTo("reconnect"))result=leo_wifi_runtime_reconnect();
  else if(command->isEqualTo("refresh")){runtimeRssiWanted=1;result=LEO_WIFI_RUNTIME_OK;}
  else if(command->isEqualTo("join")){
   OSData *ssid=OSDynamicCast(OSData,d->getObject("SSID")),*key=OSDynamicCast(OSData,d->getObject("PMK"));
   OSString *phrase=OSDynamicCast(OSString,d->getObject("Passphrase"));
   uint8_t pmk[32];unsigned security=LEO_WIFI_SECURITY_OPEN;
   if(!ssid||!ssid->getLength()||ssid->getLength()>32U||(d->getObject("PMK")&&!key)||(d->getObject("Passphrase")&&!phrase))return kIOReturnBadArgument;
   const uint8_t *name=(const uint8_t *)ssid->getBytesNoCopy();
   if(key){
    if(key->getLength()!=32U)return kIOReturnBadArgument;
    bcopy(key->getBytesNoCopy(),pmk,32);security=LEO_WIFI_SECURITY_WPA2_PSK;
   }else if(phrase){
    if(leo_wifi_runtime_pmk(phrase->getCStringNoCopy(),phrase->getLength(),name,ssid->getLength(),pmk))return kIOReturnBadArgument;
    security=LEO_WIFI_SECURITY_WPA2_PSK;
   }
   result=leo_wifi_runtime_join(name,ssid->getLength(),security,security==LEO_WIFI_SECURITY_WPA2_PSK?pmk:0);
   bzero(pmk,sizeof(pmk));
  }
  return result>=0?kIOReturnSuccess:(result==LEO_WIFI_RUNTIME_UNAVAILABLE?kIOReturnNotReady:kIOReturnBadArgument);
 }
 virtual void free(){
  /* The worker's retain spans every backend/native callback and cleanup. */
  leo_wifi_config_clear(&configuration);leo_wifi_config_clear(&savedConfiguration);closeConfigurationMedia();if(raw)raw->release();
  if(sessionMemory){bzero(sessionMemory,sessionBytes);IOFree(sessionMemory,sessionBytes);}
  for(unsigned i=0;i<3;i++){if(mapping[i])mapping[i]->release();if(device[i])device[i]->release();}
  if(backendLock)IOLockFree(backendLock);IOService::free();
 }
};
OSDefineMetaClassAndStructors(IOS6LeoWiFiController,IOService)
void ios6leo_prepare_wifi_controller(){
 controllerStateLock=IOSimpleLockAlloc();runtimeLock=IOLockAlloc();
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
