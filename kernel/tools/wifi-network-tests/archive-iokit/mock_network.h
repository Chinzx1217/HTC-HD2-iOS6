#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
#include <deque>
#include <string>
#include <mutex>
#include <iostream>
#include <cstdlib>
typedef uint32_t UInt32;typedef uint64_t UInt64;typedef uint32_t IOOptionBits;typedef int IOReturn;
static const int kIOReturnSuccess=0,kIOReturnBadArgument=-1,kIOReturnNotReady=-2,kIOReturnNoMemory=-3,
 kIOReturnNoResources=-4,kIOReturnUnsupported=-5,kIOReturnIOError=-6;
static const uint32_t kIOReturnOutputSuccess=0,kIOReturnOutputDropped=1,kIOReturnOutputStall=0x102;
static const uint32_t kIONetworkLinkValid=1,kIONetworkLinkActive=2,kIOMediumEthernetAuto=1,
 kIOPacketFilterUnicast=1,kIOPacketFilterBroadcast=2;
static const int MBUF_DONTWAIT=0;
inline std::string fail;
inline bool fault(const char*n){if(fail==n){fail="";return true;}return false;}
inline int objects=0,interfaceRegistrations=0,controllerRegistrations=0;
class OSObject{
 int refs=1;
public:
 OSObject(){++objects;}virtual~OSObject(){--objects;}
 virtual void free(){};void retain(){++refs;}void release(){assert(refs>0);if(!--refs){free();delete this;}}
};
#define OSDeclareDefaultStructors(C) public:C(){} virtual~C(){} private:
#define OSDefineMetaClassAndStructors(C,B)
#define OSDynamicCast(C,o) dynamic_cast<C*>(o)
class OSDictionary:public OSObject{
 std::vector<OSObject*> held;
public:
 static OSDictionary*withCapacity(unsigned){return fault("dictionary")?nullptr:new OSDictionary;}
 void add(OSObject*o){o->retain();held.push_back(o);}
 ~OSDictionary(){for(auto*o:held)o->release();}
};
class IOWorkLoop:public OSObject{public:std::recursive_mutex gate;static IOWorkLoop*workLoop(){return fault("workloop")?nullptr:new IOWorkLoop;}};
class IOService:public OSObject{
 IOService*provider=nullptr;
public:
 virtual bool init(OSDictionary* =nullptr){return !fault("init");}
 virtual bool start(IOService*){return !fault("base-start");}
 virtual void stop(IOService*){};virtual IOWorkLoop*getWorkLoop()const{return nullptr;}
 bool attach(IOService*p){if(fault("attach"))return false;provider=p;return true;}
 void detach(IOService*){provider=nullptr;}IOService*getProvider(){return provider;}
 void setName(const char*){}void setProperty(const char*,const char*){}
 virtual void registerService(){++controllerRegistrations;}
};
class IOCommandGate:public OSObject{
 OSObject*owner;IOWorkLoop*loop;
public:
 typedef IOReturn(*Action)(OSObject*,void*,void*,void*,void*);
 IOCommandGate(OSObject*o,IOWorkLoop*l):owner(o),loop(l){}
 IOReturn runAction(Action a,void*x=nullptr,void*y=nullptr,void*z=nullptr,void*w=nullptr){
  std::lock_guard<std::recursive_mutex>g(loop->gate);return a(owner,x,y,z,w);}
};
struct Packet{std::vector<std::vector<uint8_t>> chunks;size_t declared=0;bool freed=false;};
typedef Packet*mbuf_t;
inline std::vector<Packet*> packets;
inline Packet*packet(std::vector<std::vector<uint8_t>>data,size_t declared=0){
 auto*p=new Packet;p->chunks=data;for(auto&x:data)p->declared+=x.size();if(declared)p->declared=declared;packets.push_back(p);return p;}
inline void packetFree(Packet*p){assert(p&&!p->freed);p->freed=true;}
inline size_t mbuf_pkthdr_len(Packet*p){assert(!p->freed);return p->declared;}
inline int mbuf_copydata(Packet*p,size_t off,size_t n,void*dst){
 assert(!p->freed);std::vector<uint8_t>b;for(auto&x:p->chunks)b.insert(b.end(),x.begin(),x.end());
 if(off+n>b.size())return -1;memcpy(dst,b.data()+off,n);return 0;}
inline int mbuf_copyback(Packet*p,size_t off,size_t n,const void*src,int){
 assert(!p->freed);if(fault("copyback")||off)return -1;p->chunks={{(const uint8_t*)src,(const uint8_t*)src+n}};p->declared=n;return 0;}
