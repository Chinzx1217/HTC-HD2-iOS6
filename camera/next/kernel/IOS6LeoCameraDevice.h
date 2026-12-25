#ifndef IOS6_LEO_CAMERA_DEVICE_H
#define IOS6_LEO_CAMERA_DEVICE_H
/* The camera for one program: running pictures 648x480, 10-bit raw. Included once by IOS7LeoHIDTouch.cpp behind IOS6LeoCamera.h.
 *
 * All hardware work is done by one thread per use (cam_session). The client only leaves wishes and sleeps with a limit, so
 * closing, crashing or being killed can never stop in the middle of a register sequence. The thread ends, and switches the sensor,
 * the bus interface, the clocks and the pins off, when
 *   - the client closes, is killed or calls STOP;
 *   - the client has not asked for a picture for 3 s (an app that hangs, or is suspended behind the home screen);
 *   - no picture came for 2 s, the bus reported a fault, or the start took more than 4 s;
 *   - the screen is off.
 * The thread keeps the client object (retain), so the memory it copies into cannot go away under it.
 * Not covered: an access to the picture block that never returns. Then the thread, and most likely the processor, stands still. */
#include "IOS6LeoBackgroundThread.h"
#include "hd2cam_abi.h"
extern "C" {
#include <kern/task.h>
}
extern "C" void proc_selfname(char *,int);
extern "C" void thread_terminate_self(void);

typedef char hd2cam_same_picture[(HD2CAM_WIDTH==CAM_W&&HD2CAM_HEIGHT==CAM_H&&HD2CAM_ROW==CAM_ROW)?1:-1];

static IOLock *camLock;                                            /* everything below that is not only the thread's */
static bool camOpen;                                               /* one client, until its thread has ended */

class IOS6LeoCameraDevice:public IOService{
 OSDeclareDefaultStructors(IOS6LeoCameraDevice);
public:
 virtual IOReturn newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler);
};
class IOS6LeoCameraClient:public IOUserClient{
 OSDeclareDefaultStructors(IOS6LeoCameraClient);
 IOBufferMemoryDescriptor *shared;IOMemoryMap *map;
 bool counted,running,ended,halt,want,ready,mixed,lightNew;
 uint32_t why,number,lines,gain;uint64_t asked;
 static unsigned quit(void *);
 static bool wants(void *);
 static void take(void *,const uint8_t *,bool,bool);
 static bool light(void *,uint32_t *,uint32_t *,bool);
 static void work(void *,wait_result_t);
 void askStop(void);
public:
 virtual bool initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties);
 virtual void free(void);
 virtual IOReturn clientClose(void);
 virtual IOReturn externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *d=0,OSObject *t=0,void *r=0);
};
OSDefineMetaClassAndStructors(IOS6LeoCameraDevice,IOService);
OSDefineMetaClassAndStructors(IOS6LeoCameraClient,IOUserClient);

IOReturn IOS6LeoCameraDevice::newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler)
{
 char name[32];bzero(name,sizeof(name));
 if(!handler)return kIOReturnBadArgument;
 *handler=0;
 if(type||task!=current_task())return kIOReturnBadArgument;
 proc_selfname(name,sizeof(name)-1);
 if(strncmp(name,HD2CAM_PROGRAM,sizeof(name)))return kIOReturnNotPermitted; /* against accidents; a name can be chosen */
 /* the service itself is only there with leo_camera=1 */
 if(camStuck)return kIOReturnOffline;
 if(!leoAuxBusOwner||!camFound||camEdges<0)return kIOReturnNotReady;  /* chip not identified, or the picture block never used, in this boot */
 IOLockLock(camLock);
 bool mine=!camOpen;if(mine)camOpen=true;
 IOLockUnlock(camLock);
 if(!mine)return kIOReturnBusy;
 IOS6LeoCameraClient *c=new IOS6LeoCameraClient;
 if(!c||!c->initWithTask(task,security,type,properties)){               /* a client that counted gives camOpen back in free() */
  if(c)c->release();
  IOLockLock(camLock);camOpen=false;IOLockUnlock(camLock);return kIOReturnNoMemory;
 }
 if(!c->attach(this)){c->release();return kIOReturnError;}
 if(!c->start(this)){c->detach(this);c->release();return kIOReturnError;}
 *handler=c;return kIOReturnSuccess;
}

bool IOS6LeoCameraClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 shared=0;map=0;counted=running=ended=halt=want=ready=mixed=lightNew=false;why=number=lines=gain=0;asked=0;
 if(!task||!IOUserClient::initWithTask(task,security,type,properties))return false;
 shared=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryKernelUserShared,CAM_BYTES,4096);
 if(!shared)return false;
 bzero(shared->getBytesNoCopy(),CAM_BYTES);
 map=shared->createMappingInTask(task,0,kIOMapAnywhere|kIOMapCopybackCache,0,CAM_BYTES);
 if(!map)return false;
 counted=true;return true;
}
void IOS6LeoCameraClient::free(void)                                  /* only after the thread gave its reference back */
{
 if(map){map->release();map=0;}
 if(shared){bzero(shared->getBytesNoCopy(),CAM_BYTES);shared->release();shared=0;}
 if(counted){IOLockLock(camLock);camOpen=false;IOLockUnlock(camLock);counted=false;}
 IOUserClient::free();
}
void IOS6LeoCameraClient::askStop(void)
{
 IOLockLock(camLock);halt=true;IOLockWakeup(camLock,&ready,false);IOLockUnlock(camLock);
}
IOReturn IOS6LeoCameraClient::clientClose(void){askStop();terminate();return kIOReturnSuccess;} /* also when the program dies */

