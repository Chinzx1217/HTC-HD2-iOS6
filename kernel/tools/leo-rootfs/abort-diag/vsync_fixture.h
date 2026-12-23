
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <strings.h>
#include "IOS7LeoGraphicsState.h"
typedef int IOReturn;typedef uint64_t AbsoluteTime,io_user_reference_t,mach_port_t;
typedef uint64_t OSAsyncReference64[8];
enum{kIOReturnSuccess=0,kIOReturnNotReady=-1,kIOReturnBadArgument=-2,NSEC_PER_USEC=1000,MACH_SEND_TIMED_OUT=0x10000004};
#define IPC_PORT_VALID(x) ((x)!=0)
#define __OSAbsoluteTime(x) (x)
#define IOLog(...) ((void)0)
static uint64_t tick,sendEnd;static unsigned sends,lockDepth,portRefs;static bool failCopy;static int sendResult;static uint64_t payload[6];
static uint64_t mach_absolute_time(){return tick;}
static void clock_interval_to_absolutetime_interval(unsigned a,unsigned,AbsoluteTime*b){*b=a;}
static void IOLockLock(void*){assert(!lockDepth);++lockDepth;}static void IOLockUnlock(void*){assert(lockDepth==1);--lockDepth;}
static mach_port_t ipc_port_copy_send(mach_port_t p){assert(!lockDepth);if(failCopy)return 0;++portRefs;return p;}
static void releaseNotificationPort(mach_port_t){assert(!lockDepth&&portRefs);--portRefs;}
static void setAsyncReference64(OSAsyncReference64,mach_port_t,io_user_reference_t,io_user_reference_t){}
static LeoGraphicsState leo_graphics_state;static bool leo_graphics_try(){return true;}static void leo_graphics_unlock(){}
struct LeoGraphicsCall{uint64_t transaction;uint32_t surface,reason,mismatch;bool backend;};
static void leo_graphics_note(LeoGraphicsEvent,bool,bool){}static void leo_graphics_send_attempt(){}static void leo_graphics_send_result(unsigned){}
struct IOTimerEventSource{uint64_t target=0;unsigned arms=0,cancels=0;int result=0;void retain(){}void release(){}
 IOReturn wakeAtTime(AbsoluteTime t){assert(!lockDepth);target=t;++arms;return result;}
 IOReturn setTimeoutUS(unsigned us){return wakeAtTime(tick+us);}
 void cancelTimeout(){assert(!lockDepth);target=0;++cancels;}};
struct IOS7LabFramebufferClient{
 void*transactionLock=(void*)1;IOTimerEventSource timer,*vsyncTimer=&timer;
 bool vsyncClosed=false,vsyncRequested=true,vsyncEnabled=true;uint64_t vsyncGeneration=1,vsyncCount=0;
 uint64_t vsyncDeadline=0,vsyncDeadlineGeneration=0;mach_port_t vsyncPort=1;io_user_reference_t vsyncCallback=2,vsyncRefcon=3;
 bool changeGenerationOnSend=false;void retain(){}void release(){}
 IOReturn sendAsyncResult64(OSAsyncReference64,IOReturn,io_user_reference_t*v,unsigned n){assert(!lockDepth&&n==6&&portRefs==1);memcpy(payload,v,sizeof(payload));++sends;tick=sendEnd;if(changeGenerationOnSend)++vsyncGeneration;return sendResult;}
 IOReturn sendAsyncResult64NonBlocking(OSAsyncReference64 r,IOReturn x,io_user_reference_t*v,unsigned n){return sendAsyncResult64(r,x,v,n);}
 LeoGraphicsEvent graphicsEvent(unsigned,unsigned,IOReturn,const LeoGraphicsCall&){return {};}
 IOReturn applyVsyncTimer(bool,uint64_t);void emitVsyncGated(IOTimerEventSource*);void stopVsyncGated();
};
