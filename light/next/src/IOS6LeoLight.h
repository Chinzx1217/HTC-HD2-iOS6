#ifndef IOS6_LEO_LIGHT_H
#define IOS6_LEO_LIGHT_H
/* Capella CM3602 light and proximity sensor behind the microP, as the two stock
 * iOS 6 HID services: light = usage 0xFF00/4, event 12; proximity = 0xFF00/8,
 * event 14, Placement 1. Included once, by IOS7LeoHIDTouch.cpp.
 *
 *  leo_als=1   the light sensor is read; iOS gets no values, so the brightness stays
 *  leo_als=2   iOS gets them too (`light on` does the same until the next boot)
 *  leo_prox=1  publish the proximity sensor
 * Without them nothing runs, except for 30 s after `light read` / `prox read`.
 *
 * Commands from HTC Leo Linux (board-htcleo-ls.c, -proximity.c, -microp.c):
 *  0x90 / 0x91 {0, mask}  sensor supply on / off: 1 proximity, 2 light part, which
 *                         the proximity needs too
 *  0x33 -> 2 bytes        light, big endian, 0..1023, first asked 1 s after the supply
 *  0x83 -> 3 bytes        byte 1 bit 0: 1 = far, 0 = near
 * Linux reads with a repeated START between command and reply, and asks up to 10
 * times more, 5 ms apart. So does this. One transfer per timer tick.
 * No microP interrupt is used. A value that is not there is "no value", never a guess. */
#include "leo_light_look.h"

struct LeoLightPacket { /* 16-byte queue header + 56-byte body */
 uint64_t timeStamp;uint32_t headerOptions,eventCount;
 uint32_t size,type,reserved0,reserved1,options;uint8_t depth,reserved[3];uint64_t sender;
 uint32_t level,channel[4],changed; /* changed: always 0 here */
} __attribute__((packed,aligned(4)));
struct LeoProxPacket { /* 16-byte queue header + 40-byte body */
 uint64_t timeStamp;uint32_t headerOptions,eventCount;
 uint32_t size,type,reserved0,reserved1,options;uint8_t depth,reserved[3];uint64_t sender;
 uint32_t mask,level;
} __attribute__((packed,aligned(4)));
typedef char LeoLightPacket72[sizeof(LeoLightPacket)==72&&__builtin_offsetof(LeoLightPacket,level)==48?1:-1];
typedef char LeoProxPacket56[sizeof(LeoProxPacket)==56&&__builtin_offsetof(LeoProxPacket,mask)==48?1:-1];

enum {LEO_PROX_NEAR=0x40,LEO_LIGHT_MS=1000,LEO_PROX_MS=100,LEO_LIGHT_RETRIES=10,LEO_LIGHT_RETRY_MS=5,
 LEO_LIGHT_LOST=3,          /* failed readings in a row: the old value counts no more */
 LEO_LIGHT_ALIVE=5,         /* iOS hears nothing before the sensor once gave this much */
 LEO_LIGHT_TEST_TRIES=5,LEO_LIGHT_TEST_ROWS=7};
/* Sensor value to lux. The left column is HTC's level table for this phone, the
 * right one the usual lux of those levels; not calibrated against a lux meter. */
static uint32_t leo_light_lux(uint32_t adc)
{
 static const uint16_t at[10]={0,5,20,70,150,240,330,425,515,590},lux[10]={1,100,225,320,640,1280,2600,5800,8000,10240};
 if(adc>=at[9])return lux[9];
 unsigned i=0;while(adc>=at[i+1U])++i;
 return lux[i]+(uint32_t)(lux[i+1U]-lux[i])*(adc-at[i])/(uint32_t)(at[i+1U]-at[i]);
}
/* Where a transfer failed, from the phase in the bus driver's diagnostic word. */
static const char *leo_light_place(int result,uint32_t diagnostic)
{
 if(result==LEO_TOUCH_OK)return "nowhere";
 if(result==LEO_TOUCH_PROTOCOL)return "value out of range";
 switch(diagnostic>>24){case 1:return "bus busy";case 2:return "command";case 3:case 4:return "reply";}
 return "other";
}

