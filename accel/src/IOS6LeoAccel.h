#ifndef IOS6_LEO_ACCEL_H
#define IOS6_LEO_ACCEL_H
/* HTC Leo BMA150 accelerometer behind the microP, published as the stock
 * iOS 6 motion HID service (usage 0xFF00/3, event type 13).
 * Included once, by IOS7LeoHIDTouch.cpp only: the touch service owns the I2C
 * bus and this class borrows that lock for one short transaction at a time.
 *
 * Boot-args:
 *  leo_accel=1  publish the service (default 0: nothing here runs unless the
 *               debug monitor is told `accel read`)
 *  leo_gmap=NNN axis map for iOS x,y,z: 1,2,3 = raw X,Y,Z and 4,5,6 = -X,-Y,-Z.
 *               Default 456: the HD2 Android stack (akmd layouts[3] + sensors
 *               HAL signs) makes Android x,y,z = raw X,Y,Z, and iOS reports
 *               the opposite sign.
 *  leo_gfake=N  test only, replaces the measured vector (the bus traffic stays
 *               real): 1 portrait, 2 upside down, 3 landscape left,
 *               4 landscape right, 5 face up, 6 face down, 7 = 1,3,2,4 in
 *               turn, 10 s each.
 *
 * Debug monitor: `accel read` samples 5 times a second for 30 s, `accel` prints
 * the last x/y/z. Without leo_accel=1 that uses an instance iOS never sees.
 *
 * Rules: samples only while a client asked for a ReportInterval > 0, the
 * reader is open and the panel is lit (or `accel read` runs and the panel is lit); one bus transaction per timer tick, no
 * sleeping; nothing while a finger is down or within 150 ms of its release;
 * no retry inside a tick; back-off on errors, permanent stop after repeated
 * ones or as soon as a transfer of ours leaves the bus unusable. */

extern "C" int ios6leo_display_is_dark(void);
/* Read by sysctl hw.model (kern_mib.c); set only once the service is up. */
extern "C" volatile int ios6leo_accel_published;
volatile int ios6leo_accel_published=0;

/* Stock ___IOHIDEventCreateAxisEvent layout: 16-byte queue header + 44-byte
 * body, x/y/z as 16.16 fixed point g at body +32/+36/+40. */
struct LeoAccelPacket {
 uint64_t timeStamp;uint32_t headerOptions,eventCount;
 uint32_t size,type,reserved0,reserved1,options;
 uint8_t depth,reserved[3];uint64_t sender;
 int32_t x,y,z;
} __attribute__((packed,aligned(4)));
typedef char LeoAccelPacket60[sizeof(LeoAccelPacket)==60?1:-1];
typedef char LeoAccelX48[__builtin_offsetof(LeoAccelPacket,x)==48?1:-1];

enum {LEO_ACCEL_SPI,LEO_ACCEL_SELECT,LEO_ACCEL_FETCH,LEO_ACCEL_STORE,LEO_ACCEL_REQUEST,LEO_ACCEL_AXIS};
struct LeoAccelOp {uint8_t kind,arg,keep,set,afterMs;};
enum {LEO_ACCEL_SETTLE_MS=2};
/* HTC drivers/misc/bma150_spi.c order (microp_new_cmd=0 on this board):
 * SPI vote on, 10 ms, CTRL 0x0A to normal mode, 0x14 to 2 g / 25 Hz with the
 * reserved bits kept, 0x15 shadow_dis. 0x0A bits 1..6 are one-shot commands
 * (soft reset, self test, EEPROM unlock) that read 0: never write them back. */
