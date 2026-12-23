#include "mock_controller.h"
#define BOARD_CONFIG_QSD8250_LEO 1
/* Only the controller's payload probe is redirected. Its include resolves via
 * the runner's Clang VFS overlay to our tiny explicit synthetic header. */
#if !TEST_PAYLOAD
#undef __has_include
#define __has_include(...) 0
#endif
#include "../../xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoWiFiController.cpp"
/* Reuse the existing synthetic FAT fixture and compile the real FAT/config C.
 * Its test main is renamed, not executed; no config parsing is mocked. */
#define main reused_config_fixture_main
#include "../wifi-config-tests/config_test.cpp"
#undef main
struct leo_wifi_session{int token;};
struct LeoWiFiNetworkHandle{LeoWiFiNetworkBackend ops;void*context;};
static leo_wifi_session fakeSession;static leo_wifi_session_stats transportStats{};
static unsigned openCalls=0,closeCalls=0,joinCalls=0,pollCalls=0,receiveCalls=0,enqueueCalls=0,startCalls=0,stopCalls=0,rxCalls=0,creditCalls=0;
static int openResult=0,joinResult=0;static bool partialOpen=false,receivePending=false,enabled=false,failNetwork=false,failName=false,faultPoll=false,stopAtPoll=true;
static bool linkObservedBeforeAdmin=false;static std::function<void()>pollHook;
static void unlocked(){assert(!heldLocks);}
extern "C" int ios6leo_proc_comm_init(){return 0;}
extern "C" uint32_t ios6leo_clock_mask(uint32_t,uint32_t){++clockCalls;return 0;}
extern "C" int ios6leo_proc_comm(uint32_t,uint32_t*,uint32_t*,uint32_t*){++rpcCalls;return 0;}
extern "C" uint32_t leo_wifi_session_size(){return 64;}
extern "C" int leo_wifi_session_open(void*,uint32_t n,const leo_wifi_io*io,const leo_wifi_firmware*f,unsigned policy,leo_wifi_session**out,leo_wifi_report*r){
 assert(heldLocks==1&&n==64&&f->image_size==4&&f->nvram_size==6&&policy==LEO_WIFI_MAC_LOCAL_CONFIG&&f->mac[0]==2);++openCalls;order.push_back("session-open");uint32_t a=0,b=0,st=0;assert(!io->rpc(io->cookie,0,&a,&b,&st));
 memset(r,0,sizeof(*r));*out=(!openResult||partialOpen)?&fakeSession:nullptr;transportStats.active=*out!=nullptr;return openResult;
}
extern "C" int leo_wifi_session_ready(leo_wifi_session*s,uint8_t m[6]){assert(heldLocks==1&&s==&fakeSession);static const uint8_t mac[6]={2,0xaa,0xbb,0xcc,0xdd,0xee};memcpy(m,mac,6);return !transportStats.fault;}
extern "C" int leo_wifi_session_enable(leo_wifi_session*s,int on){assert(heldLocks==1&&s==&fakeSession);enabled=on;order.push_back(on?"data-enable":"data-disable");return 0;}
extern "C" int leo_wifi_session_enqueue(leo_wifi_session*s,const uint8_t*,uint32_t n){assert(heldLocks==1&&s==&fakeSession&&n==60);++enqueueCalls;return enabled?0:-1;}
extern "C" int leo_wifi_session_join(leo_wifi_session*s,const uint8_t*ssid,uint32_t n,unsigned security,const uint8_t*pmk){
 assert(heldLocks==1&&s==&fakeSession&&n==4&&ssid[0]=='H'&&ssid[1]==0&&ssid[2]=='D'&&ssid[3]=='2');assert(security==LEO_WIFI_SECURITY_OPEN||security==LEO_WIFI_SECURITY_WPA2_PSK);assert((security==LEO_WIFI_SECURITY_WPA2_PSK)==(pmk!=nullptr));if(pmk)for(unsigned i=0;i<32;i++)assert(pmk[i]==i);
 ++joinCalls;transportStats.association_attempt=joinCalls;transportStats.association=joinResult==0;transportStats.association_result=joinResult;return joinResult;
}
extern "C" int leo_wifi_session_qualify(leo_wifi_session*s,uint32_t us){assert(heldLocks==1&&s==&fakeSession&&us==2000000);return 0;}
extern "C" int leo_wifi_session_poll(leo_wifi_session*s,uint32_t n,uint32_t us){
 assert(heldLocks==1&&s==&fakeSession&&n==8&&us==1000000);++pollCalls;
 if(faultPoll){transportStats.fault=-2;return -2;}
 if(!joinResult){transportStats.link_up=1;linkObservedBeforeAdmin=linkObservedBeforeAdmin||!enabled;receivePending=true;}
 if(pollHook)pollHook();if(stopAtPoll&&pollCalls>=2)((IOS6LeoWiFiController*)pendingContext)->stop(nullptr);return 0;
}
extern "C" int leo_wifi_session_snapshot(leo_wifi_session*s,leo_wifi_session_stats*out,leo_wifi_report*){assert(heldLocks==1&&s==&fakeSession);*out=transportStats;return 0;}
extern "C" int leo_wifi_session_receive(leo_wifi_session*s,uint8_t*out,uint32_t cap,uint32_t*n){assert(heldLocks==1&&s==&fakeSession&&cap==1514);++receiveCalls;if(!receivePending||!enabled)return 0;receivePending=false;memset(out,0x55,60);*n=60;return 1;}
extern "C" int leo_wifi_session_close(leo_wifi_session*s,leo_wifi_report*){assert(heldLocks==1&&s==&fakeSession);++closeCalls;order.push_back("session-close");transportStats.active=0;return 0;}
extern "C" int leo_wifi_format_report(char*b,uint32_t n,unsigned,unsigned,const leo_wifi_report*){assert(n>=2);b[0]='\n';b[1]=0;return 1;}
extern "C" LeoWiFiNetworkHandle*leo_wifi_network_start(void*,const LeoWiFiNetworkBackend*ops,void*ctx){
 unlocked();++startCalls;order.push_back("network-start");uint8_t mac[6];assert(ops->ready(ctx,mac)&&mac[0]==2);if(failNetwork)return nullptr;return new LeoWiFiNetworkHandle{*ops,ctx};
}
extern "C" bool leo_wifi_network_copy_name(LeoWiFiNetworkHandle*,char*out,uint32_t n){unlocked();if(failName)return false;assert(n>=4);memcpy(out,"en7",4);return true;}
extern "C" void leo_wifi_network_physical_link(LeoWiFiNetworkHandle*h,bool up){unlocked();order.push_back(up?"link-on":"link-off");if(up){assert(transportStats.link_up);assert(h->ops.enable(h->context)==0);}}
extern "C" void leo_wifi_network_stop(LeoWiFiNetworkHandle*h){unlocked();++stopCalls;order.push_back("network-stop");h->ops.disable(h->context);delete h;}
extern "C" bool leo_wifi_network_receive_ethernet(LeoWiFiNetworkHandle*,const uint8_t*f,uint32_t n){unlocked();assert(n==60&&f[0]==0x55);++rxCalls;order.push_back("receive");return true;}
extern "C" void leo_wifi_network_tx_ready(LeoWiFiNetworkHandle*){unlocked();++creditCalls;order.push_back("credit");}
static void radioOff(){assert(!mapCalls&&!rpcCalls&&!clockCalls&&!openCalls&&!startCalls);}
static void noLeaks(){assert(liveObjects==2&&liveLocks==0&&liveAllocations==0&&!heldLocks);}
static IOS6LeoWiFiController*controller(Disk&disk,IOMedia**media){auto*m=new IOMedia;assert(m->init());m->bytes=disk.count*512;m->reader=[&disk](uint64_t lba,uint8_t*out){return Disk::read(&disk,lba,out);};auto*c=new IOS6LeoWiFiController;assert(c->init());assert(c->start(m));*media=m;assert(c->refs()==2&&m->refs()==2);return c;}
static void finish(IOS6LeoWiFiController*c,IOMedia*m){assert(!pendingWorker&&c->refs()==1);c->release();assert(m->refs()==1&&!m->opened);m->release();noLeaks();}
static void execute(){assert(pendingWorker);auto*p=pendingContext;auto fn=pendingWorker;pendingWorker=nullptr;/* Keep context for scripted worker stop while run() is active. */fn(p,0);pendingContext=nullptr;}
int main(int argc,char**argv){assert(argc==2);std::string test=argv[1];Disk disk;IOMedia*m=nullptr;IOS6LeoWiFiController*c=nullptr;
 if(test=="background-worker"||test=="missing"||test=="malformed"||test=="empty"){networkReady();if(test=="malformed")disk.text("SSID_HEX=48\nSECURITY=WPA2_PSK\n");if(test=="empty")disk.entry(2,0,NAME,0,0);c=controller(disk,&m);if(test=="background-worker")assert(workerPriority==BASEPRI_DEFAULT&&workerPriority<47);execute();radioOff();assert(m->opens==1&&m->closes==1&&zero(&c->configuration,sizeof(c->configuration)));finish(c,m);}
 else if(test=="publication"){
  c=new IOS6LeoWiFiController;assert(c->init());memcpy(c->interfaceName,"en7",4);c->publishConfiguration(true,false);auto*first=c->properties->getObject("NetworkConfiguration");first->retain();c->publishConfiguration(true,false);assert(publications.size()==1&&c->generation==1);c->publishConfiguration(true,true);assert(publications.size()==2&&c->generation==2);auto*d=dynamic_cast<OSDictionary*>(first);assert(!dynamic_cast<OSBoolean*>(d->getObject("AssociationQualified"))->value);first->release();
  failure="dict-set";c->publishConfiguration(false,false);assert(c->generation==2);c->publishConfiguration(false,false);assert(c->generation==3&&publications.size()==3);c->release();radioOff();noLeaks();
 }
 else if(test=="thread-failure"){
  m=new IOMedia;assert(m->init());c=new IOS6LeoWiFiController;assert(c->init());failure="thread";assert(!c->start(m));assert(c->refs()==1&&m->refs()==2&&!pendingWorker);radioOff();c->release();assert(m->refs()==1);m->release();noLeaks();
 }
 else if(test=="publication-failures"){
  c=new IOS6LeoWiFiController;assert(c->init());memcpy(c->interfaceName,"en7",4);
  for(const char*f:{"dictionary","number","string","dict-set","property"}){c->publishConfiguration(true,true);auto old=c->generation;assert(c->properties->getObject("NetworkConfiguration"));failure=f;c->publishConfiguration(false,false);assert(c->generation==old&&!c->hasPublication&&!c->properties->getObject("NetworkConfiguration"));c->publishConfiguration(false,false);assert(c->generation==old+1&&c->hasPublication);}
  c->release();radioOff();noLeaks();
 }
 else if(test=="numeric-snapshot"){
  LeoWiFiControllerState snap{};assert(!ios6leo_wifi_controller_snapshot(nullptr)&&!ios6leo_wifi_controller_snapshot(&snap));controllerStateLock=IOSimpleLockAlloc();assert(!ios6leo_wifi_controller_snapshot(&snap));
  c=new IOS6LeoWiFiController;assert(c->init());c->report.chipid=0x09934329;c->report.inventory_attempted=1;c->report.inventory_result=-15;leo_wifi_session_stats st{};st.active=1;st.association_attempt=3;st.association_result=-19;st.association_cdc_status=23;st.supplicant_status=7;st.command=53;st.address=0x1234;st.fault=-2;c->note(9,-2,&st);
  assert(ios6leo_wifi_controller_snapshot(&snap)&&snap.sequence==1&&snap.stage==9&&snap.chipid==0x09934329&&snap.inventory_result==-15&&snap.attempt==3&&snap.cdc==23&&snap.supplicant==7&&snap.command==53&&snap.address==0x1234&&snap.association_result==-19&&snap.fault==-2);
  controllerState.sequence=UINT32_MAX;c->note(10,0);assert(ios6leo_wifi_controller_snapshot(&snap)&&snap.sequence==1&&snap.stage==10&&!snap.active&&!snap.link);c->release();radioOff();noLeaks();
 }
 else if(test=="registration"){netInitError=EALREADY;ios6leo_prepare_wifi_controller();assert(networkInitialized&&catalogue.calls==1);noLeaks();}
 else if(test=="trylock"){
  c=new IOS6LeoWiFiController;assert(c->init());c->session=&fakeSession;uint8_t frame[60]={0};IOLockLock(c->backendLock);assert(c->transmit(c,frame,60)==LEO_WIFI_TX_RETRY&&!enqueueCalls);IOLockUnlock(c->backendLock);assert(c->enable(c)==0&&c->transmit(c,frame,60)==0&&enqueueCalls==1);c->stop(nullptr);assert(c->transmit(c,frame,60)<0&&enqueueCalls==1);c->cleanup();c->release();noLeaks();
 }
 else{
  if(test=="wpa")disk.text(std::string("SSID_HEX=48004432\nSECURITY=WPA2_PSK\nPMK_HEX=")+PMK+"\n");else disk.text(OPEN);
  c=controller(disk,&m);
  if(test=="stop-before-ready")c->stop(nullptr);
  else if(test=="stop-ready"){networkReady();c->stop(nullptr);}
  else if(test!="bsd-not-ready")networkReady();
  if(test=="open-failure")openResult=-15;
  if(test=="partial-open")openResult=-15,partialOpen=true;
  if(test=="map-failure")failure="map",failureAfter=1;
  if(test=="network-failure")failNetwork=true;
  if(test=="name-failure")failName=true;
  if(test=="poll-failure")faultPoll=true;
  if(test=="join-failure")joinResult=-19;
  if(test=="stop-during-wait"){networkInitialized=0;sleepHook=[c](unsigned){c->stop(nullptr);};}
  if(test=="retain-lifetime"){
   c->release();assert(c->refs()==1&&m->refs()==2);execute();assert(terminated==1&&m->refs()==1&&closeCalls==1&&stopCalls==1);m->release();noLeaks();std::puts("PASS actual controller worker retain spans callbacks and transport cleanup");return 0;
  }
  execute();assert(terminated==1&&threadDeallocated==1&&m->closes==1&&zero(&c->configuration,sizeof(c->configuration)));
  if(test=="bsd-not-ready"||test=="stop-before-ready"||test=="stop-ready"||test=="stop-during-wait"||!TEST_PAYLOAD){radioOff();if(test=="bsd-not-ready"&&TEST_PAYLOAD)assert(sleepCalls==900);}
  else if(test=="map-failure"){assert(mapCalls==2&&!openCalls&&!rpcCalls);}
  else if(test=="open-failure"){assert(openCalls==1&&rpcCalls==1&&!closeCalls&&!startCalls);}
  else if(test=="partial-open"){assert(openCalls==1&&closeCalls==1&&!startCalls);}
  else if(test=="network-failure"){assert(openCalls==1&&startCalls==1&&closeCalls==1&&!stopCalls);}
  else if(test=="name-failure"){assert(stopCalls==1&&closeCalls==1&&!joinCalls);}
  else {assert(openCalls==1&&closeCalls==1&&startCalls==1&&stopCalls==1&&joinCalls==1);if(test=="poll-failure")assert(!rxCalls);else if(test=="join-failure"){for(auto&p:publications)assert(!p.link);}else assert(linkObservedBeforeAdmin&&rxCalls&&creditCalls);}
  if(stopCalls){auto a=std::find(order.begin(),order.end(),"network-stop"),b=std::find(order.begin(),order.end(),"session-close");assert(a<b);assert(!publications.empty()&&!publications.back().ready&&!publications.back().link);}
  finish(c,m);
 }
 for(auto&log:logs){assert(log.find(PMK)==std::string::npos&&log.find("SSID_HEX")==std::string::npos&&log.find("password")==std::string::npos);}std::printf("PASS actual controller %s payload=%d; mock environment only\n",test.c_str(),TEST_PAYLOAD);
}