/* What the two services want and what the chip has; only under the touch lock. */
static uint8_t leoCmWanted,leoCmOn;
static volatile uint32_t leoLightToIos; /* leo_als=2 or `light on` */
/* 0 as Linux, 1 STOP after the command (up to B11), 2 STOP and 5 ms. `light way N`. */
static volatile uint32_t leoLightWay;
struct LeoLightRow {uint8_t command,bytes,way;};
static const LeoLightRow leoLightRows[LEO_LIGHT_TEST_ROWS]={{0x30,2,0},{0x30,2,1},{0x83,3,0},{0x83,3,1},{0x33,2,0},{0x33,2,1},{0x33,2,2}};

class IOS6LeoLightService : public IOHIDEventService {
 OSDeclareDefaultStructors(IOS6LeoLightService)
 bool prox,powered,sent,trusted;
 volatile bool haveValue,wantNow;
 uint32_t intervalUS,mode,reported,pendingChange,firstSamples,shownRaw;int pendingSide;
 volatile uint32_t raw,sampledMS,samples,errors;volatile int lastResult;
 unsigned consecutive,tries,retried,events,drops;
 int badResult;uint32_t badBus;uint8_t badCommand;uint64_t badAt;
 uint64_t probeUntil,readyAt,notBefore,shownAt;
 unsigned testStep,testBad;uint32_t testBus;int testResult;uint8_t testBytes[3];
 static void lightTick(OSObject *,IOTimerEventSource *);
 bool publishLightProperties(void);
 bool wanted(uint64_t now);
 int transfer(bool want,bool *read,bool *usable);
 void deliver(uint64_t now);
 void sendProximity(uint32_t near);
 uint32_t failed(int result,bool want,uint64_t now);
 uint32_t testTick(void);
 void run(IOTimerEventSource *);
public:
 void begin(unsigned seconds,bool test);
 void describe(char *out,unsigned cap);
 void look(struct leo_check_sensor *out);
 bool prepare(bool proximity){prox=proximity;return true;}
 virtual bool init(OSDictionary *dictionary=0);
 virtual bool start(IOService *provider);
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoLightService,IOHIDEventService)

