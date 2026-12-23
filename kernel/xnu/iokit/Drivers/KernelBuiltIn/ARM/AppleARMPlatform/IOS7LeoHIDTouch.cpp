#if defined(BOARD_CONFIG_QSD8250_LEO)
/* Real Type2A controller reports through the original iOS6 IOHIDLib queue.
 * GPIO Consumer buttons use a second independent instance; no userland
 * routing helpers or synthetic contacts are introduced. */
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#ifdef enqueue
#undef enqueue
#endif
#include <IOKit/IOSharedDataQueue.h>
#include <IOKit/IODataQueueShared.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <libkern/c++/OSArray.h>
/* Native iOS 6 serialization is 16-byte header plus 104-byte digitizers.
 * The original CreateWithData reader and host parser tests verify those
 * offsets; only actual validated Type2A reports are delivered. */
#ifndef LEO_TOUCH_DELIVER
#define LEO_TOUCH_DELIVER 1
#endif
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include "IOS7LeoTouchTransport.h"
#include "IOS6LeoProcComm.h"
#include "leo_touch_bus_clear.h"
#include "IOS7LeoTouchWire.h"
#include "IOS7LeoTouchQueue.h"
#include "leo_touch_tap.h"
#include "IOS6LeoButtons.h"
#include "IOS6LeoButtonWire.h"
#include "IOS6LeoBacklightProtocol.h"
#include "IOS6LeoPowerButton.h"
#include <libkern/c++/OSBoolean.h>
#include "IOS7LeoTouchObservation.h"
extern "C" {
#include <mach/mach_time.h>
#include <mach/vm_param.h>
extern "C" void ios6leo_boot_logo_tick(void);
extern "C" int ios6leo_display_is_dark(void);
extern "C" volatile unsigned int leo_boot_keys_busy; /* matrix shared with the boot-key interrupt sampler */
extern "C" int ios6leo_boot_verbose_toggle(void); /* pe_qsd8250_leo.c: logo/verbose while booting */
extern int proc_selfpid(void);
}
static volatile UInt32 leo_touch_observer_guard,leo_touch_observer_loss,leo_touch_observer_unknown;
static LeoTouchObservation leo_touch_observer_state;
static void leo_touch_observer_lost(void)
{
 for(unsigned n=0;n<4;n++){
  UInt32 old=leo_touch_observer_loss;if(old==UINT32_MAX)return;
  if(OSCompareAndSwap(old,old+1U,&leo_touch_observer_loss))return;
 }
 (void)OSCompareAndSwap(0,1,&leo_touch_observer_unknown);
}
extern "C" uint32_t ios7leo_touch_observe(LeoTouchObservation *out)
{
 if(!out || out->version!=IOS7_LEO_TOUCH_OBSERVATION_VERSION)return 0;
 if(!OSCompareAndSwap(0,1,&leo_touch_observer_guard)){leo_touch_observer_lost();return 0;}
 *out=leo_touch_observer_state;out->version=IOS7_LEO_TOUCH_OBSERVATION_VERSION;
 out->loss=leo_touch_observer_unknown?UINT32_MAX:leo_touch_observer_loss;
 OSMemoryBarrier();leo_touch_observer_guard=0;return out->known?1U:0U;
}
static void leo_touch_inc(unsigned *value) {if(*value!=UINT32_MAX)++*value;}
/* Touch sampling: 20 ms while idle (unchanged); while a finger is down the
 * controller is sampled on an absolute 8 ms cadence so each report is picked
 * up within one period instead of 20 ms + handler time. Opt-in: boot-arg
 * leo_touch_fast=1 (default 0 = the fixed 20 ms re-arm). */
extern "C" int leo_trace;
static int leoTouchFast=-1;
static uint64_t leoTouchFastDeadline;
static uint32_t leoTouchStats[8];
/* out[0] transport polls      out[1] I2C report reads
 * out[2] valid reports        out[3] down events   out[4] move events
 * out[5] up events            out[6] ticks taken on the fast 8 ms cadence
 * out[7] bits 23:0 longest poll() in microseconds, bit 24 fast sampling
 *        enabled, bit 25 finger down now, bits 31:26 taps kept still although the
 *        finger moved more than 10 points (leo_touch_tap, stops at 63) */
static LeoTouchTap leoTouchTap;
extern "C" void ios6leo_touch_stats(uint32_t out[8])
{
 if(!out)return;
 for(unsigned i=0;i<8;i++)out[i]=leoTouchStats[i];
}