static const LeoAccelOp leoAccelWake[]={
 {LEO_ACCEL_SPI,1,0,0,10},
 {LEO_ACCEL_SELECT,0x0a,0,0,LEO_ACCEL_SETTLE_MS},{LEO_ACCEL_FETCH,0x0a,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_STORE,0x0a,0x80,0x00,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_SELECT,0x14,0,0,LEO_ACCEL_SETTLE_MS},{LEO_ACCEL_FETCH,0x14,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_STORE,0x14,0xe0,0x00,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_SELECT,0x15,0,0,LEO_ACCEL_SETTLE_MS},{LEO_ACCEL_FETCH,0x15,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_STORE,0x15,0xff,0x08,50}
};
static const LeoAccelOp leoAccelSample[]={
 {LEO_ACCEL_REQUEST,1,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_AXIS,0,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_AXIS,1,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_AXIS,2,0,0,LEO_ACCEL_SETTLE_MS}
};
static const LeoAccelOp leoAccelSleep[]={
 {LEO_ACCEL_SELECT,0x0a,0,0,LEO_ACCEL_SETTLE_MS},{LEO_ACCEL_FETCH,0x0a,0,0,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_STORE,0x0a,0x80,0x01,LEO_ACCEL_SETTLE_MS},
 {LEO_ACCEL_SPI,0,0,0,LEO_ACCEL_SETTLE_MS}
};
#define LEO_ACCEL_COUNT(a) ((unsigned)(sizeof(a)/sizeof((a)[0])))
#define LEO_ACCEL_MIN_US 33334U    /* never faster than 30 Hz */
#define LEO_ACCEL_MAX_US 1000000U
#define LEO_ACCEL_MS 1000000ULL    /* in ns */
#define LEO_ACCEL_CONSECUTIVE 8U
#define LEO_ACCEL_SCORE 32U
#define LEO_ACCEL_PROBE_US 200000U /* `accel read` */
#define LEO_ACCEL_PROBE_MS 30000ULL

/* 10-bit left-justified big-endian sample, 256 counts per g. */
static int32_t leo_accel_decode(const uint8_t *b)
{
 int32_t v=(int32_t)(((uint32_t)b[0]<<2)|((uint32_t)b[1]>>6));
 return (v&0x200)?v-0x400:v;
}
/* 0 unless three digits 1..6 use each raw axis exactly once. */
static int leo_accel_parse_map(uint32_t value,uint8_t out[3])
{
 uint8_t d[3];unsigned used=0;
 if(value>666U)return 0;
 d[0]=(uint8_t)(value/100U);d[1]=(uint8_t)((value/10U)%10U);d[2]=(uint8_t)(value%10U);
 for(unsigned i=0;i<3;i++){if(d[i]<1U||d[i]>6U)return 0;used|=1U<<((d[i]-1U)%3U);}
 if(used!=7U)return 0;
 for(unsigned i=0;i<3;i++)out[i]=d[i];
 return 1;
}
static void leo_accel_map(const uint8_t map[3],const int32_t raw[3],int32_t out[3])
{for(unsigned i=0;i<3;i++){int32_t v=raw[(map[i]-1U)%3U];out[i]=map[i]>3U?-v:v;}}
/* iOS frame: gravity is -1 g on the axis that points up. */
static void leo_accel_fake(uint32_t which,int32_t out[3])
{
 static const int16_t pose[6][3]={{0,-256,0},{0,256,0},{-256,0,0},{256,0,0},{0,0,-256},{0,0,256}};
 if(which<1U||which>6U)return;
 for(unsigned i=0;i<3;i++)out[i]=pose[which-1U][i];
}

class IOS6LeoAccelService : public IOHIDEventService {
 OSDeclareDefaultStructors(IOS6LeoAccelService)
 const LeoAccelOp *program;unsigned programCount,programCounter;
 uint32_t intervalUS;
 bool awake,halted;
 uint8_t axisMap[3],fetched;uint32_t fake;
 int32_t raw[3];
 uint64_t programStart,sampleDue,quietUntil,notBefore,fakeStart;
 unsigned seenReleases,consecutive,score,good,empties;
 unsigned samples,drops,poseLogs,errorLogs,busyLogs,lastPose,busyRun,errors;
 uint64_t probeUntil,sampledAt;int32_t shown[3];
 static void accelTick(OSObject *,IOTimerEventSource *);
 bool publishAccelProperties(void);
 void begin(const LeoAccelOp *,unsigned,uint64_t);
 int transact(const LeoAccelOp *,bool *usable);
 uint32_t fail(int,const LeoAccelOp *,bool,uint64_t);
 uint32_t step(uint64_t);
 void deliver(void);
 void run(IOTimerEventSource *);
 uint32_t period(uint64_t now){return now<probeUntil&&(!intervalUS||!opened||intervalUS>LEO_ACCEL_PROBE_US)?LEO_ACCEL_PROBE_US:opened?intervalUS:0;}
public:
 void command(bool read,char *out,unsigned cap);
 virtual bool init(OSDictionary *dictionary=0);
 virtual bool start(IOService *provider);
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoAccelService,IOHIDEventService)