class IONetworkInterface:public IOService{
public:
 inline static std::vector<std::vector<uint8_t>> received;
 inline static IONetworkInterface*last=nullptr;IONetworkInterface(){last=this;}~IONetworkInterface(){if(last==this)last=nullptr;}
 void registerService()override{++interfaceRegistrations;}
 unsigned inputPacket(Packet*p,unsigned n,unsigned){std::vector<uint8_t>b(n);assert(!mbuf_copydata(p,0,n,b.data()));received.push_back(b);packetFree(p);return 1;}
};
struct IOEthernetAddress{uint8_t bytes[6];};
class IONetworkMedium:public OSObject{
public:
 static IONetworkMedium*medium(unsigned,uint64_t){return fault("medium")?nullptr:new IONetworkMedium;}
 static bool addMedium(OSDictionary*d,IONetworkMedium*m){if(fault("add-medium"))return false;d->add(m);return true;}
};
class IOOutputQueue;
class IOEthernetController:public IOService{
 IOOutputQueue*queue=nullptr;IOCommandGate*gate=nullptr;IOWorkLoop*loopHeld=nullptr;OSDictionary*media=nullptr;
public:
 unsigned linkFlags=0;
 virtual bool createWorkLoop(){return true;}
 virtual IOOutputQueue*createOutputQueue(){return nullptr;}
 bool start(IOService*)override;
 void free()override;
 IOOutputQueue*getOutputQueue(){return queue;}IOCommandGate*getCommandGate(){return gate;}
 bool publishMediumDictionary(OSDictionary*d){if(fault("publish-medium"))return false;d->retain();media=d;return true;}
 bool setCurrentMedium(const IONetworkMedium*){return !fault("current-medium");}
 bool setLinkStatus(unsigned f,const IONetworkMedium* =nullptr){linkFlags=f;return true;}
 bool attachInterface(IONetworkInterface**o,bool reg){if(fault("interface"))return false;*o=new IONetworkInterface;if(reg)(*o)->registerService();return true;}
 void detachInterface(IONetworkInterface*,bool){}
 virtual UInt32 outputPacket(mbuf_t,void*){return kIOReturnOutputDropped;}
 mbuf_t allocatePacket(UInt32 n){return fault("packet-alloc")?nullptr:packet({std::vector<uint8_t>(n)});}
 void freePacket(mbuf_t p){packetFree(p);}
};
class IOOutputQueue:public OSObject{
 IOEthernetController*target;
public:
 bool running=false,stalled=false,servicePending=false;unsigned capacity=0;std::deque<Packet*>pending;
 IOOutputQueue(IOEthernetController*t,unsigned c):target(t),capacity(c){}
 ~IOOutputQueue(){flush();}
 bool setCapacity(unsigned c){if(fault("capacity"))return false;capacity=c;return true;}
 bool start(){if(fault("queue-start"))return false;running=true;stalled=false;return true;}
 bool stop(){bool r=running;running=false;stalled=false;servicePending=false;return r;}
 unsigned flush(){unsigned n=pending.size();for(auto*p:pending)packetFree(p);pending.clear();return n;}
 bool service(unsigned){servicePending=true;return stalled;}
 void pump(){if(servicePending){stalled=false;servicePending=false;}drain();}
 void drain(){while(running&&!stalled&&!pending.empty()){
  Packet*p=pending.front();unsigned result=target->outputPacket(p,nullptr);
  if(result==kIOReturnOutputStall){assert(!p->freed);stalled=true;break;}
  assert(p->freed);pending.pop_front();}}
 void enqueue(Packet*p){assert(!p->freed);if(pending.size()>=capacity){packetFree(p);return;}pending.push_back(p);drain();}
};
class IOBasicOutputQueue:public IOOutputQueue{public:enum{kServiceAsync=1};IOBasicOutputQueue(IOEthernetController*t,unsigned c):IOOutputQueue(t,c){}};
class IOGatedOutputQueue:public IOBasicOutputQueue{
public:IOGatedOutputQueue(IOEthernetController*t,unsigned c):IOBasicOutputQueue(t,c){}
 static IOOutputQueue*withTarget(IOEthernetController*t,IOWorkLoop*,unsigned c){return fault("queue")?nullptr:new IOGatedOutputQueue(t,c);}
};
inline bool IOEthernetController::start(IOService*p){
 if(!IOService::start(p)||!createWorkLoop())return false;
 loopHeld=getWorkLoop();assert(loopHeld);loopHeld->retain();gate=new IOCommandGate(this,loopHeld);queue=createOutputQueue();return true;}
inline void IOEthernetController::free(){if(queue)queue->release();if(gate)gate->release();if(loopHeld)loopHeld->release();if(media)media->release();IOService::free();}