class IOS7LeoHIDQueue : public IOSharedDataQueue {
 OSDeclareDefaultStructors(IOS7LeoHIDQueue)
 UInt32 producerTail;
 struct _notifyMsg privateNotification;
 static void queueBarrier(void *) {OSMemoryBarrier();}
 static void queueNotify(void *cookie) {
  ((IOS7LeoHIDQueue *)cookie)->sendDataAvailableNotification();
 }
public:
 virtual Boolean initWithCapacity(UInt32 size) {
  producerTail=0;
  if(size!=LEO_TOUCH_QUEUE_CAPACITY || !IOSharedDataQueue::initWithCapacity(size))return false;
  /* The base class stores its kernel Mach message in the writable appendix.
   * Keep the real message private; the mapped appendix retains its native
   * layout/version, but cannot supply a kernel port or message length. */
  notifyMsg=&privateNotification;setNotificationPort(MACH_PORT_NULL);
  return true;
 }
 virtual void free(void) {
  if(dataQueue){
   /* The consumer can change queueSize even while the mapping is closing. */
   IOFreeAligned(dataQueue,round_page(LEO_TOUCH_QUEUE_CAPACITY+
    DATA_QUEUE_MEMORY_HEADER_SIZE+DATA_QUEUE_MEMORY_APPENDIX_SIZE));
   dataQueue=0;
  }
  notifyMsg=0;IOSharedDataQueue::free();
 }
 UInt32 readerHead(void) const {return dataQueue?dataQueue->head:0;}
 UInt32 writerTail(void) const {return producerTail;}
 virtual Boolean enqueue(void *data,UInt32 size) {
  return dataQueue && leo_touch_queue_enqueue(&dataQueue->head,&dataQueue->tail,
   (uint8_t *)dataQueue->queue,&producerTail,data,size,queueBarrier,queueNotify,this);
 }
 /* Only while the exclusive consumer is opening/closing under service lock. */
 void discardAll(void) {
  producerTail=0;
  if(dataQueue){dataQueue->queueSize=LEO_TOUCH_QUEUE_CAPACITY;
   dataQueue->head=dataQueue->tail=0;OSMemoryBarrier();}
 }
};
class IOS7LeoHIDTouchClient;
/* Matching class name is the original userspace IOServiceMatching contract. */
class IOHIDEventService : public IOService {
 OSDeclareDefaultStructors(IOHIDEventService)
 friend class IOS6LeoAccelService; /* borrows the touch bus lock (IOS6LeoAccel.h) */
 IOMemoryDescriptor *device[LEO_TOUCH_REGIONS],*queueMemory;
 IOMemoryMap *mapping[LEO_TOUCH_REGIONS];
 volatile uint8_t *registers[LEO_TOUCH_REGIONS];
 IOLock *lock;
 IOWorkLoop *loop;
 IOTimerEventSource *timer;
 IOS7LeoHIDQueue *queue;
 IOS7LeoHIDTouchClient *consumer;
 LeoTouchState state;
 LeoHIDPacket pendingPacket,lastPacket;
 bool opened,pending,previousDown,lastValid,buttons,buttonLastValid;
 LeoButtonsState buttonState;LeoButtonFIFO buttonFIFO;LeoButtonPacket buttonLast;uint64_t buttonSampleAbsolute;
 void pollButtons(void);
 static int micropWrite(void *,uint32_t,const uint8_t *,uint32_t);
 unsigned packetLogs,eventLogs,queueErrors,transferLogs,readerProgress,readerLogs,observedHead,buttonPolls;
 unsigned initValid,published,clientPID,mapCalls,notificationCalls,enqueued,downEvents,moveEvents,upEvents,queueFailures;
 int initResult;unsigned auxCalls,auxTarget;int auxResult;
 static uint32_t readRegister(void *,uint32_t,uint32_t);
 static void writeRegister(void *,uint32_t,uint32_t,uint32_t);
 static uint64_t nowNanoseconds(void *);
 static int delayMicroseconds(void *,uint32_t);
 static int gpioMapped(void *);
 static int recoverBus(void *);
 static int recoveryMux(void *,uint32_t,uint32_t,uint32_t,uint32_t);
 static void tick(OSObject *,IOTimerEventSource *);
 void poll(void);
 bool publishProperties(void);
 void commitPacket(void);
 void closeReader(void);
 void publishSnapshot(void);
public:
 virtual bool init(OSDictionary *dictionary=0);
 virtual bool start(IOService *provider);
 virtual void free(void);
 virtual IOReturn newUserClient(task_t,void *,UInt32,OSDictionary *,IOUserClient **);
 bool claim(IOS7LeoHIDTouchClient *);
 void unclaim(IOS7LeoHIDTouchClient *);
 IOReturn method(uint32_t,IOExternalMethodArguments *);
 IOReturn setPort(IOS7LeoHIDTouchClient *,mach_port_t,UInt32);
 IOReturn mapQueue(UInt32,IOOptionBits *,IOMemoryDescriptor **);
 void notePublished(void);
 int setHardwareBacklight(uint32_t);
 int setHardwareLed(unsigned);
 int readHardwareGauge(uint8_t *,uint8_t *);
};
class IOS7LeoHIDTouchClient : public IOUserClient {
 OSDeclareDefaultStructors(IOS7LeoHIDTouchClient)
 IOHIDEventService *service;
 mach_port_t notification;
 IOLock *clientLock;
public:
 virtual bool initWithTask(task_t,void *,UInt32,OSDictionary *);
 virtual bool start(IOService *);
 virtual void free(void);
 virtual IOReturn clientClose(void);
 virtual IOService *getService(void);
 /* Both original ABI slots exist in this XNU. MIG dispatch uses the64-bit slot. */
 virtual IOReturn registerNotificationPort(mach_port_t,UInt32,io_user_reference_t);
 virtual IOReturn registerNotificationPort(mach_port_t,UInt32,UInt32);
 virtual IOReturn clientMemoryForType(UInt32,IOOptionBits *,IOMemoryDescriptor **);
 virtual IOReturn externalMethod(uint32_t,IOExternalMethodArguments *,
  IOExternalMethodDispatch *,OSObject *,void *);
};
OSDefineMetaClassAndStructors(IOS7LeoHIDQueue,IOSharedDataQueue)
OSDefineMetaClassAndStructors(IOHIDEventService,IOService)
OSDefineMetaClassAndStructors(IOS7LeoHIDTouchClient,IOUserClient)

/* Boot-published built-in touch owns the only serialized I2C bus. Retained
 * once for the boot lifetime. GPIO Power routes through the backlight
 * controller after dropping its GPIO lock; only this owner accesses I2C. */
static IOHIDEventService *leoAuxBusOwner;
static volatile uint32_t leoLastPhysicalButtonUsage,leoPowerQueueDown,leoPowerQueueUp;
extern "C" void ios6leo_button_power_counts(uint32_t *p){if(p){p[0]=leoPowerQueueDown;p[1]=leoPowerQueueUp;}}
extern "C" uint32_t ios6leo_last_button_usage(void){return leoLastPhysicalButtonUsage;}
int IOHIDEventService::micropWrite(void *cookie,uint32_t cmd,const uint8_t *data,uint32_t n)
{IOHIDEventService *s=(IOHIDEventService *)cookie;leo_touch_inc(&s->auxCalls);s->auxTarget=0x66;
 s->auxResult=leo_touch_aux_write(&s->state,0x66,cmd,data,n);return s->auxResult;}