bool IOS6LeoAccelService::init(OSDictionary *dictionary)
{
 if(!IOHIDEventService::init(dictionary))return false;
 /* Same meaning as in the base class: "not the touch panel". Keeps the shared
  * reader code away from the touch snapshot and the touch copyEvent path. */
 buttons=true;
 program=0;programCount=programCounter=0;intervalUS=0;awake=halted=false;
 fetched=0;fake=0;axisMap[0]=4;axisMap[1]=5;axisMap[2]=6;bzero(raw,sizeof(raw));
 programStart=sampleDue=quietUntil=notBefore=fakeStart=0;
 seenReleases=consecutive=score=good=empties=0;
 samples=drops=poseLogs=errorLogs=busyLogs=lastPose=busyRun=errors=0;
 probeUntil=sampledAt=0;bzero(shown,sizeof(shown));
 return true;
}
bool IOS6LeoAccelService::publishAccelProperties(void)
{
 setName("IOS6LeoAccelerometer");setProperty("HIDServiceSupport",true);
 setProperty("IOS7LabBackend","HTC Leo BMA150 through microP I2C");
 setProperty("PrimaryUsagePage",0xff00,32);setProperty("PrimaryUsage",3,32);
 setProperty("Built-In",true);setProperty("Transport","I2C");
 setProperty("Product","HTC Leo BMA150 accelerometer");setProperty("Manufacturer","HD2 legacy lab");
 setProperty("VendorID",(unsigned long long)0,32);setProperty("ProductID",3,32);
 setProperty("ReportInterval",(unsigned long long)0,32);setProperty("QueueSize",4096,32);
 OSArray *pairs=OSArray::withCapacity(1);OSDictionary *pair=OSDictionary::withCapacity(2);
 OSNumber *page=OSNumber::withNumber(0xff00ULL,32),*usage=OSNumber::withNumber(3ULL,32);
 bool ok=pairs&&pair&&page&&usage;
 if(ok){
  pair->setObject("DeviceUsagePage",page);pair->setObject("DeviceUsage",usage);
  ok=pairs->setObject(pair);if(ok)setProperty("DeviceUsagePairs",pairs);
 }
 if(usage)usage->release();if(page)page->release();if(pair)pair->release();if(pairs)pairs->release();
 if(!ok)return false;
 OSDictionary *plugins=OSDictionary::withCapacity(4);
 OSString *path=OSString::withCString("IOHIDFamily.kext/PlugIns/IOHIDLib.plugin");
 ok=plugins&&path;
 if(ok){
  plugins->setObject("7DDEECA8-A7B4-11DA-8A0E-0014519758EF",path);
  plugins->setObject("FA12FA38-6F1A-11D4-BA0C-0005028F18D5",path);
  plugins->setObject("0516B563-B15B-11DA-96EB-0014519758EF",path);
  plugins->setObject("40A57A4E-26A0-11D8-9295-000A958A2C78",path);
  setProperty("IOCFPlugInTypes",plugins);
 }
 if(path)path->release();if(plugins)plugins->release();
 return ok;
}
/* No mappings and no hardware access here: the chip stays untouched until a
 * client really asks for samples. */
bool IOS6LeoAccelService::start(IOService *provider)
{
 if(!leoAuxBusOwner || !IOService::start(provider))return false;
 uint32_t value=0;
 if(PE_parse_boot_argn("leo_gmap",&value,sizeof(value)) && !leo_accel_parse_map(value,axisMap))
  IOLog("IOS6LEO ACCEL leo_gmap=%u is not a valid map; default kept\n",(unsigned)value);
 value=0;
 if(PE_parse_boot_argn("leo_gfake",&value,sizeof(value)) && value<=7U)fake=value;
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
 if(!lock || !queue || !queue->initWithCapacity(4096))return false;
 queueMemory=queue->getMemoryDescriptor();if(!queueMemory)return false;
 loop=IOWorkLoop::workLoop();timer=IOTimerEventSource::timerEventSource(this,accelTick);
 if(!loop || !timer || loop->addEventSource(timer)!=kIOReturnSuccess)return false;
 return publishAccelProperties();
}
/* IOHIDEventServiceClass::setProperty -> IORegistryEntrySetCFProperty. The HID
 * system writes the smallest interval any client wants, 0 when none is left. */
