#pragma once
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <array>
#include <map>
#include <string>
#include <vector>
#include <functional>
#include <cerrno>
#include <atomic>
using UInt32=uint32_t;using UInt64=uint64_t;using SInt32=int32_t;using IOReturn=int;using boolean_t=int;
constexpr int FALSE=0,KERN_SUCCESS=0,kIOReturnSuccess=0,kIOReturnBadArgument=-1,kIOReturnUnderrun=-2;
constexpr unsigned kIODirectionIn=1,kIODirectionInOut=3,kIOStorageAccessReader=1,kIOMapInhibitCache=1;
inline int liveObjects=0,liveLocks=0,heldLocks=0,liveAllocations=0,mapCalls=0,rpcCalls=0,clockCalls=0;
inline unsigned sleepCalls=0;inline uint64_t clockNs=0;inline std::string failure;inline int failureAfter=0;
inline std::vector<std::string> order;inline std::function<void(unsigned)> sleepHook;
inline bool fault(const char *s){if(failure!=s)return false;if(failureAfter>0){--failureAfter;return false;}failure.clear();return true;}
class OSObject{int references=1;public:OSObject(){++liveObjects;}virtual~OSObject(){--liveObjects;}virtual void free(){}void retain(){assert(references>0);++references;}void release(){assert(references>0);if(!--references){free();delete this;}}int refs()const{return references;}};
class OSBoolean:public OSObject{public:bool value;explicit OSBoolean(bool b):value(b){}};
inline OSBoolean *kOSBooleanTrue=new OSBoolean(true),*kOSBooleanFalse=new OSBoolean(false);
class OSNumber:public OSObject{public:uint64_t value;unsigned bits;static OSNumber*withNumber(uint64_t v,unsigned n){if(fault("number"))return nullptr;auto*r=new OSNumber;r->value=v;r->bits=n;return r;}};
class OSString:public OSObject{public:std::string value;static OSString*withCString(const char *v){if(fault("string"))return nullptr;auto*r=new OSString;r->value=v;return r;}};
class OSDictionary:public OSObject{public:std::map<std::string,OSObject*>values;static OSDictionary*withCapacity(unsigned){return fault("dictionary")?nullptr:new OSDictionary;}bool setObject(const char*k,OSObject*v){if(fault("dict-set"))return false;v->retain();auto i=values.find(k);if(i!=values.end())i->second->release();values[k]=v;return true;}OSObject*getObject(const char*k){auto i=values.find(k);return i==values.end()?nullptr:i->second;}void free()override{for(auto &p:values)p.second->release();values.clear();}};
class OSArray:public OSObject{};
struct Publication{bool ready,link;uint64_t generation;std::string name;};
inline std::vector<Publication> publications;
inline void validatePublication(OSObject *o){
 auto*d=dynamic_cast<OSDictionary*>(o);assert(d&&d->values.size()==5);
 auto*v=dynamic_cast<OSNumber*>(d->getObject("Version"));auto*g=dynamic_cast<OSNumber*>(d->getObject("Generation"));
 auto*r=dynamic_cast<OSBoolean*>(d->getObject("Ready"));auto*l=dynamic_cast<OSBoolean*>(d->getObject("AssociationQualified"));auto*n=dynamic_cast<OSString*>(d->getObject("InterfaceName"));
 assert(v&&v->bits==32&&v->value==1&&g&&g->bits==64&&r&&l&&n);
 for(auto&p:d->values){assert(p.first!="PMK"&&p.first!="SSID"&&p.first!="Password");if(auto*s=dynamic_cast<OSString*>(p.second))assert(s->value.empty()||s->value=="en7");}
 publications.push_back({r->value,l->value,g->value,n->value});
}
class IOService:public OSObject{public:OSDictionary *properties=nullptr;IOService*provider=nullptr;std::string typeName;bool stopped=false;unsigned registered=0;
 virtual bool init(OSDictionary *p=nullptr){(void)p;properties=OSDictionary::withCapacity(8);return properties&&!fault("service-init");}
 virtual IOService*probe(IOService*,SInt32*){return this;}virtual bool start(IOService*p){provider=p;return !fault("service-start");}virtual void stop(IOService*){stopped=true;order.push_back("service-stop");}
 IOService*getProvider(){return provider;}void*metaCast(const char*n){return typeName==n?this:nullptr;}
 bool setProperty(const char*k,OSObject*v){if(fault("property"))return false;if(!strcmp(k,"NetworkConfiguration"))validatePublication(v);return properties->setObject(k,v);}
 bool setProperty(const char*k,bool b){return setProperty(k,b?kOSBooleanTrue:kOSBooleanFalse);}
 bool setProperty(const char*k,unsigned long long v,unsigned bits){auto*n=OSNumber::withNumber(v,bits);if(!n)return false;bool ok=setProperty(k,n);n->release();return ok;}
 void removeProperty(const char*k){auto i=properties->values.find(k);if(i!=properties->values.end()){i->second->release();properties->values.erase(i);}order.push_back("property-remove");}
 void registerService(){++registered;}void free()override{if(properties){properties->release();properties=nullptr;}}
};
#define OSDeclareDefaultStructors(C) public:C(){} virtual~C(){} public:
#define OSDefineMetaClassAndStructors(C,B)
#define OSDynamicCast(C,O) dynamic_cast<C*>(O)
struct IOLock{bool held=false;};
inline IOLock*IOLockAlloc(){if(fault("lock"))return nullptr;++liveLocks;return new IOLock;}
inline void IOLockLock(IOLock*l){assert(l&&!l->held);l->held=true;++heldLocks;}
inline void IOLockUnlock(IOLock*l){assert(l&&l->held);l->held=false;--heldLocks;}
inline bool IOLockTryLock(IOLock*l){assert(l);if(l->held)return false;IOLockLock(l);return true;}
inline void IOLockFree(IOLock*l){assert(!l->held);delete l;--liveLocks;}
inline void*IOMalloc(size_t n){if(fault("malloc"))return nullptr;void*p=malloc(n);if(p)++liveAllocations;return p;}
inline void IOFree(void*p,size_t n){if(p){for(size_t i=0;i<n;i++)assert(((uint8_t*)p)[i]==0);free(p);--liveAllocations;}}
using IOInterruptState=unsigned;
struct IOSimpleLock{bool held=false;};
inline IOSimpleLock*IOSimpleLockAlloc(){static IOSimpleLock lock;return fault("simple-lock")?nullptr:&lock;}
inline IOInterruptState IOSimpleLockLockDisableInterrupt(IOSimpleLock*l){assert(l&&!l->held);l->held=true;return 0;}
inline void IOSimpleLockUnlockEnableInterrupt(IOSimpleLock*l,IOInterruptState){assert(l&&l->held);l->held=false;}
inline void OSMemoryBarrier(){std::atomic_thread_fence(std::memory_order_seq_cst);}
inline uint64_t mach_absolute_time(){clockNs+=1000;return clockNs;}
inline void absolutetime_to_nanoseconds(uint64_t t,uint64_t*n){*n=t;}
inline void IOSleep(unsigned ms){clockNs+=(uint64_t)ms*1000000U;++sleepCalls;if(sleepHook)sleepHook(ms);}
inline boolean_t ml_set_interrupts_enabled(boolean_t enabled){return enabled;}
inline std::vector<std::string> logs;
inline void IOLog(const char*fmt,...){char b[1024];va_list args;va_start(args,fmt);vsnprintf(b,sizeof(b),fmt,args);va_end(args);logs.emplace_back(b);}
class IOMemoryMap:public OSObject{public:std::array<uint32_t,1024>words{};uintptr_t getAddress(){return (uintptr_t)words.data();}};
class IOMemoryDescriptor:public OSObject{public:static IOMemoryDescriptor*withPhysicalAddress(uint32_t p,unsigned n,unsigned){assert(n==4096&&(p==0xa0300000U||p==0xa8600000U||p==0xa9000000U));++mapCalls;return fault("descriptor")?nullptr:new IOMemoryDescriptor;}IOMemoryMap*map(unsigned){return fault("map")?nullptr:new IOMemoryMap;}};
class IOBufferMemoryDescriptor:public OSObject{public:std::array<uint8_t,512>bytes{};static IOBufferMemoryDescriptor*withOptions(unsigned,unsigned n,unsigned){assert(n==512);return fault("bounce")?nullptr:new IOBufferMemoryDescriptor;}void*getBytesNoCopy(){return bytes.data();}void free()override{for(auto v:bytes)assert(!v);}unsigned readBytes(unsigned off,void*out,unsigned n){assert(off+n<=512);memcpy(out,bytes.data()+off,n);return n;}};
class IOMedia:public IOService{public:unsigned blockSize=512,opens=0,closes=0,reads=0;uint64_t bytes=0;bool whole=true,opened=false;std::function<int(uint64_t,uint8_t*)>reader;
 bool isWhole(){return whole;}unsigned getPreferredBlockSize(){return blockSize;}uint64_t getSize(){return bytes;}bool open(IOService*,unsigned,unsigned){++opens;opened=!fault("media-open");return opened;}void close(IOService*){assert(opened);opened=false;++closes;order.push_back("media-close");}
 IOReturn read(IOService*,uint64_t off,IOBufferMemoryDescriptor*b,UInt64*actual){assert(opened&&!(off&511U));++reads;int e=reader(off/512U,b->bytes.data());*actual=e?0:(fault("short-read")?511:512);return e;}
};
class IOBlockStorageDriver:public IOService{};
class IOCatalogue{public:unsigned calls=0;bool addDrivers(OSArray*,bool){++calls;return !fault("catalogue");}};
inline IOCatalogue catalogue;inline IOCatalogue *gIOCatalogue=&catalogue;
inline OSObject*OSUnserializeXML(const char*){return fault("xml")?nullptr:new OSArray;}
using wait_result_t=int;using kern_return_t=int;using thread_t=void*;using integer_t=int;using thread_continue_t=void(*)(void*,wait_result_t);
#define THREAD_NULL nullptr
inline void(*pendingWorker)(void*,wait_result_t)=nullptr;inline void*pendingContext=nullptr;inline int terminated=0,threadDeallocated=0;
inline int workerPriority=-1;constexpr int BASEPRI_DEFAULT=31;
inline kern_return_t kernel_thread_start(void(*fn)(void*,wait_result_t),void*p,thread_t*out){if(fault("thread"))return -1;assert(!pendingWorker);pendingWorker=fn;pendingContext=p;*out=p;workerPriority=81;return 0;}
extern "C" inline kern_return_t kernel_thread_start_priority(void(*fn)(void*,wait_result_t),void*p,int priority,thread_t*out){auto r=kernel_thread_start(fn,p,out);if(!r)workerPriority=priority;return r;}
inline void thread_deallocate(thread_t){++threadDeallocated;}
extern "C" inline void thread_terminate_self(){++terminated;}
inline void runWorker(){assert(pendingWorker);auto fn=pendingWorker;auto p=pendingContext;pendingWorker=nullptr;pendingContext=nullptr;fn(p,0);}
inline int netInitError=0;inline void(*netReadyCallback)()=nullptr;
extern "C" inline int net_init_add(void(*fn)()){netReadyCallback=fn;return netInitError;}