int IOHIDEventService::setHardwareBacklight(uint32_t level)
{
 if(buttons || level>1024U)return LEO_TOUCH_ARGUMENT;
 IOLockLock(lock);int r=leo_microp_set_backlight(level,micropWrite,this);publishSnapshot();IOLockUnlock(lock);return r;
}
int IOHIDEventService::readHardwareGauge(uint8_t *status,uint8_t *raw)
{
 if(buttons || !status || !raw)return LEO_TOUCH_ARGUMENT;
 uint8_t sbyte=0,bytes[10];IOLockLock(lock);
 leo_touch_inc(&auxCalls);auxTarget=0x26;
 int r=leo_touch_aux_read(&state,0x26,1,&sbyte,1);
 if(r==LEO_TOUCH_OK){leo_touch_inc(&auxCalls);r=leo_touch_aux_read(&state,0x26,8,bytes,10);}
 auxResult=r;publishSnapshot();
 if(r==LEO_TOUCH_OK){*status=sbyte;memcpy(raw,bytes,10);}
 IOLockUnlock(lock);return r;
}
int IOHIDEventService::setHardwareLed(unsigned mode)
{
 if(buttons)return LEO_TOUCH_ARGUMENT;
 IOLockLock(lock);int r=leo_touch_led_write(&state,mode);IOLockUnlock(lock);return r;
}
extern "C" int ios6leo_hardware_led(unsigned mode)
{return leoAuxBusOwner?leoAuxBusOwner->setHardwareLed(mode):LEO_TOUCH_NOT_READY;}
/* Key presses and touches since the boot (IOS6LeoAlerts.cpp). */
static volatile unsigned leoInputCount;
extern "C" unsigned ios6leo_input_count(void){return leoInputCount;}
extern "C" int ios6leo_hardware_backlight(uint32_t level)
{return leoAuxBusOwner?leoAuxBusOwner->setHardwareBacklight(level):LEO_TOUCH_NOT_READY;}
extern "C" int ios6leo_hardware_gauge(uint8_t *status,uint8_t *raw)
{return leoAuxBusOwner?leoAuxBusOwner->readHardwareGauge(status,raw):LEO_TOUCH_NOT_READY;}
bool IOHIDEventService::init(OSDictionary *dictionary)
{
 if(!IOService::init(dictionary))return false;
 buttons=dictionary && dictionary->getObject("LeoButtons")==kOSBooleanTrue;
 buttonLastValid=false;bzero(&buttonState,sizeof(buttonState));bzero(&buttonFIFO,sizeof(buttonFIFO));bzero(&buttonLast,sizeof(buttonLast));
 bzero(device,sizeof(device));bzero(mapping,sizeof(mapping));bzero(registers,sizeof(registers));
 queueMemory=0;lock=0;loop=0;timer=0;queue=0;consumer=0;
 bzero(&state,sizeof(state));bzero(&pendingPacket,sizeof(pendingPacket));bzero(&lastPacket,sizeof(lastPacket));
 opened=pending=previousDown=lastValid=false;
 buttonLastValid=false;bzero(&buttonFIFO,sizeof(buttonFIFO));
 packetLogs=eventLogs=queueErrors=transferLogs=readerProgress=readerLogs=observedHead=0;
 initValid=published=clientPID=mapCalls=notificationCalls=enqueued=downEvents=moveEvents=upEvents=queueFailures=0;
 initResult=LEO_TOUCH_NOT_READY;auxCalls=auxTarget=0;auxResult=LEO_TOUCH_NOT_READY;buttonPolls=0;buttonSampleAbsolute=0;
 return true;
}
void IOHIDEventService::publishSnapshot(void)
{
 if(buttons)return;
 if(!OSCompareAndSwap(0,1,&leo_touch_observer_guard)){leo_touch_observer_lost();return;}
 LeoTouchObservation v={};v.version=IOS7_LEO_TOUCH_OBSERVATION_VERSION;v.known=1;
 v.init_valid=initValid;v.init_ready=state.ready;v.init_result=initResult;
 v.init_stage=state.stage;v.id_word=state.id_word;v.published=published;
 v.client_pid=clientPID;v.opened=opened;v.map_calls=mapCalls;v.notification_calls=notificationCalls;
 v.real_reports=state.packets;v.enqueued=enqueued;v.down_events=downEvents;v.move_events=moveEvents;v.up_events=upEvents;
 v.queue_failures=queueFailures;v.reader_progress=readerProgress;
 v.reader_head=queue?queue->readerHead():0;v.writer_tail=queue?queue->writerTail():0;v.pending=pending;
 v.last_sequence=state.sequence;v.last_x=state.last_x;v.last_y=state.last_y;v.last_down=(state.last_contacts!=0);
 v.transport_errors=state.errors;v.transport_result=state.last_result;
 v.transport_diagnostic=state.last_diagnostic;v.transport_status=state.last_status;
 v.aux_calls=auxCalls;v.aux_target=auxTarget;v.aux_result=auxResult;
 v.polls=state.polls;v.skips=state.not_ready_skips;v.reads=state.reads;v.irq_high=state.irq_high;
 v.irq_reads=state.irq_reads;v.fallback_reads=state.fallback_reads;v.timeouts=state.timeouts;v.recoveries=state.recoveries;
 leo_touch_observer_state=v;
 OSMemoryBarrier();leo_touch_observer_guard=0;
}
void IOHIDEventService::notePublished(void)
{
 IOLockLock(lock);published=1;publishSnapshot();IOLockUnlock(lock);
}
uint32_t IOHIDEventService::readRegister(void *cookie,uint32_t region,uint32_t offset)
{
 IOHIDEventService *s=(IOHIDEventService *)cookie;
 if(!s || region>=LEO_TOUCH_REGIONS || offset>=4096 || (offset&3U) || !s->registers[region])return UINT32_MAX;
 __asm__ volatile("dsb sy" ::: "memory");
 uint32_t value=*(volatile uint32_t *)(s->registers[region]+offset);
 __asm__ volatile("dsb sy" ::: "memory");return value;
}
void IOHIDEventService::writeRegister(void *cookie,uint32_t region,uint32_t offset,uint32_t value)
{
 IOHIDEventService *s=(IOHIDEventService *)cookie;
 if(!s || region>=LEO_TOUCH_REGIONS || offset>=4096 || (offset&3U) || !s->registers[region])return;
 *(volatile uint32_t *)(s->registers[region]+offset)=value;
 __asm__ volatile("dsb sy" ::: "memory");
}
uint64_t IOHIDEventService::nowNanoseconds(void *)
{
 uint64_t now=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&now);return now;
}
int IOHIDEventService::delayMicroseconds(void *,uint32_t microseconds)
{
 if(microseconds>1000U)IOSleep(microseconds/1000U+(microseconds%1000U!=0));
 else IODelay(microseconds);
 return 1;
}
int IOHIDEventService::recoveryMux(void *,uint32_t pin,uint32_t function,uint32_t output,uint32_t drive)
{
 if((pin!=95U&&pin!=96U)||!((function==0U&&output==1U&&drive==0U)||(function==1U&&output==0U&&drive==3U)))return LEO_TOUCH_ARGUMENT;
 uint32_t config=(pin<<4)|function|(output<<14)|(drive<<17),unused=0,status=UINT32_MAX;
 return ios6leo_proc_comm(37U,&config,&unused,&status);
}
int IOHIDEventService::recoverBus(void *cookie)
{
 const LeoTouchBusClearIO io={cookie,readRegister,writeRegister,delayMicroseconds,recoveryMux};
 int result=leo_touch_bus_clear(&io);
 static unsigned notes;if(notes<8U){++notes;IOLog("IOS6LEO I2C GPIO95/96 bus-clear result=%d actual-idle-only\n",result);}
 return result;
}
int IOHIDEventService::gpioMapped(void *cookie)
{
 IOHIDEventService *s=(IOHIDEventService *)cookie;
 return s && s->registers[LEO_TOUCH_GPIO1] && s->registers[LEO_TOUCH_GPIO2];
}
bool IOHIDEventService::publishProperties(void)
{
 setName(buttons?"IOS6LeoPhysicalButtons":"IOS7LeoType2ATouch");setProperty("HIDServiceSupport",true);
 setProperty("IOS7LabBackend",buttons?"HTC Leo GPIO physical Consumer buttons":"HTC Leo physical Type2A I2C native HID queue");
 setProperty("PrimaryUsagePage",buttons?12:13,32);setProperty("PrimaryUsage",buttons?1:4,32);
 setProperty("Built-In",true);setProperty("DisplayIntegrated",!buttons);
 setProperty("Transport",buttons?"GPIO":"I2C");setProperty("Product",buttons?"HTC Leo physical buttons":"HTC Leo Type2A touch");
 setProperty("Manufacturer","HD2 legacy lab");setProperty("VendorID",(unsigned long long)0,32);
 setProperty("ProductID",buttons?2:1,32);setProperty("ReportInterval",20000,32);setProperty("QueueSize",4096,32);
 OSArray *pairs=OSArray::withCapacity(buttons?5:1);if(!pairs)return false;
 static const unsigned usages[5]={1,0x40,0x30,0xe9,0xea};
 for(unsigned i=0;i<(buttons?5U:1U);i++){
  OSDictionary *pair=OSDictionary::withCapacity(2);
  OSNumber *page=OSNumber::withNumber(buttons?12:13,32),*usage=OSNumber::withNumber(buttons?usages[i]:4,32);
  if(!pair||!page||!usage){if(pair)pair->release();if(page)page->release();if(usage)usage->release();pairs->release();return false;}
  pair->setObject("DeviceUsagePage",page);pair->setObject("DeviceUsage",usage);
  bool added=pairs->setObject(pair);page->release();usage->release();pair->release();
  if(!added){pairs->release();return false;}
 }
 setProperty("DeviceUsagePairs",pairs);pairs->release();
 OSDictionary *plugins=OSDictionary::withCapacity(4);
 OSString *path=OSString::withCString("IOHIDFamily.kext/PlugIns/IOHIDLib.plugin");
 if(!plugins || !path){if(plugins)plugins->release();if(path)path->release();return false;}
 plugins->setObject("7DDEECA8-A7B4-11DA-8A0E-0014519758EF",path);
 plugins->setObject("FA12FA38-6F1A-11D4-BA0C-0005028F18D5",path);
 plugins->setObject("0516B563-B15B-11DA-96EB-0014519758EF",path);
 plugins->setObject("40A57A4E-26A0-11D8-9295-000A958A2C78",path);
 setProperty("IOCFPlugInTypes",plugins);path->release();plugins->release();return true;
}
bool IOHIDEventService::start(IOService *provider)
{
 if(!IOService::start(provider))return false;
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
 if(!lock || !queue || !queue->initWithCapacity(4096))return false;
 queueMemory=queue->getMemoryDescriptor();if(!queueMemory)return false;
 static const uint32_t physical[LEO_TOUCH_REGIONS]={0xa9900000U,0xa8600000U,0xa9000000U,0xa9100000U};
 for(unsigned n=0;n<LEO_TOUCH_REGIONS;n++){
  device[n]=IOMemoryDescriptor::withPhysicalAddress(physical[n],4096,kIODirectionInOut);
  mapping[n]=device[n]?device[n]->map(kIOMapInhibitCache):0;
  if(!mapping[n] || !mapping[n]->getAddress()){
   IOLog("IOS7LEO TOUCH mapping-failed region=%u; no service published\n",n);return false;
  }
  registers[n]=(volatile uint8_t *)mapping[n]->getAddress();
 }
 if(buttons){
  LeoButtonsIO io={this,readRegister,writeRegister,delayMicroseconds,gpioMapped};
  leo_boot_keys_busy=1;OSMemoryBarrier();int leoButtonsUp=leo_buttons_init(&buttonState,&io);OSMemoryBarrier();leo_boot_keys_busy=0;
 if(!leoButtonsUp){IOLog("IOS6LEO BUTTONS GPIO init failed; no service published\n");return false;}
 }else{
  LeoTouchIO io={this,readRegister,writeRegister,nowNanoseconds,delayMicroseconds,4096,recoverBus};
  int result=leo_touch_transport_init(&state,&io);
  initValid=1;initResult=result;publishSnapshot();
  IOLog("IOS7LEO TOUCH init result=%d stage=%u id=%08x diagnostic=%08x status=%08x actual-controller-only\n",
   result,state.stage,state.id_word,state.last_diagnostic,state.last_status);
  if(result!=LEO_TOUCH_OK || !state.ready)return false;
 }
 loop=IOWorkLoop::workLoop();timer=IOTimerEventSource::timerEventSource(this,tick);
 if(!loop || !timer || loop->addEventSource(timer)!=kIOReturnSuccess)return false;
 if(!publishProperties())return false;
 if(timer->setTimeoutMS(20)!=kIOReturnSuccess)return false;
 if(buttons)IOLog("IOS6LEO BUTTONS ready ConsumerControl12/1 Home64 Power48 Volume233,234 native56B queue4096 GPIO94+matrix; no UI proof yet\n");
 else IOLog("IOS7LEO TOUCH service-ready usage13/4 physical480x800 native224B queue4096; not-gesture-proof\n");
 return true;
}
void IOHIDEventService::free(void)
{
 if(timer)timer->cancelTimeout();if(loop && timer)loop->removeEventSource(timer);
 if(timer)timer->release();if(loop)loop->release();
 if(queueMemory)queueMemory->release();if(queue)queue->release();
 for(unsigned n=0;n<LEO_TOUCH_REGIONS;n++){
  if(mapping[n])mapping[n]->release();if(device[n])device[n]->release();
 }
 if(lock)IOLockFree(lock);IOService::free();
}
void IOHIDEventService::tick(OSObject *owner,IOTimerEventSource *source)
{
 IOHIDEventService *service=OSDynamicCast(IOHIDEventService,owner);
 if(service && service->buttons){service->poll();service=0;}
 IOReturn result=kIOReturnSuccess;bool armed=false;
 if(service){
  if(leoTouchFast<0){int fast=0;(void)PE_parse_boot_argn("leo_touch_fast",&fast,sizeof(fast));leoTouchFast=fast?1:0;}
  if(leoTouchFast && !service->previousDown && !service->pending && ios6leo_display_is_dark()){
   /* screen off: nobody can use a touch, leave the bus and the processor alone */
   leoTouchFastDeadline=0;(void)source->setTimeoutMS(60);return;
  }
  uint64_t begin=mach_absolute_time();
  service->poll();
  uint64_t now=mach_absolute_time(),ns=0;
  (absolutetime_to_nanoseconds)(now-begin,&ns);
  uint32_t us=ns>=16777215000ULL?0xffffffU:(uint32_t)((uint32_t)ns/1000U);
  bool down=service->previousDown;
  leoTouchStats[0]=service->state.polls;leoTouchStats[1]=service->state.reads;leoTouchStats[2]=service->state.packets;
  leoTouchStats[3]=service->downEvents;leoTouchStats[4]=service->moveEvents;leoTouchStats[5]=service->upEvents;
  uint32_t longest=leoTouchStats[7]&0xffffffU;if(us>longest)longest=us;
  leoTouchStats[7]=longest|(leoTouchFast?1U<<24:0U)|(down?1U<<25:0U)|((leoTouchTap.saved>63U?63U:leoTouchTap.saved)<<26);
  if(leoTouchFast && down){
   uint64_t interval=0;(nanoseconds_to_absolutetime)(10000000ULL,&interval);
   /* UIKit takes no speed from two points 8 ms or less apart (_centroidMovedTo:atTime:
    * compares with 0.008), so stay safely above that. */
   uint64_t least=0;(nanoseconds_to_absolutetime)(9000000ULL,&least);
   uint64_t next=leoTouchFastDeadline+interval;
   /* Keep the cadence unless it was lost (first fast tick, or a late one). */
   if(!leoTouchFastDeadline || next<now+least || next>now+interval)next=now+interval;
   leoTouchFastDeadline=next;
   AbsoluteTime when;bcopy(&next,&when,sizeof(when));
   result=source->wakeAtTime(when);armed=true;++leoTouchStats[6];
  }else leoTouchFastDeadline=0;
 }
 if(!armed)result=source->setTimeoutMS(20);
 static unsigned logs;if(result!=kIOReturnSuccess && logs<1U){++logs;IOLog("IOS7LEO TOUCH rearm-error=%x; no further polling claimed\n",result);}
}
void IOHIDEventService::commitPacket(void)
{
 bool down=(pendingPacket.finger.options&0x20000U)!=0;
 if(down&&!previousDown)++leoInputCount;
 leo_touch_inc(&enqueued);if(down)leo_touch_inc(previousDown?&moveEvents:&downEvents);else leo_touch_inc(&upEvents);
 if(eventLogs<32U){
  ++eventLogs;
  IOLog("IOS7LEO TOUCH enqueued seq=%u kind=%s x=%u y=%u down=%u timestamp=%llu; queue-enqueue-not-UI-consumption\n",
   state.sequence,down?(previousDown?"move":"down"):"up",(unsigned)state.last_x,(unsigned)state.last_y,
   (unsigned)down,(unsigned long long)pendingPacket.header.timeStamp);
 }
 previousDown=down;lastPacket=pendingPacket;lastValid=true;pending=false;
 publishSnapshot();
}
/* The green call key works as the iPhone's ringer switch: each press flips the
 * level. It starts at ring after a boot. leo_green_mute=0 turns the key off. */