IOReturn IOS6LeoAccelService::setProperties(OSObject *properties)
{
 OSDictionary *dictionary=OSDynamicCast(OSDictionary,properties);
 OSNumber *number=dictionary?OSDynamicCast(OSNumber,dictionary->getObject("ReportInterval")):0;
 if(!number)return kIOReturnUnsupported;
 uint32_t us=number->unsigned32BitValue();
 if(us&0x80000000U)us=0;
 if(us && us<LEO_ACCEL_MIN_US)us=LEO_ACCEL_MIN_US;
 if(us>LEO_ACCEL_MAX_US)us=LEO_ACCEL_MAX_US;
 IOLockLock(lock);
 bool changed=intervalUS!=us;intervalUS=us;
 /* Armed under the same lock the tick uses for its own re-arm decision. */
 if(changed && !halted)(void)timer->setTimeoutMS(LEO_ACCEL_SETTLE_MS);
 IOLockUnlock(lock);
 setProperty("ReportInterval",us,32);
 static unsigned logs;
 if(changed && logs<16U){++logs;IOLog("IOS6LEO ACCEL ReportInterval=%u us\n",(unsigned)us);}
 return kIOReturnSuccess;
}
void IOS6LeoAccelService::begin(const LeoAccelOp *ops,unsigned count,uint64_t now)
{program=ops;programCount=count;programCounter=0;programStart=now;}
/* Exactly one microP transaction under the touch lock. Lock order: this
 * service, then touch; the touch service never takes ours. */
