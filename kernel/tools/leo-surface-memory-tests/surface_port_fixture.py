"""Unavailable IOKit boundary substitutes; production methods are extracted verbatim."""
PRELUDE = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include <mutex>
#include <vector>
#include <thread>
#include <atomic>
#include <condition_variable>
#include "IOS7LabSurfaceGeometry.h"
typedef int IOReturn;typedef unsigned UInt32;typedef struct Task *task_t;
struct Task {unsigned id,refs=1;};
static thread_local task_t activeTask;
static task_t current_task(){return activeTask;}
static void task_reference(task_t t){++t->refs;}static void task_deallocate(task_t t){assert(t->refs>1);--t->refs;}
enum {kIOReturnSuccess=0,kIOReturnBadArgument=-1,kIOReturnNoMemory=-2,kIOReturnError=-3,kIOReturnUnsupported=-4,kIOReturnNotFound=-5,kIOReturnNoResources=-6,kIOReturnNotReady=-7,kIODirectionInOut=3,kIOMapAnywhere=1,kIOMapCopybackCache=2};
#define IOLog(...) ((void)0)
#define OSDeclareDefaultStructors(x)
#define OSDefineMetaClassAndStructors(x,y)
#define OSDynamicCast(type,obj) dynamic_cast<type *>(obj)
struct OSDictionary {};
struct IOExternalMethodDispatch {};
struct IOExternalMethodArguments {unsigned scalarInputCount=0,scalarOutputCount=0,structureInputSize=0,structureOutputSize=0;uint64_t *scalarInput=0,*scalarOutput=0;void *structureInput=0,*structureOutput=0,*structureInputDescriptor=0,*structureOutputDescriptor=0;};
static unsigned liveObjects,liveMaps,liveLocks,createdMaps,failurePhase,mapFailureAt;
struct OSObject {
 std::atomic<unsigned> refs{1};
 OSObject(){++liveObjects;}virtual ~OSObject(){--liveObjects;}
 void retain(){assert(refs);++refs;}
 void release(){assert(refs);if(--refs==0){free();delete this;}}
 virtual void free(){}
};
struct IOService:OSObject {
 IOService *provider=0;
 virtual bool initWithTask(task_t,void*,UInt32,OSDictionary*){return failurePhase!=1;}
 bool attach(IOService *p){provider=p;return failurePhase!=2;}
 bool start(IOService *){return failurePhase!=3;}
 void detach(IOService *){provider=0;}IOService *getProvider(){return provider;}
 virtual void stop(IOService *){}
 bool terminate(){return true;}
};
struct IOUserClient:IOService {virtual IOReturn clientDied(){return clientClose();}virtual IOReturn clientClose(){return 0;}virtual IOReturn externalMethod(uint32_t,IOExternalMethodArguments*,IOExternalMethodDispatch * = 0,OSObject * = 0,void * = 0){return -4;}};
struct IOLock {std::mutex mutex;bool primary=false;};
static IOLock primary;static IOLock *primaryLock=&primary;
static thread_local unsigned primaryHeld;
static std::atomic<bool> blockMapping{false},mappingEntered{false},mappingGo{false};
static IOLock *IOLockAlloc(){if(failurePhase==4)return 0;++liveLocks;return new IOLock;}
static void IOLockFree(IOLock *p){assert(liveLocks);--liveLocks;delete p;}
static void IOLockLock(IOLock *p){if(!p->primary)assert(!primaryHeld&&"never take client/port mapping lock under primary");p->mutex.lock();if(p->primary)++primaryHeld;}
static void IOLockUnlock(IOLock *p){if(p->primary){assert(primaryHeld);--primaryHeld;}p->mutex.unlock();}
static bool IOLockTryLock(IOLock*p){if(!p->mutex.try_lock())return false;if(p->primary)++primaryHeld;return true;}
struct IOMemoryMap {
 uintptr_t address;unsigned releases=0;
 IOMemoryMap(uintptr_t a):address(a){++liveMaps;}
 uintptr_t getAddress(){assert(!releases);return address;}
 unsigned getLength(){return 614400;}
 void release(){assert(!releases);++releases;--liveMaps;delete this;}
};
struct IOMemoryDescriptor {
 unsigned releases=0,completes=0,serial;uint32_t data[1024]={};std::vector<task_t> mapped;
 explicit IOMemoryDescriptor(unsigned n):serial(n){}
 IOMemoryMap *createMappingInTask(task_t task,unsigned,unsigned){
  assert(!primaryHeld);mapped.push_back(task);++createdMaps;
  if(blockMapping){mappingEntered=true;while(!mappingGo)std::this_thread::yield();}
  if(mapFailureAt==createdMaps)return 0;
  return new IOMemoryMap(0x1000000+task->id*0x100000+serial*0x10000);
 }
 void *getBytesNoCopy(){return data;}
 void release(){assert(!releases);++releases;}
 void complete(int){assert(!completes);++completes;}
};
typedef IOMemoryDescriptor IOBufferMemoryDescriptor;
static unsigned leoWidth=320,leoHeight=480,leoRow=1280,primaryBytes=614400,offscreenHeapBytes;
static IOMemoryDescriptor basePixel(0),baseControl(1);static IOMemoryDescriptor *primaryPixels=&basePixel;
static IOBufferMemoryDescriptor *primaryControl=&baseControl;
static IOMemoryMap *primaryKernelPixels;
enum {IOS7LAB_MAX_OFFSCREEN=64};static const uint32_t primarySurfaceID=1;
static uint32_t activeScanoutSurfaceID=1;
static bool ios7lab_primary_ready(){return true;}
'''
RPC_BOUNDARY = r'''
// Only Mach port allocation/send-right mechanics are mocked; conversion and the
// class-limited failure callback below are extracted from production verbatim.
#define BOARD_CONFIG_QSD8250_LEO 1
#define MIGEXTERN
#define IP_NULL nullptr
#define IP_VALID(port) ((port)!=nullptr)
using io_object_t=OSObject *;
struct TestPort {OSObject *object;};
using ipc_port_t=TestPort *;
enum {IKOT_IOKIT_CONNECT=29};
static bool allocationFails;
static unsigned inputReferencesRemoved,temporaryPortsReleased;
static TestPort *iokit_port_for_object(io_object_t obj,unsigned type){
 assert(type==IKOT_IOKIT_CONNECT);
 if(allocationFails)return 0;
 obj->retain();return new TestPort{obj}; // Connection dictionary owns this ref.
}
static TestPort *ipc_port_make_send(TestPort *port){return port;}
static void iokit_release_port(TestPort *){++temporaryPortsReleased;}
static void iokit_remove_reference(io_object_t obj){++inputReferencesRemoved;obj->release();}
static void noSenders(TestPort *port){
 // Simulate the existing iokit_client_died boundary after sender copyout failure
 // or normal sender death; no callback on a successful send-right conversion.
 auto obj=port->object;obj->retain();
 auto client=dynamic_cast<IOUserClient*>(obj);if(client)client->clientDied();
 obj->release(); // Dictionary removal.
 obj->release(); // Notification's caller reference.
 delete port;
}
struct OtherUserClient:IOUserClient {
 unsigned closes=0;IOReturn clientClose() override {++closes;return 0;}
};
'''
TAIL = r'''
static IOMemoryDescriptor pixel(2),control(3);
static uint32_t info[0x548/4];
static IOExternalMethodArguments arguments(){IOExternalMethodArguments a;a.structureOutput=info;a.structureOutputSize=sizeof(info);return a;}
static IOS7LabSurfaceClient *ordinary(IOSurfaceRoot &root,Task &task){
 IOUserClient *client=0;assert(root.newUserClient(&task,0,0,0,&client)==0&&client);
 return static_cast<IOS7LabSurfaceClient*>(client);
}
static void closeClient(IOUserClient *client){
 // Real IOKit dispatches the virtual close; the host boundary has no port table.
 static_cast<IOS7LabSurfaceClient*>(client)->clientClose();client->release();
}
static void seed(IOS7LabSurfaceClient *producer){
 auto &s=offscreenSurfaces[0];s={};s.id=31;s.references=1;s.width=320;s.height=480;s.rowBytes=1280;s.allocationSize=614400;s.chargedBytes=618496;s.pixelFormat=0x42475241;s.pixels=&pixel;s.control=&control;s.preparedUserBuffer=true;
 s.kernelPixels=new IOMemoryMap((uintptr_t)pixel.data);s.kernelControl=new IOMemoryMap((uintptr_t)control.data);control.data[2]=7;offscreenHeapBytes=s.chargedBytes;
 auto a=arguments();assert(producer->describeOffscreen(31,&a,false)==0&&info[4]==31);
}
static IOReturn releaseID(IOS7LabSurfaceClient *client,uint32_t id){
 uint64_t scalar=id;IOExternalMethodArguments a;a.scalarInput=&scalar;a.scalarInputCount=1;return client->externalMethod(1,&a);
}
static bool mapIn(task_t task){for(auto t:pixel.mapped)if(t==task)return true;return false;}
int main(int argc,char **argv){
 primary.primary=true;unsigned mode=argc>1?atoi(argv[1]):0;
 Task exporter{1},recipient{2},outsider{3};activeTask=&exporter;IOSurfaceRoot root;
 auto producer=ordinary(root,exporter);seed(producer);
 if(mode==1){IOUserClient *denied=(IOUserClient*)1;assert(root.newUserClient(&outsider,0,31,0,&denied)!=0&&denied==0);assert(offscreenSurfaces[0].references==1);closeClient(producer);return 0;}
 if(mode==2){offscreenSurfaces[0].references=UINT32_MAX;IOUserClient *denied=0;assert(root.newUserClient(&exporter,0,31,0,&denied)!=0&&!denied);assert(offscreenSurfaces[0].references==UINT32_MAX);offscreenSurfaces[0].references=1;closeClient(producer);return 0;}
 if(mode==10){
  unsigned objects=liveObjects,locks=liveLocks,maps=liveMaps;
  for(unsigned failure=1;failure<=4;failure++){
   failurePhase=failure;IOUserClient *failed=(IOUserClient*)1;
   assert(root.newUserClient(&exporter,0,31,0,&failed)!=0&&!failed);
   assert(offscreenSurfaces[0].references==1&&liveObjects==objects&&liveLocks==locks&&liveMaps==maps);
   assert(exporter.refs==2);failed=(IOUserClient*)1;
   assert(root.newUserClient(&recipient,0,0,0,&failed)!=0&&!failed&&recipient.refs==1);
   assert(liveObjects==objects&&liveLocks==locks&&liveMaps==maps);
  }
  failurePhase=0;assert(root.newUserClient(&exporter,0,31,0,0)==kIOReturnBadArgument);
  closeClient(producer);assert(!liveMaps&&!liveLocks&&exporter.refs==1);return 0;
 }
 if(mode==11){
  std::vector<IOS7LabSurfaceClient*> clients;
  for(unsigned i=0;i<63;i++)clients.push_back(ordinary(root,recipient));
  IOUserClient *extra=(IOUserClient*)1;assert(root.newUserClient(&recipient,0,0,0,&extra)==kIOReturnNoResources&&!extra);
  for(auto c:clients)closeClient(c);
  auto after=ordinary(root,recipient);closeClient(after);closeClient(producer);
  assert(!liveMaps&&!liveLocks&&exporter.refs==1&&recipient.refs==1);return 0;
 }
 if(mode==23){
  for(unsigned iteration=0;iteration<64;iteration++){
   auto client=ordinary(root,recipient);IOS7LabSurfaceClient *retained=0;
   std::atomic<unsigned> ready{0};std::atomic<bool> go{false};
   std::thread dropping([&]{++ready;while(!go)std::this_thread::yield();client->release();});
   std::thread looking([&]{++ready;while(!go)std::this_thread::yield();retained=IOS7LabSurfaceClient::copyClientForTask(&recipient);});
   while(ready!=2)std::this_thread::yield();go=true;dropping.join();looking.join();
   assert(retained&&"concurrent initial release cannot invalidate a registry lookup");
   assert(retained->clientDied()==0);retained->release();assert(recipient.refs==1);
  }
  closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==16){
  allocationFails=true;auto abandoned=ordinary(root,recipient);
  assert(!iokit_make_connect_port(abandoned)&&inputReferencesRemoved==1);
  auto stale=IOS7LabSurfaceClient::copyClientForTask(&recipient);
  assert(!stale&&"failed Mach port allocation must remove the registry pin");
  assert(recipient.refs==1);closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==17){
  allocationFails=true;IOUserClient *cap=0;assert(root.newUserClient(&exporter,0,31,0,&cap)==0);
  cap->retain();assert(!iokit_make_connect_port(cap)&&inputReferencesRemoved==1);
  auto a=arguments();assert(cap->externalMethod(0,&a)==kIOReturnNotReady);
  assert(offscreenSurfaces[0].references==2);cap->release();
  assert(offscreenSurfaces[0].references==1);closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==18){
  auto consumer=ordinary(root,recipient);auto port=iokit_make_connect_port(consumer);
  assert(port&&inputReferencesRemoved==1&&temporaryPortsReleased==1);
  auto retained=IOS7LabSurfaceClient::copyClientForTask(&recipient);assert(retained);retained->release();
  noSenders(port);assert(!IOS7LabSurfaceClient::copyClientForTask(&recipient)&&recipient.refs==1);
  closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==19){
  allocationFails=true;auto other=new OtherUserClient;other->retain();
  assert(!iokit_make_connect_port(other)&&inputReferencesRemoved==1&&other->refs==1&&!other->closes);
  other->release();closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==20){
  allocationFails=true;auto rejected=ordinary(root,recipient);assert(rejected->clientClose()==0);
  assert(!iokit_make_connect_port(rejected)&&inputReferencesRemoved==1&&recipient.refs==1);
  assert(!IOS7LabSurfaceClient::copyClientForTask(&recipient));closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==21){
  IOUserClient *cap=0;assert(root.newUserClient(&exporter,0,31,0,&cap)==0);
  auto port=iokit_make_connect_port(cap);assert(port&&inputReferencesRemoved==1);
  auto consumer=ordinary(root,recipient);activeTask=&recipient;auto a=arguments();assert(cap->externalMethod(0,&a)==0);
  noSenders(port);assert(offscreenSurfaces[0].references==2);
  closeClient(consumer);closeClient(producer);assert(!liveMaps&&!liveLocks&&pixel.releases==1);return 0;
 }
 if(mode==22){
  IOUserClient *cap=0;assert(root.newUserClient(&exporter,0,31,0,&cap)==0);
  cap->stop(&root);auto a=arguments();assert(cap->externalMethod(0,&a)==kIOReturnNotReady);
  assert(offscreenSurfaces[0].references==2);cap->release();assert(offscreenSurfaces[0].references==1);
  closeClient(producer);assert(!liveMaps&&!liveLocks);return 0;
 }
 if(mode==13){
  // Registry must keep a live reference after the IOServiceOpen result is dropped.
  // A lookup must never retain an object whose OSObject count already reached zero.
  producer->release();producer=0;
  auto retained=IOS7LabSurfaceClient::copyClientForTask(&exporter);
  assert(retained&&"registry must own an OSObject reference, not resurrect it");
  assert(offscreenSurfaces[0].references==1&&!pixel.releases);
  assert(retained->clientDied()==0);
  assert(!IOS7LabSurfaceClient::copyClientForTask(&exporter));
  assert(!pixel.releases&&"lookup pin must outlive clientDied and registry removal");
  retained->release();assert(!liveMaps&&!liveLocks&&exporter.refs==1&&pixel.releases==1);return 0;
 }
 if(mode==14){
  // Provider termination calls stop/detach directly, without clientClose.
  producer->stop(&root);assert(!IOS7LabSurfaceClient::copyClientForTask(&exporter));
  auto a=arguments();assert(producer->externalMethod(0,&a)==kIOReturnNotReady);
  producer->stop(&root);producer->clientClose();producer->release();
  assert(!liveMaps&&!liveLocks&&exporter.refs==1&&pixel.releases==1);return 0;
 }
 if(mode==15){
  // The real IOServiceOpen post-newUserClient policy failure calls close/release.
  auto rejected=ordinary(root,recipient);assert(rejected->clientClose()==0);rejected->release();
  assert(!IOS7LabSurfaceClient::copyClientForTask(&recipient)&&recipient.refs==1);
  auto retry=ordinary(root,recipient);closeClient(retry);closeClient(producer);
  assert(!liveMaps&&!liveLocks&&exporter.refs==1&&recipient.refs==1);return 0;
 }
 if(mode==12){
  IOUserClient *cap=0;assert(root.newUserClient(&exporter,0,1,0,&cap)!=0&&!cap);
  auto a=arguments();assert(producer->describe(&a)==0);assert(root.newUserClient(&exporter,0,1,0,&cap)==0&&cap);
  auto consumer=ordinary(root,recipient);activeTask=&recipient;a=arguments();assert(cap->externalMethod(0,&a)==0&&info[4]==1&&info[0]&&info[2]);
  a=arguments();assert(cap->externalMethod(0,&a)==0&&!info[0]&&!info[1]&&!info[2]&&info[4]==1);
  cap->release();assert(!basePixel.releases&&!baseControl.releases);closeClient(consumer);closeClient(producer);
  assert(!liveMaps&&!liveLocks&&exporter.refs==1&&recipient.refs==1);return 0;
 }
 IOUserClient *cap=0;
 assert(root.newUserClient(&exporter,0,31,0,&cap)==0&&cap&&"native CreateMachPort(type=surfaceID) must export an owned surface");
 assert(offscreenSurfaces[0].references==2);
 auto consumer=ordinary(root,recipient);activeTask=&recipient;auto a=arguments();
 if(mode==3){a.scalarInputCount=1;assert(cap->externalMethod(0,&a)!=0&&offscreenSurfaces[0].references==2);a=arguments();a.structureOutputSize=4;assert(cap->externalMethod(0,&a)!=0);a=arguments();a.structureInputSize=1;assert(cap->externalMethod(0,&a)!=0);a=arguments();a.structureOutputDescriptor=(void*)1;assert(cap->externalMethod(0,&a)!=0);assert(cap->externalMethod(9,&a)!=0);}
 else if(mode==4){auto second=ordinary(root,recipient);assert(cap->externalMethod(0,&a)!=0&&offscreenSurfaces[0].references==2&&!mapIn(&recipient));closeClient(second);assert(cap->externalMethod(0,&a)==0&&mapIn(&recipient));}
 else if(mode==5){mapFailureAt=createdMaps+2;assert(cap->externalMethod(0,&a)!=0&&offscreenSurfaces[0].references==2);mapFailureAt=0;assert(cap->externalMethod(0,&a)==0&&info[0]&&info[2]&&mapIn(&recipient));}
 else if(mode==6){assert(cap->clientClose()==0);assert(cap->externalMethod(0,&a)!=0);assert(offscreenSurfaces[0].references==2);}
 else if(mode==7){closeClient(consumer);consumer=0;assert(cap->externalMethod(0,&a)!=0&&offscreenSurfaces[0].references==2);}
 else if(mode==8){offscreenSurfaces[0].references=UINT32_MAX;assert(cap->externalMethod(0,&a)!=0&&offscreenSurfaces[0].references==UINT32_MAX);offscreenSurfaces[0].references=2;}
 else if(mode==9){
  // Registry and lookup each own a reference before dropping primary.
  // The recipient can close while mapping is blocked; no free, lock inversion or
  // map-into-exporter shortcut is permitted.
  blockMapping=true;mappingGo=false;mappingEntered=false;
  IOReturn imported=-99;std::thread t([&]{activeTask=&recipient;auto x=arguments();imported=cap->externalMethod(0,&x);});
  while(!mappingEntered)std::this_thread::yield();
  std::thread closing([&]{consumer->clientClose();consumer->release();});
  mappingGo=true;t.join();closing.join();consumer=0;blockMapping=false;assert(imported==0);
 }
 else{
  assert(releaseID(producer,31)==0&&offscreenSurfaces[0].references==1&&!pixel.releases);
  assert(cap->externalMethod(0,&a)==0&&info[0]&&info[2]&&info[4]==31&&info[16]==7&&mapIn(&recipient));
  assert(offscreenSurfaces[0].references==2);
  unsigned before=createdMaps;a=arguments();memset(info,0xa5,sizeof(info));
  assert(cap->externalMethod(0,&a)==0&&info[0]==0&&info[1]==0&&info[2]==0&&info[4]==31&&createdMaps==before&&offscreenSurfaces[0].references==2);
  cap->release();cap=0;assert(offscreenSurfaces[0].references==1&&!pixel.releases);
  assert(releaseID(consumer,31)==0&&!offscreenSurfaces[0].id&&pixel.releases==1&&pixel.completes==1&&control.releases==1);
 }
 if(cap)cap->release();if(consumer)closeClient(consumer);closeClient(producer);
 assert(!liveMaps&&!liveLocks&&!offscreenSurfaces[0].id&&offscreenHeapBytes==0);
 assert(exporter.refs==1&&recipient.refs==1&&outsider.refs==1);
 return 0;
}
'''