static uint32_t leoRingerOn=1;
/* The back key is not a HID event (iOS 6 drops that usage). The library inside
 * the active app (back-key/src/leoback.c) hears it as an interest message.
 * leo_back_key is read in bsd/kern/kern_exec.c; off means no message either. */
extern "C" int leo_back_key;
#define LEO_BACK_MESSAGE iokit_vendor_specific_msg(0x1eb)
void IOHIDEventService::pollButtons(void)
{
 /* Bounded pending off retry; never under the GPIO/HID queue lock. */
 ios6leo_physical_power_tick();
 uint32_t powerEdge=0;uint64_t powerTime=0;
 IOLockLock(lock);
 UInt32 head=queue->readerHead();if(head!=observedHead){observedHead=head;if(readerLogs<16U){++readerLogs;IOLog("IOS6LEO BUTTONS reader head=%u tail=%u\n",head,queue->writerTail());}}
 ++buttonPolls;if(__builtin_expect(leo_trace!=0,0) && buttonPolls%500U==0 && buttonPolls<=30000U)IOLog("IOS6LEO BUTTONS sample polls=%u raw=%x stable=%x open=%u fifo=%u ready=%u now=%llu last=%llu power=%x\n",buttonPolls,buttonState.rawMatrix,buttonState.stable,(unsigned)opened,buttonFIFO.count,buttonState.ready,nowNanoseconds(this),buttonState.lastSample,readRegister(this,2,0x858));
 /* Drain captured transitions in order; never coalesce keyboard down/up. */
 LeoButtonPacket packet;
 if(opened)while(leo_button_peek(&buttonFIFO,&packet)){
  if(!queue->enqueue(&packet,sizeof(packet)))break;
  buttonLast=packet;buttonLastValid=true;leoLastPhysicalButtonUsage=packet.usage;if(packet.usage==0x30U){if(packet.down)++leoPowerQueueDown;else ++leoPowerQueueUp;}leo_button_pop(&buttonFIFO);
  if(eventLogs<64U){++eventLogs;IOLog("IOS6LEO BUTTONS delivered page=%u usage=%x down=%u time=%llu sender=%llu\n",
   (unsigned)packet.page,(unsigned)packet.usage,(unsigned)packet.down,packet.timeStamp,packet.sender);}
 }
 /* Worst case five changes in one scan; saturated FIFO retains every entry. */
 if(buttonFIFO.count>27U){IOLockUnlock(lock);return;}
 uint32_t mask=buttonState.stable,oldPower=mask&2U,oldGreen=mask&32U,oldBack=mask&64U,oldKeys=mask;bool backPressed=false;
 uint64_t sampledNs=nowNanoseconds(this);
 ios6leo_boot_logo_tick();
 leo_boot_keys_busy=1;OSMemoryBarrier();
 int leoPolled=leo_buttons_poll(&buttonState,sampledNs,&mask);
 OSMemoryBarrier();leo_boot_keys_busy=0;
 if(leoPolled){
  if(mask&~oldKeys)++leoInputCount;
  if(opened && ((mask&2U)!=oldPower)){powerEdge=(mask&2U)?1U:2U;powerTime=sampledNs;}
  buttonSampleAbsolute=mach_absolute_time();
  backPressed=(mask&64U) && !oldBack && leo_back_key==1;
  if(opened)(void)leo_button_capture(&buttonFIFO,mask&15U,buttonSampleAbsolute,getRegistryEntryID());
  if(opened && (mask&32U) && !oldGreen){
   static int greenMute=-1;
   if(greenMute<0){int v=1;(void)PE_parse_boot_argn("leo_green_mute",&v,sizeof(v));greenMute=v?1:0;}
   if(greenMute && leo_button_ringer(&buttonFIFO,leoRingerOn^1U,buttonSampleAbsolute,getRegistryEntryID()))leoRingerOn^=1U;
  }
  if(packetLogs<8U){++packetLogs;IOLog("IOS6LEO BUTTONS GPIO raw=%x stable=%x open=%u private-pending=%u\n",buttonState.rawMatrix,mask,(unsigned)opened,buttonFIFO.count);}
 }else if(transferLogs<4U){++transferLogs;IOLog("IOS6LEO BUTTONS invalid/ambiguous sample; state retained errors=%u\n",buttonState.errors);}
 IOLockUnlock(lock);
 if(powerEdge)ios6leo_physical_power_key(powerEdge==1U,powerTime);
 if(backPressed)messageClients(LEO_BACK_MESSAGE,0,0);
}
void IOHIDEventService::poll(void)
{
 if(buttons){pollButtons();return;}
 IOLockLock(lock);
 UInt32 head=queue->readerHead();
 if(head!=observedHead){
  leo_touch_inc(&readerProgress);
  if(readerLogs<8U){++readerLogs;IOLog("IOS7LEO TOUCH reader-head head=%u tail=%u; queue-progress-only\n",head,queue->writerTail());}
  observedHead=head;
  publishSnapshot();
 }
 if(pending && opened){
#if LEO_TOUCH_DELIVER
  if(!queue->enqueue(&pendingPacket,sizeof(pendingPacket))){leo_touch_inc(&queueFailures);publishSnapshot();IOLockUnlock(lock);return;}
#endif
  commitPacket();
 }
 LeoTouchReport report;int result=leo_touch_transport_poll(&state,&report);
 if(result<0){
  publishSnapshot();
  if(transferLogs<4U){++transferLogs;IOLog("IOS7LEO TOUCH poll-error=%d stage=%u status=%08x diagnostic=%08x; no-synthetic-up\n",result,state.stage,state.last_status,state.last_diagnostic);}
  IOLockUnlock(lock);return;
 }
 if(result==0){if(!(state.polls&31U))publishSnapshot();IOLockUnlock(lock);return;}
 publishSnapshot();
 if(packetLogs<32U){
  ++packetLogs;IOLog("IOS7LEO TOUCH real-report seq=%u x=%u y=%u down=%u contacts=%u raw=%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
   report.sequence,(unsigned)report.x,(unsigned)report.y,(unsigned)report.down,(unsigned)report.contacts,
   report.raw[0],report.raw[1],report.raw[2],report.raw[3],report.raw[4],report.raw[5],report.raw[6],report.raw[7],report.raw[8]);
 }
 if(!opened){previousDown=false;IOLockUnlock(lock);return;}
 if(!report.down && !previousDown){IOLockUnlock(lock);return;}
 static int tapLimit=-1;
 if(tapLimit<0){uint32_t v=0;(void)PE_parse_boot_argn("leo_touch_tap",&v,sizeof(v));tapLimit=(int)leo_tap_limit(v);}
 if(tapLimit)leo_tap_filter(&leoTouchTap,(uint32_t)tapLimit,report.down,previousDown?1U:0U,nowNanoseconds(this),&report.x,&report.y);
 if(leoTouchFast>0){
  /* The controller repeats a point while a finger leaves. Two repeated points make
   * the speed 0 and a swipe stops dead, so a repeat counts only when the finger
   * really rests (80 ms). */
  static uint32_t lastX,lastY;static uint64_t lastTime;
  uint64_t at=mach_absolute_time(),age=0;(absolutetime_to_nanoseconds)(at-lastTime,&age);
  if(report.down && previousDown && report.x==lastX && report.y==lastY && age<80000000ULL){IOLockUnlock(lock);return;}
  lastX=report.x;lastY=report.y;lastTime=at;
 }
 if(!leo_touch_make_hid_packet(report.x,report.y,report.down,previousDown,
  mach_absolute_time(),getRegistryEntryID(),&pendingPacket)){IOLockUnlock(lock);return;}
#if LEO_TOUCH_DELIVER
 if(!queue->enqueue(&pendingPacket,sizeof(pendingPacket))){
  pending=true;
  leo_touch_inc(&queueFailures);publishSnapshot();
  if(queueErrors<4U){++queueErrors;IOLog("IOS7LEO TOUCH queue-full-or-invalid; retained pending actual contact, no new hardware read\n");}
 }else commitPacket();
#else
 commitPacket(); /* LEO_TOUCH_DELIVER=0: log the touch; do not deliver to the window server */
#endif
 IOLockUnlock(lock);
}
void IOHIDEventService::closeReader(void)
{
 opened=pending=previousDown=lastValid=false;
 buttonLastValid=false;bzero(&buttonFIFO,sizeof(buttonFIFO));
 queue->discardAll();observedHead=0;
 publishSnapshot();
}
bool IOHIDEventService::claim(IOS7LeoHIDTouchClient *client)
{
 IOLockLock(lock);bool accepted=client && !consumer;if(accepted){consumer=client;clientPID=(unsigned)proc_selfpid();publishSnapshot();}IOLockUnlock(lock);return accepted;
}
void IOHIDEventService::unclaim(IOS7LeoHIDTouchClient *client)
{
 IOLockLock(lock);if(consumer==client){closeReader();consumer=0;clientPID=0;queue->setNotificationPort(MACH_PORT_NULL);publishSnapshot();}IOLockUnlock(lock);
}
IOReturn IOHIDEventService::setPort(IOS7LeoHIDTouchClient *client,mach_port_t port,UInt32 type)
{
 if(type)return kIOReturnUnsupported;
 IOLockLock(lock);
 if(consumer!=client){IOLockUnlock(lock);return kIOReturnNotAttached;}
 queue->setNotificationPort(port);leo_touch_inc(&notificationCalls);publishSnapshot();IOLockUnlock(lock);
 static unsigned logs;if(logs<8U){++logs;IOLog("IOS7LEO TOUCH notification-port type0 registered; not-event-delivery-proof\n");}
 return kIOReturnSuccess;
}
IOReturn IOHIDEventService::mapQueue(UInt32 type,IOOptionBits *options,IOMemoryDescriptor **memory)
{
 if(type || !options || !memory || !queueMemory)return kIOReturnBadArgument;
 queueMemory->retain();*options=0;*memory=queueMemory;
 IOLockLock(lock);leo_touch_inc(&mapCalls);publishSnapshot();IOLockUnlock(lock);
 static unsigned logs;if(logs<8U){++logs;IOLog("IOS7LEO TOUCH queue-map type0 bytes=%lu\n",(unsigned long)queueMemory->getLength());}
 return kIOReturnSuccess;
}
IOReturn IOHIDEventService::method(uint32_t selector,IOExternalMethodArguments *args)
{
 if(!args || args->structureInputDescriptor || args->structureOutputDescriptor)return kIOReturnBadArgument;
 static unsigned logs;if(logs<16U){++logs;IOLog("IOS7LEO HID buttons=%u method=%u sin=%u stin=%u sout=%u stout=%u\n",(unsigned)buttons,selector,args->scalarInputCount,args->structureInputSize,args->scalarOutputCount,args->structureOutputSize);}
 if((selector==0 || selector==1) && args->scalarInputCount==1 && args->scalarInput &&
  !args->structureInputSize && !args->scalarOutputCount && !args->structureOutputSize){
  if(args->scalarInput[0])return kIOReturnUnsupported;
  IOLockLock(lock);
  if(selector==0){if(!opened){closeReader();opened=true;}}
  else closeReader();
  publishSnapshot();
  IOLockUnlock(lock);
  static unsigned openLogs;if(openLogs<8U){++openLogs;IOLog("IOS7LEO TOUCH reader-%s selector=%u\n",selector==0?"open":"close",selector);}
  return kIOReturnSuccess;
 }
 if(buttons && selector==2){
  if(args->scalarInputCount!=2 || !args->scalarInput || args->scalarInput[0]!=3 || args->scalarInput[1] ||
    args->scalarOutputCount || !args->structureOutput || args->structureOutputSize<sizeof(buttonLast))return kIOReturnUnsupported;
  uint32_t queryUsage=0;
  if(args->structureInputSize && !leo_button_filter_usage(args->structureInput,args->structureInputSize,&queryUsage))return kIOReturnUnsupported;
  IOLockLock(lock);bool available=buttonLastValid;LeoButtonPacket reply=buttonLast;
  if(queryUsage){
   uint32_t bit=queryUsage==0x40U?1U:queryUsage==0x30U?2U:queryUsage==0xe9U?4U:8U;
   uint32_t level=queryUsage==LEO_RINGER_USAGE?leoRingerOn:(buttonState.stable&bit)?1U:0U;
   available=buttonState.ready && buttonSampleAbsolute && leo_button_packet(queryUsage,level,
     buttonSampleAbsolute,getRegistryEntryID(),&reply);
   static unsigned queryLogs;if(queryLogs<8U){++queryLogs;IOLog("IOS6LEO BUTTONS copyEvent real-state usage=%x down=%u available=%u\n",queryUsage,reply.down,(unsigned)available);}
  }
  if(available){memcpy(args->structureOutput,&reply,sizeof(reply));args->structureOutputSize=sizeof(reply);}
  IOLockUnlock(lock);return available?kIOReturnSuccess:kIOReturnNotFound;
 }
 if(selector==2 && args->scalarInputCount==2 && args->scalarInput && !args->structureInputSize &&
  !args->scalarOutputCount && args->structureOutput && args->structureOutputSize>=sizeof(lastPacket)){
  if(buttons || args->scalarInput[0]!=11 || args->scalarInput[1])return kIOReturnUnsupported;
  IOLockLock(lock);bool available=lastValid;
  if(available){memcpy(args->structureOutput,&lastPacket,sizeof(lastPacket));args->structureOutputSize=sizeof(lastPacket);}
  IOLockUnlock(lock);return available?kIOReturnSuccess:kIOReturnNotFound;
 }
 return kIOReturnUnsupported;
}
bool IOS7LeoHIDTouchClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 service=0;notification=MACH_PORT_NULL;clientLock=IOLockAlloc();
 return clientLock && IOUserClient::initWithTask(task,security,type,properties);
}
bool IOS7LeoHIDTouchClient::start(IOService *provider)
{
 if(!IOUserClient::start(provider))return false;
 IOHIDEventService *candidate=OSDynamicCast(IOHIDEventService,provider);
 if(!candidate)return false;
 IOLockLock(clientLock);bool accepted=candidate->claim(this);
 if(accepted)service=candidate;IOLockUnlock(clientLock);return accepted;
}
IOReturn IOS7LeoHIDTouchClient::clientClose(void)
{
 IOLockLock(clientLock);
 if(service){service->unclaim(this);service=0;}
 if(notification){releaseNotificationPort(notification);notification=MACH_PORT_NULL;}
 IOLockUnlock(clientLock);
 terminate();return kIOReturnSuccess;
}
void IOS7LeoHIDTouchClient::free(void)
{
 if(clientLock){
  IOLockLock(clientLock);if(service){service->unclaim(this);service=0;}
  if(notification){releaseNotificationPort(notification);notification=MACH_PORT_NULL;}
  IOLockUnlock(clientLock);IOLockFree(clientLock);clientLock=0;
 }
 IOUserClient::free();
}
IOService *IOS7LeoHIDTouchClient::getService(void)
{
 IOLockLock(clientLock);IOService *result=service;IOLockUnlock(clientLock);return result;
}
IOReturn IOS7LeoHIDTouchClient::registerNotificationPort(mach_port_t port,UInt32 type,io_user_reference_t)
{
 IOLockLock(clientLock);
 if(!service){IOLockUnlock(clientLock);return kIOReturnNotAttached;}
 IOReturn result=service->setPort(this,port,type);
 if(result==kIOReturnSuccess){if(notification)releaseNotificationPort(notification);notification=port;}
 IOLockUnlock(clientLock);
 return result;
}
IOReturn IOS7LeoHIDTouchClient::registerNotificationPort(mach_port_t port,UInt32 type,UInt32 refCon)
{
 return registerNotificationPort(port,type,(io_user_reference_t)refCon);
}
IOReturn IOS7LeoHIDTouchClient::clientMemoryForType(UInt32 type,IOOptionBits *options,IOMemoryDescriptor **memory)
{
 IOLockLock(clientLock);IOReturn result=service?service->mapQueue(type,options,memory):kIOReturnNotAttached;IOLockUnlock(clientLock);return result;
}
IOReturn IOS7LeoHIDTouchClient::externalMethod(uint32_t selector,IOExternalMethodArguments *args,
 IOExternalMethodDispatch *,OSObject *,void *)
{
 IOLockLock(clientLock);IOReturn result=service?service->method(selector,args):kIOReturnNotAttached;IOLockUnlock(clientLock);return result;
}
IOReturn IOHIDEventService::newUserClient(task_t task,void *security,UInt32 type,
 OSDictionary *properties,IOUserClient **handler)
{
 static unsigned logs;if(logs<8U){++logs;IOLog("IOS7LEO TOUCH client type=%u pid=%d\n",type,proc_selfpid());}
 if(type || !handler)return kIOReturnBadArgument;*handler=0;
 IOS7LeoHIDTouchClient *client=new IOS7LeoHIDTouchClient;if(!client)return kIOReturnNoMemory;
 if(!client->initWithTask(task,security,type,properties)){client->release();return kIOReturnNoMemory;}
 if(!client->attach(this)){client->release();return kIOReturnError;}
 if(!client->start(this)){client->detach(this);client->release();return kIOReturnExclusiveAccess;}
 *handler=client;return kIOReturnSuccess;
}
#include "IOS6LeoAccel.h"
void ios7leo_register_hid_touch(IOService *platform)
{
 for(unsigned mode=0;mode<2;mode++){
  OSDictionary *props=0;if(mode){props=OSDictionary::withCapacity(1);if(!props)continue;props->setObject("LeoButtons",kOSBooleanTrue);}
  IOHIDEventService *service=new IOHIDEventService;if(!service){if(props)props->release();continue;}
  bool initialized=service->init(props);if(props)props->release();
  bool attached=initialized && service->attach(platform);
  if(attached && service->start(platform)){
   service->registerService();if(!mode && !leoAuxBusOwner){service->retain();leoAuxBusOwner=service;OSMemoryBarrier();}service->notePublished();IOLog("IOS6LEO HID published %s service\n",mode?"physical GPIO buttons":"actual Type2A touch");
  }else if(attached)service->detach(platform);
  service->release();
 }
 ios6leo_register_accel(platform); /* Only with leo_accel=1. */
}

#endif