/* ---- called by the thread ---- */
unsigned IOS6LeoCameraClient::quit(void *who)
{
 IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;
 IOLockLock(camLock);bool closed=c->halt;uint64_t asked=c->asked;IOLockUnlock(camLock);
 if(closed)return CAM_END_CLOSED;
 if(IOS6LeoCameraBus::now()>asked+3000000000ULL)return CAM_END_NO_TAKER;
 return ios6leo_display_is_dark()?(unsigned)CAM_END_SCREEN_OFF:(unsigned)CAM_END_NONE;
}
bool IOS6LeoCameraClient::wants(void *who){IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;IOLockLock(camLock);bool w=c->want;IOLockUnlock(camLock);return w;}
void IOS6LeoCameraClient::take(void *who,const uint8_t *raw,bool last,bool torn)
{
 IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;
 if(!last){bcopy(raw,c->shared->getBytesNoCopy(),HD2CAM_BYTES);return;}  /* want is set: the program is not reading now */
 IOLockLock(camLock);
 c->want=false;c->ready=true;c->mixed=torn;c->number++;IOLockWakeup(camLock,&c->ready,false);
 IOLockUnlock(camLock);
}
bool IOS6LeoCameraClient::light(void *who,uint32_t *l,uint32_t *g,bool done)
{
 IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;
 IOLockLock(camLock);
 bool r=c->lightNew;
 if(!done){*l=c->lines;*g=c->gain;}
 else if(c->lines==*l&&c->gain==*g)c->lightNew=false;                 /* a newer wish stays */
 IOLockUnlock(camLock);return r;
}
void IOS6LeoCameraClient::work(void *who,wait_result_t)
{
 IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;
 const LeoCamTaker taker={c,quit,wants,take,light};
 unsigned why=cam_session(&taker);
 IOLog("IOS6LEO CAMERA app: ended, reason %u, %u pictures taken\n",why,(unsigned)c->number);
 OSMemoryBarrier();camBusy=0;
 IOLockLock(camLock);c->why=why;c->ended=true;c->want=false;IOLockWakeup(camLock,&c->ready,false);IOLockUnlock(camLock);
 c->release();
 thread_terminate_self();
}

IOReturn IOS6LeoCameraClient::externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *,OSObject *,void *)
{
 IOReturn r=kIOReturnBadArgument;
 if(!a||isInactive())return kIOReturnNotReady;
 IOLockLock(camLock);
 switch(selector){
 case HD2CAM_START:{
  if(a->scalarOutputCount<2U)break;
  r=kIOReturnBusy;
  if(running||halt||!OSCompareAndSwap(0,1,&camBusy))break;              /* once per opening; camBusy: the serial test may be running */
  asked=IOS6LeoCameraBus::now();running=true;retain();
  thread_t thread=THREAD_NULL;
  if(kernel_thread_start_priority(work,this,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&thread)!=KERN_SUCCESS){
   running=false;camBusy=0;IOLockUnlock(camLock);release();return kIOReturnNoResources;
  }
  thread_deallocate(thread);
  a->scalarOutput[0]=map->getAddress();a->scalarOutput[1]=HD2CAM_BYTES;a->scalarOutputCount=2;r=kIOReturnSuccess;break;}
 case HD2CAM_PICTURE:{
  if(a->scalarInputCount<1U||a->scalarOutputCount<4U)break;
  if(!running){r=kIOReturnNotOpen;break;}
  uint32_t ms=a->scalarInput[0]>500ULL?500U:(uint32_t)a->scalarInput[0];
  asked=IOS6LeoCameraBus::now();if(!ready&&!ended)want=true;
  if(!ready&&!ended&&!halt&&ms){
   AbsoluteTime until;clock_interval_to_deadline(ms,kMillisecondScale,&until);
   while(!ready&&!ended&&!halt){
    int woke=IOLockSleepDeadline(camLock,&ready,until,THREAD_ABORTSAFE);
    if(woke!=THREAD_AWAKENED)break;                                    /* time is up, or the program is being killed */
   }
  }
  a->scalarOutput[0]=ready?HD2CAM_NEW:ended||halt?HD2CAM_ENDED:HD2CAM_WAITING;
  a->scalarOutput[1]=ended?why:halt?(uint32_t)CAM_END_CLOSED:0U;
  a->scalarOutput[2]=number;a->scalarOutput[3]=mixed?1U:0U;a->scalarOutputCount=4;
  ready=false;r=kIOReturnSuccess;break;}
 case HD2CAM_LIGHT:
  if(a->scalarInputCount<2U||a->scalarInput[0]<4U||a->scalarInput[0]>986U||a->scalarInput[1]<32U||a->scalarInput[1]>512U)break;
  lines=(uint32_t)a->scalarInput[0];gain=(uint32_t)a->scalarInput[1];lightNew=true;r=kIOReturnSuccess;break;
 case HD2CAM_STOP:halt=true;IOLockWakeup(camLock,&ready,false);r=kIOReturnSuccess;break;
 default:r=kIOReturnUnsupported;
 }
 IOLockUnlock(camLock);return r;
}

/* At start-up only an object is published. No pin, clock or register is touched before the app opens it. */
static void ios6leo_register_camera(IOService *platform)
{
 int allowed=0;
 if(!PE_parse_boot_argn("leo_camera",&allowed,sizeof(allowed))||allowed<=0)return;
 camLock=IOLockAlloc();IOS6LeoCameraDevice *d=camLock?new IOS6LeoCameraDevice:0;
 if(!d)return;
 if(!d->init()||!d->attach(platform)){d->release();return;}
 if(!d->start(platform)){d->detach(platform);d->release();return;}
 d->registerService();IOLog("IOS6LEO CAMERA device offered; needs \"camera id\" and a good \"camera raw\" first\n");
}
#endif