int IOS6LeoAccelService::transact(const LeoAccelOp *op,bool *usable)
{
 IOHIDEventService *touch=leoAuxBusOwner;uint8_t b[2]={0,0};int r=LEO_TOUCH_ARGUMENT;
 IOLockLock(touch->lock);
 if(touch->previousDown)r=LEO_TOUCH_NOT_READY;
 else switch(op->kind){
  case LEO_ACCEL_SPI:b[0]=op->arg;r=leo_touch_gsensor_write(&touch->state,0x21,b,1);break;
  case LEO_ACCEL_SELECT:b[0]=op->arg;r=leo_touch_gsensor_write(&touch->state,0x74,b,1);break;
  case LEO_ACCEL_FETCH:r=leo_touch_gsensor_read(&touch->state,0x75,b,2);if(r==LEO_TOUCH_OK)fetched=b[1];break;
  case LEO_ACCEL_STORE:b[0]=op->arg;b[1]=(uint8_t)((fetched&op->keep)|op->set);
   r=leo_touch_gsensor_write(&touch->state,0x73,b,2);break;
  case LEO_ACCEL_REQUEST:b[0]=1;r=leo_touch_gsensor_write(&touch->state,0x76,b,1);break;
  case LEO_ACCEL_AXIS:r=leo_touch_gsensor_read(&touch->state,0x77U+op->arg,b,2);
   if(r==LEO_TOUCH_OK)raw[op->arg]=leo_accel_decode(b);break;
 }
 *usable=touch->state.ready!=0;
 IOLockUnlock(touch->lock);
 /* A floating bus must not be written back into a control register. */
 if(r==LEO_TOUCH_OK && op->kind==LEO_ACCEL_FETCH && fetched==0xffU)r=LEO_TOUCH_PROTOCOL;
 return r;
}
uint32_t IOS6LeoAccelService::fail(int result,const LeoAccelOp *op,bool usable,uint64_t now)
{
 ++errors;
 if(consecutive<LEO_ACCEL_CONSECUTIVE)++consecutive;
 if(score<LEO_ACCEL_SCORE)++score;
 good=0;
 if(errorLogs<16U){++errorLogs;IOLog("IOS6LEO ACCEL transfer error=%d op=%u arg=%x consecutive=%u score=%u\n",
  result,(unsigned)op->kind,(unsigned)op->arg,consecutive,score);}
 /* A half-finished wake or sleep is simply done again from the start; after
  * three failed samples in a row the chip gets a new wake sequence too. */
 if(program!=leoAccelSample || consecutive>=3U)awake=false;
 program=0;
 if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  halted=true;
  IOLog("IOS6LEO ACCEL stopped for this boot (%s); touch keeps the bus\n",usable?"repeated errors":"bus not usable");
  return 0;
 }
 uint32_t ms=250U<<(consecutive>5U?4U:consecutive-1U);
 notBefore=now+(uint64_t)ms*LEO_ACCEL_MS;
 return ms;
}
void IOS6LeoAccelService::deliver(void)
{
 int32_t v[3]={0,0,0};
 if(!raw[0] && !raw[1] && !raw[2]){
  /* Never physical at rest: the chip is asleep or lost its setup. */
  if(++empties>=10U){empties=0;awake=false;}
  return;
 }
 empties=0;
 leo_accel_map(axisMap,raw,v);
 if(fake){
  uint32_t which=fake;
  if(which==7U){
   static const uint8_t order[4]={1,3,2,4};
   uint64_t now=nowNanoseconds(0);
   if(!fakeStart)fakeStart=now;
   while(now-fakeStart>=40000ULL*LEO_ACCEL_MS)fakeStart+=40000ULL*LEO_ACCEL_MS;
   uint32_t quarter=0;uint64_t rest=now-fakeStart;
   while(quarter<3U && rest>=10000ULL*LEO_ACCEL_MS){rest-=10000ULL*LEO_ACCEL_MS;++quarter;}
   which=order[quarter];
  }
  leo_accel_fake(which,v);
 }
 for(unsigned i=0;i<3;i++)shown[i]=v[i];
 sampledAt=nowNanoseconds(0);
 LeoAccelPacket packet;bzero(&packet,sizeof(packet));
 packet.timeStamp=mach_absolute_time();packet.eventCount=1;
 packet.size=44;packet.type=13;packet.sender=getRegistryEntryID();
 packet.x=v[0]*256;packet.y=v[1]*256;packet.z=v[2]*256; /* 256 counts/g to 16.16 */
 ++samples;
 if(opened && !queue->enqueue(&packet,sizeof(packet)))++drops;
 unsigned pose=0;
 for(unsigned i=0;i<3;i++){if(v[i]>180)pose=i*2U+1U;else if(v[i]<-180)pose=i*2U+2U;}
 if(samples<=4U || (pose && pose!=lastPose && poseLogs<40U)){
  if(samples>4U)++poseLogs;
  static const char *const names[7]={"none","+x landscape-right","-x landscape-left","+y upside-down","-y portrait","+z face-down","-z face-up"};
  IOLog("IOS6LEO ACCEL raw=%d,%d,%d ios=%d,%d,%d (256=1g) %s samples=%u drops=%u fake=%u\n",
   (int)raw[0],(int)raw[1],(int)raw[2],(int)v[0],(int)v[1],(int)v[2],names[pose],samples,drops,(unsigned)fake);
 }
 if(pose)lastPose=pose;
}
/* One op of the running program; returns the delay to the next tick in ms. */
uint32_t IOS6LeoAccelService::step(uint64_t now)
{
 IOHIDEventService *touch=leoAuxBusOwner;const LeoAccelOp *op=&program[programCounter];
 /* Lock-free look first, so a moving finger never even meets our lock. */
 bool down=touch->previousDown || touch->state.last_contacts;
 unsigned releases=touch->state.releases;
 if(down || releases!=seenReleases){seenReleases=releases;quietUntil=now+150ULL*LEO_ACCEL_MS;}
 if(now<quietUntil){if(program==leoAccelSample)program=0;return 40;}
 if(!touch->state.ready){ /* someone else's bus fault: wait, no traffic */
  program=0;awake=false;return 1000;
 }
 bool usable=true;int r=transact(op,&usable);
 if(r==LEO_TOUCH_NOT_READY && usable){
  /* Touch has data pending, or the microP was used less than 1.5 ms ago. */
  if(++busyRun==250U && busyLogs<4U){++busyLogs;IOLog("IOS6LEO ACCEL waiting: touch line busy\n");}
  if(program==leoAccelSample && now-programStart>60ULL*LEO_ACCEL_MS)program=0;
  return busyRun>50U?40:4;
 }
 busyRun=0;
 if(r==LEO_TOUCH_NOT_READY){program=0;awake=false;return 1000;}
 if(r!=LEO_TOUCH_OK)return fail(r,op,usable,now);
 if(++programCounter<programCount)return op->afterMs;
 const LeoAccelOp *finished=program;program=0;consecutive=0;
 if(finished==leoAccelWake){awake=true;sampleDue=0;}
 else if(finished==leoAccelSleep)awake=false;
 else{
  if(++good>=100U){good=0;if(score)--score;}
  sampleDue=programStart+(uint64_t)period(now)*1000ULL;
  deliver();
 }
 return op->afterMs;
}
void IOS6LeoAccelService::run(IOTimerEventSource *source)
{
 uint32_t next=0;
 IOLockLock(lock);
 if(!halted){
  uint64_t now=nowNanoseconds(0);
  bool want=period(now) && !ios6leo_display_is_dark();
  if(now<notBefore){
   uint64_t left=notBefore-now;
   next=left>1000ULL*LEO_ACCEL_MS?1000U:(uint32_t)left/1000000U+1U;
  }else{
   if(!program){
    if(want && !awake)begin(leoAccelWake,LEO_ACCEL_COUNT(leoAccelWake),now);
    else if(want && now>=sampleDue)begin(leoAccelSample,LEO_ACCEL_COUNT(leoAccelSample),now);
    else if(want){
     uint64_t left=sampleDue-now;
     next=left>1000ULL*LEO_ACCEL_MS?1000U:(uint32_t)left/1000000U+1U;
    }else if(awake)begin(leoAccelSleep,LEO_ACCEL_COUNT(leoAccelSleep),now);
    else if(intervalUS || now<probeUntil)next=500; /* panel dark or reader closed: look again */
   }
   if(program)next=step(now);
  }
  if(next && !halted && source->setTimeoutMS(next)!=kIOReturnSuccess){
   halted=true;IOLog("IOS6LEO ACCEL re-arm failed; stopped\n");
  }
 }
 IOLockUnlock(lock);
}
void IOS6LeoAccelService::accelTick(OSObject *owner,IOTimerEventSource *source)
{
 IOS6LeoAccelService *service=OSDynamicCast(IOS6LeoAccelService,owner);
 if(service)service->run(source);
}
static IOS6LeoAccelService *accelService;static IOService *accelPlatform;
void IOS6LeoAccelService::command(bool read,char *out,unsigned cap)
{
 static const char *const names[7]={"moving or tilted","+x: landscape, right edge up","-x: landscape, left edge up","+y: upside down","-y: upright","+z: face down","-z: face up"};
 IOLockLock(lock);
 uint64_t now=nowNanoseconds(0);
 if(read && !halted){probeUntil=now+LEO_ACCEL_PROBE_MS*LEO_ACCEL_MS;sampleDue=0;(void)timer->setTimeoutMS(LEO_ACCEL_SETTLE_MS);}
 unsigned pose=0;
 for(unsigned i=0;i<3;i++){if(shown[i]>180)pose=i*2U+1U;else if(shown[i]<-180)pose=i*2U+2U;}
 if(sampledAt)snprintf(out,cap,"accel raw x=%d y=%d z=%d  ios x=%d y=%d z=%d (256 = 1 g) %s, %u ms ago\n",
  (int)raw[0],(int)raw[1],(int)raw[2],(int)shown[0],(int)shown[1],(int)shown[2],fake?"TEST VALUES":names[pose],
  (unsigned)((now-sampledAt)/LEO_ACCEL_MS));
 else snprintf(out,cap,"accel: no sample yet\n");
 unsigned used=(unsigned)strlen(out);
 snprintf(out+used,cap-used," published=%u interval=%uus reader=%u reading=%us awake=%u stopped=%u samples=%u drops=%u errors=%u map=%u%u%u\n",
  ios6leo_accel_published?1U:0U,(unsigned)intervalUS,opened?1U:0U,now<probeUntil?(unsigned)((probeUntil-now)/(1000ULL*LEO_ACCEL_MS))+1U:0U,
  awake?1U:0U,halted?1U:0U,samples,drops,errors,axisMap[0],axisMap[1],axisMap[2]);
 IOLockUnlock(lock);
}
extern "C" void ios6leo_accel_command(bool read,char *out,unsigned cap)
{
 if(!accelService && read && accelPlatform && leoAuxBusOwner){  /* not registered: iOS does not find it */
  IOS6LeoAccelService *service=new IOS6LeoAccelService;
  bool attached=service && service->init() && service->attach(accelPlatform);
  if(attached && service->start(accelPlatform))accelService=service;
  else{if(attached)service->detach(accelPlatform);if(service)service->release();}
 }
 if(accelService)accelService->command(read,out,cap);
 else snprintf(out,cap,read?"accel: could not start\n":"accel: not running; accel read = sample for 30 s\n");
}
/* leo_accel absent or 0: one boot-arg lookup and nothing else. */
static void ios6leo_register_accel(IOService *platform)
{
 accelPlatform=platform;
 int enabled=0;
 if(!PE_parse_boot_argn("leo_accel",&enabled,sizeof(enabled)) || enabled<=0)return;
 if(!leoAuxBusOwner){IOLog("IOS6LEO ACCEL no touch bus owner; not published\n");return;}
 IOS6LeoAccelService *service=new IOS6LeoAccelService;if(!service)return;
 bool attached=service->init() && service->attach(platform);
 if(attached && service->start(platform)){
  accelService=service;service->retain();
  service->registerService();ios6leo_accel_published=1;OSMemoryBarrier();
  IOLog("IOS6LEO ACCEL published usage ff00/3 event13; bus idle until a client asks\n");
 }else if(attached)service->detach(platform);
 service->release();
}
#endif