bool IOS6LeoLightService::init(OSDictionary *dictionary)
{
 if(!IOHIDEventService::init(dictionary))return false;
 buttons=true; /* as in IOS6LeoAccel.h: "not the touch panel" */
 prox=powered=sent=trusted=false;haveValue=wantNow=false;
 intervalUS=mode=reported=pendingChange=firstSamples=shownRaw=0;pendingSide=0;
 raw=sampledMS=samples=errors=0;lastResult=0;consecutive=tries=retried=events=drops=0;
 badResult=0;badBus=0;badCommand=0;badAt=0;
 probeUntil=readyAt=notBefore=shownAt=0;
 testStep=LEO_LIGHT_TEST_ROWS*LEO_LIGHT_TEST_TRIES;testBad=0;testBus=0;testResult=0;testBytes[0]=testBytes[1]=testBytes[2]=0;
 return true;
}
bool IOS6LeoLightService::publishLightProperties(void)
{
 uint32_t usageValue=prox?8U:4U;
 setName(prox?"IOS6LeoProximity":"IOS6LeoLightSensor");setProperty("HIDServiceSupport",true);
 setProperty("PrimaryUsagePage",0xff00,32);setProperty("PrimaryUsage",usageValue,32);
 setProperty("Built-In",true);setProperty("Transport","I2C");
 setProperty("Product",prox?"HTC Leo proximity sensor":"HTC Leo light sensor");setProperty("Manufacturer","HD2 legacy lab");
 setProperty("VendorID",(unsigned long long)0,32);setProperty("ProductID",usageValue,32);
 setProperty("ReportInterval",(unsigned long long)0,32);setProperty("QueueSize",4096,32);
 if(prox)setProperty("Placement",1,32); /* backboardd takes the one with Placement 1 */
 OSArray *pairs=OSArray::withCapacity(1);OSDictionary *pair=OSDictionary::withCapacity(2);
 OSNumber *page=OSNumber::withNumber(0xff00ULL,32),*usage=OSNumber::withNumber((unsigned long long)usageValue,32);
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
bool IOS6LeoLightService::start(IOService *provider)
{
 if(!leoAuxBusOwner||!IOService::start(provider))return false;
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
 if(!lock||!queue||!queue->initWithCapacity(4096))return false;
 queueMemory=queue->getMemoryDescriptor();if(!queueMemory)return false;
 loop=IOWorkLoop::workLoop();timer=IOTimerEventSource::timerEventSource(this,lightTick);
 if(!loop||!timer||loop->addEventSource(timer)!=kIOReturnSuccess)return false;
 return publishLightProperties();
}
/* Light: Backlight.plugin writes ReportInterval (5.5 s) while the switch in
 * Settings is on, 0 otherwise. Proximity: backboardd writes InputDetectionMode,
 * not 0 while an app or a call wants it. */
IOReturn IOS6LeoLightService::setProperties(OSObject *properties)
{
 OSDictionary *dictionary=OSDynamicCast(OSDictionary,properties);if(!dictionary)return kIOReturnUnsupported;
 OSNumber *every=OSDynamicCast(OSNumber,dictionary->getObject("ReportInterval"));
 OSNumber *detect=OSDynamicCast(OSNumber,dictionary->getObject("InputDetectionMode"));
 bool other=dictionary->getObject("ReportMode")||dictionary->getObject("Reset")||dictionary->getObject("ReceiverProximityReset");
 if(!every&&!detect)return other?kIOReturnSuccess:kIOReturnUnsupported;
 IOLockLock(lock);
 uint32_t oldInterval=intervalUS,oldMode=mode;
 if(every){intervalUS=every->unsigned32BitValue();if(intervalUS&0x80000000U)intervalUS=0;}
 if(detect)mode=detect->unsigned32BitValue();
 bool changed=oldInterval!=intervalUS||oldMode!=mode;
 if(changed){sent=false;firstSamples=0;(void)timer->setTimeoutMS(2);}
 IOLockUnlock(lock);
 if(every)setProperty("ReportInterval",intervalUS,32);
 static unsigned logs;
 if(changed&&logs<24U){++logs;IOLog("IOS6LEO %s interval=%u us mode=%u\n",prox?"PROX":"LIGHT",(unsigned)intervalUS,(unsigned)mode);}
 return kIOReturnSuccess;
}
/* In a call the screen is off because of this sensor, so proximity goes on then. */
bool IOS6LeoLightService::wanted(uint64_t now)
{
 if(now<probeUntil)return true;
 return prox?(opened&&mode!=0):(opened&&intervalUS!=0&&!ios6leo_display_is_dark());
}
/* One transfer: first the supply, then a reading. *read = raw is new. */
int IOS6LeoLightService::transfer(bool want,bool *read,bool *usable)
{
 IOHIDEventService *touch=leoAuxBusOwner;uint8_t b[3]={0,0,0};int r=LEO_TOUCH_OK;const uint8_t mine=prox?2U:1U;
 uint8_t command=0;uint32_t bus=0,value=0;
 *read=false;
 IOLockLock(touch->lock);
 leoCmWanted=(uint8_t)(want?leoCmWanted|mine:leoCmWanted&~mine);
 uint8_t target=(uint8_t)((leoCmWanted?2U:0U)|(leoCmWanted&2U?1U:0U)),change=(uint8_t)(target^leoCmOn);
 if(change){
  uint8_t bit=change&1U?1U:2U;
  if(target==3U&&(change&2U))bit=2U; /* common part first */
  command=(target&bit)?0x90U:0x91U;
  r=leo_touch_sensor_power(&touch->state,bit,(target&bit)?1U:0U);
  if(r==LEO_TOUCH_OK)leoCmOn^=bit;
 }else if(want&&powered){
  command=prox?0x83U:0x33U;
  r=leo_touch_sensor_read(&touch->state,command,b,prox?3U:2U,leoLightWay);
  if(r==LEO_TOUCH_OK){value=prox?(uint32_t)(b[1]&1U):((uint32_t)b[0]<<8)|b[1];*read=true;}
 }
 bool done=leoCmOn==target;
 if(r!=LEO_TOUCH_OK)bus=touch->state.last_diagnostic;
 *usable=touch->state.ready!=0;
 IOLockUnlock(touch->lock);
 /* An empty bus reads as ones: that is an error, not a very bright lamp. */
 if(*read&&!prox&&value>1023U){*read=false;r=LEO_TOUCH_PROTOCOL;bus=value;}
 if(*read)raw=value;
 if(r!=LEO_TOUCH_OK&&r!=LEO_TOUCH_NOT_READY){badResult=r;badBus=bus;badCommand=command;badAt=nowNanoseconds(0);}
 if(r==LEO_TOUCH_OK&&done&&!powered&&want){powered=true;readyAt=nowNanoseconds(0)+(prox?60ULL:1000ULL)*1000000ULL;}
 if(r==LEO_TOUCH_OK&&done&&!want)powered=false;
 return r;
}
void IOS6LeoLightService::sendProximity(uint32_t near)
{
 LeoProxPacket p;bzero(&p,sizeof(p));
 p.timeStamp=mach_absolute_time();p.eventCount=1;p.size=40;p.type=14;p.sender=getRegistryEntryID();p.mask=near;
 if(!queue->enqueue(&p,sizeof(p))){++drops;return;}
 reported=near;sent=true;++events;
}
void IOS6LeoLightService::deliver(uint64_t now)
{
 ++samples;sampledMS=(uint32_t)(now/1000000ULL);haveValue=true;lastResult=0;
 if(now<probeUntil&&(now-shownAt>=950000000ULL||(prox&&raw!=shownRaw))){ /* read by hand: one line a second */
  shownAt=now;shownRaw=raw;
  if(prox){IOLog("prox: %s samples=%u retried=%u errors=%u\n",raw?"far":"NEAR",(unsigned)samples,retried,(unsigned)errors);}
  else IOLog("light: raw=%u lux=%u samples=%u retried=%u errors=%u\n",(unsigned)raw,(unsigned)leo_light_lux(raw),(unsigned)samples,retried,(unsigned)errors);
 }
 if(prox){
  uint32_t near=raw?0U:(uint32_t)LEO_PROX_NEAR;
  if(!near)trusted=true; /* a sensor that never said "far" must not switch the screen off */
  if(!opened||!mode||(near&&!trusted)||(sent&&near==reported))return;
  sendProximity(near);
  if(!sent)return;
 }else{
  if(raw>=(uint32_t)LEO_LIGHT_ALIVE)trusted=true; /* only zeros so far: dark room or dead sensor, unknown */
  if(!opened||!intervalUS||!leoLightToIos||!trusted){firstSamples=0;return;}
  uint32_t lux=leo_light_lux(raw),step=reported/8U+2U;
  if(!sent){if(++firstSamples<2U)return;}
  else{
   /* A shadow of one second does not move the brightness, a flickering lamp neither. */
   int side=lux>reported+step?1:lux+step<reported?-1:0;
   pendingChange=!side?0U:side==pendingSide?pendingChange+1U:1U;pendingSide=side;
   if(pendingChange<2U)return;
  }
  LeoLightPacket p;bzero(&p,sizeof(p));
  p.timeStamp=mach_absolute_time();p.eventCount=1;p.size=56;p.type=12;p.sender=getRegistryEntryID();
  p.level=lux;p.channel[0]=raw;
  if(!queue->enqueue(&p,sizeof(p))){++drops;return;}
  reported=lux;pendingChange=0;pendingSide=0;sent=true;++events;
 }
 static unsigned logs;
 if(logs<40U){++logs;IOLog("IOS6LEO %s raw=%u reported=%u\n",prox?"PROX":"LIGHT",(unsigned)raw,(unsigned)reported);}
}
/* A reading failed, all retries included. Never off for good; the pause grows. */
uint32_t IOS6LeoLightService::failed(int result,bool want,uint64_t now)
{
 ++errors;lastResult=result;tries=0;if(consecutive<100U)++consecutive;
 static unsigned logs;
 if(logs<16U){++logs;IOLog("IOS6LEO %s error=%d at=%s command=%02x bus=%08x in-a-row=%u\n",prox?"PROX":"LIGHT",result,
  leo_light_place(result,badBus),(unsigned)badCommand,(unsigned)badBus,consecutive);}
 if(consecutive>=(unsigned)LEO_LIGHT_LOST){
  haveValue=false;pendingChange=firstSamples=0;
  if(prox&&reported)sendProximity(0); /* never leave the screen held off */
 }
 uint32_t pause=(prox?200U:1000U)<<(consecutive>8U?7U:consecutive-1U),most=prox&&want?2000U:30000U;
 if(pause>most)pause=most;
 notBefore=now+(uint64_t)pause*1000000ULL;
 return pause;
}
/* `light test`: the same questions in each way, one transfer per tick. */
uint32_t IOS6LeoLightService::testTick(void)
{
 const LeoLightRow *row=&leoLightRows[testStep/LEO_LIGHT_TEST_TRIES];uint8_t b[3]={0,0,0};
 IOHIDEventService *touch=leoAuxBusOwner;
 IOLockLock(touch->lock);
 int r=leo_touch_sensor_read(&touch->state,row->command,b,row->bytes,row->way);uint32_t bus=touch->state.last_diagnostic;
 IOLockUnlock(touch->lock);
 if(r==LEO_TOUCH_NOT_READY)return 20;
 if(testStep%LEO_LIGHT_TEST_TRIES==0U){testBad=0;testResult=0;testBus=0;testBytes[0]=testBytes[1]=testBytes[2]=0;}
 if(r!=LEO_TOUCH_OK){++testBad;testResult=r;testBus=bus;}
 else for(unsigned i=0;i<3U;i++)testBytes[i]=b[i];
 if(++testStep%LEO_LIGHT_TEST_TRIES==0U){
  static const char *const ways[3]={"as Linux","old, STOP","STOP+5 ms"};
  IOLog("light test: command %02x %s: good %u of %u, last bytes %02x %02x %02x, error=%d at=%s bus=%08x\n",(unsigned)row->command,ways[row->way],
   (unsigned)LEO_LIGHT_TEST_TRIES-testBad,(unsigned)LEO_LIGHT_TEST_TRIES,(unsigned)testBytes[0],(unsigned)testBytes[1],(unsigned)testBytes[2],testResult,leo_light_place(testResult,testBus),(unsigned)testBus);
  if(testStep==(unsigned)(LEO_LIGHT_TEST_ROWS*LEO_LIGHT_TEST_TRIES))IOLog("light test: end\n");
 }
 return 20;
}
void IOS6LeoLightService::run(IOTimerEventSource *source)
{
 IOLockLock(lock);
 uint64_t now=nowNanoseconds(0);bool want=wanted(now),read=false,usable=true;uint32_t next=0;
 bool asked=prox?mode!=0:intervalUS!=0;
 wantNow=want;
 if(!want){tries=0;testStep=LEO_LIGHT_TEST_ROWS*LEO_LIGHT_TEST_TRIES;}
 if(now<notBefore)next=(uint32_t)((notBefore-now)/1000000ULL)+1U;
 else if(want&&powered&&now<readyAt)next=(uint32_t)((readyAt-now)/1000000ULL)+1U;
 else if(want&&powered&&testStep<(unsigned)(LEO_LIGHT_TEST_ROWS*LEO_LIGHT_TEST_TRIES))next=testTick();
 else if(want||powered){
  int r=transfer(want,&read,&usable);
  if(r==LEO_TOUCH_NOT_READY)next=!usable?200U:prox?5U:20U;
  else if((r==LEO_TOUCH_BUS_ERROR||r==LEO_TOUCH_TIMEOUT)&&usable&&tries<(unsigned)LEO_LIGHT_RETRIES){++tries;++retried;next=LEO_LIGHT_RETRY_MS;}
  else if(r!=LEO_TOUCH_OK)next=failed(r,want,now);
  else{
   tries=0;
   if(read){consecutive=0;deliver(nowNanoseconds(0));next=prox?LEO_PROX_MS:LEO_LIGHT_MS;}
   else next=2U;
  }
 }
 if(!next&&(asked||now<probeUntil))next=prox?200U:500U; /* reader closed or screen off: look again */
 if(next)(void)source->setTimeoutMS(next);
 IOLockUnlock(lock);
}
void IOS6LeoLightService::lightTick(OSObject *owner,IOTimerEventSource *source)
{
 IOS6LeoLightService *service=OSDynamicCast(IOS6LeoLightService,owner);
 if(service)service->run(source);
}
static IOS6LeoLightService *leoLightService[2];static IOService *leoLightPlatform;static bool leoLightPublished[2];
static IOLock *leoLightMakeLock;
void IOS6LeoLightService::begin(unsigned seconds,bool test)
{
 IOLockLock(lock);
 uint64_t now=nowNanoseconds(0);
 probeUntil=seconds?now+(uint64_t)seconds*1000000000ULL:0;
 if(seconds){notBefore=0;consecutive=tries=0;}
 if(test)testStep=0;
 (void)timer->setTimeoutMS(2);
 IOLockUnlock(lock);
}
void IOS6LeoLightService::describe(char *out,unsigned cap)
{
 IOLockLock(lock);
 uint64_t now=nowNanoseconds(0);unsigned age=(uint32_t)(now/1000000ULL)-sampledMS;
 if(!haveValue)snprintf(out,cap,"%s: no value\n",prox?"prox":"light");
 else if(prox)snprintf(out,cap,"prox: %s, %u ms ago\n",raw?"far":"NEAR",age);
 else snprintf(out,cap,"light: raw=%u of 1023, about %u lux, %u ms ago\n",(unsigned)raw,(unsigned)leo_light_lux(raw),age);
 unsigned used=(unsigned)strlen(out);
 snprintf(out+used,cap-used," published=%u reader=%u to-iOS=%u interval=%u us mode=%u power=%u reading=%u way=%u samples=%u events=%u last-event=%u drops=%u\n",
  leoLightPublished[prox?1:0]?1U:0U,opened?1U:0U,prox?1U:(unsigned)leoLightToIos,(unsigned)intervalUS,(unsigned)mode,powered?1U:0U,wantNow?1U:0U,(unsigned)leoLightWay,(unsigned)samples,events,(unsigned)reported,drops);
 used=(unsigned)strlen(out);
 snprintf(out+used,cap-used," errors=%u retried=%u in-a-row=%u; last bus error=%d at=%s command=%02x bus=%08x, %u ms ago\n",(unsigned)errors,retried,consecutive,
  badResult,leo_light_place(badResult,badBus),(unsigned)badCommand,(unsigned)badBus,badResult?(unsigned)((now-badAt)/1000000ULL):0U);
 IOLockUnlock(lock);
}
void IOS6LeoLightService::look(struct leo_check_sensor *out)
{
 uint32_t at=sampledMS;bool good=haveValue;uint32_t value=raw;
 out->have=1;out->samples=samples;out->errors=errors;out->last_error=lastResult;out->reading=wantNow?1:0;
 if(!good)return;
 out->raw=prox?(value?0:1):(int32_t)value;
 if(!prox)out->lux=(int32_t)leo_light_lux(value);
 out->age_ms=(int32_t)(((uint32_t)(nowNanoseconds(0)/1000000ULL)-at)&0x7fffffffU);
}
static bool ios6leo_light_make(unsigned which,bool publish)
{
 IOS6LeoLightService *service=new IOS6LeoLightService;if(!service)return false;
 bool attached=service->init()&&service->prepare(which==1U)&&service->attach(leoLightPlatform);
 if(!attached||!service->start(leoLightPlatform)){if(attached)service->detach(leoLightPlatform);service->release();return false;}
 leoLightService[which]=service; /* kept until the next boot */
 if(publish){leoLightPublished[which]=true;service->registerService();}
 return true;
}
static bool leo_light_begin(unsigned which,unsigned seconds,bool test)
{
 if(!leoLightService[which]){
  if(!seconds)return true;
  if(!leoLightMakeLock||!leoLightPlatform||!leoAuxBusOwner)return false;
  IOLockLock(leoLightMakeLock);
  if(!leoLightService[which])(void)ios6leo_light_make(which,false);
  IOLockUnlock(leoLightMakeLock);
  if(!leoLightService[which])return false;
 }
 leoLightService[which]->begin(seconds>30U?30U:seconds,test);
 return true;
}
extern "C" int ios6leo_light_probe(unsigned which,unsigned seconds)
{return which<2U&&leo_light_begin(which,seconds,false)?0:-1;}
extern "C" void ios6leo_light_look(unsigned which,struct leo_check_sensor *out)
{
 if(!out)return;
 out->have=0;out->raw=out->lux=out->age_ms=-1;out->samples=out->errors=0;out->last_error=out->reading=0;
 if(which<2U&&leoLightService[which])leoLightService[which]->look(out);
}
static bool leo_light_word(const char *rest,const char *want)
{while(*want)if(*rest++!=*want++)return false;return !*rest||*rest==' ';}
/* `light` / `prox`: nothing = state, read, test; light also on, off, way 0|1|2. */
extern "C" void ios6leo_light_command(unsigned which,const char *rest,void (*emit)(const char *))
{
 which=which?1U:0U;
 const char *name=which?"prox":"light";char text[640];bool ok=true;
 while(*rest==' ')rest++;
 if(!*rest)ok=true;
 else if(leo_light_word(rest,"read"))ok=leo_light_begin(which,30,false);
 else if(!which&&leo_light_word(rest,"test"))ok=leo_light_begin(0,30,true);
 else if(!which&&leo_light_word(rest,"on"))leoLightToIos=1;
 else if(!which&&leo_light_word(rest,"off"))leoLightToIos=0;
 else if(!which&&leo_light_word(rest,"way")&&rest[3]==' '&&rest[4]>='0'&&rest[4]<='2'&&!rest[5])leoLightWay=(uint32_t)(rest[4]-'0');
 else{emit("usage: light [read|test|on|off|way 0..2], prox [read]\n");return;}
 if(!ok||!leoLightService[which]){
  snprintf(text,sizeof(text),"%s: %s; %s read = sample for 30 s\n",name,ok?"not running":"could not start",name);emit(text);return;
 }
 leoLightService[which]->describe(text,sizeof(text));
 for(char *p=text;*p;){ /* in parts: the console's buffer is small */
  char line[120];unsigned n=0;while(*p&&n<sizeof(line)-1U){line[n++]=*p;if(*p++=='\n')break;}
  line[n]=0;emit(line);
 }
}
static void ios6leo_register_light(IOService *platform)
{
 static const char *const names[2]={"leo_als","leo_prox"};
 leoLightPlatform=platform;leoLightMakeLock=IOLockAlloc();
 for(unsigned i=0;i<2;i++){
  int enabled=0;
  if(!PE_parse_boot_argn(names[i],&enabled,sizeof(enabled))||enabled<=0||!leoAuxBusOwner)continue;
  if(!i&&enabled==2)leoLightToIos=1;
  bool ok=ios6leo_light_make(i,true);
  IOLog("IOS6LEO %s %s\n",names[i],ok?"published":"could not start");
 }
}
#endif
