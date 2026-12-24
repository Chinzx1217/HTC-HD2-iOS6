#ifndef IOS6_LEO_COMPASS_H
#define IOS6_LEO_COMPASS_H
/* HTC Leo AKM8973 magnetometer (I2C 0x1C on the touch bus), published as the
 * stock iOS 6 compass HID service (usage 0xFF00/10, event type 21, values in uT).
 * Included once, by IOS7LeoHIDTouch.cpp, after IOS6LeoAccel.h: it uses that
 * file's packet, axis map and constants, and borrows the touch bus lock the
 * same way for one short transaction at a time.
 *
 * Boot-args:
 *  leo_compass=1  publish the service (default 0: nothing here runs unless the
 *                 debug monitor is told `compass read`)
 *  leo_cmap=NNN   axis map for iOS x,y,z: 1,2,3 = chip X,Y,Z; 4,5,6 = -X,-Y,-Z.
 *                 Default 243 = HTCLEO_LAYOUTS[0] of the board file (x=Y, y=-X,
 *                 z=Z); NOT yet compared with a real compass.
 *
 * Debug monitor: `compass read` samples 5 times a second for 30 s, `compass`
 * prints the last raw x/y/z and the temperature.
 *
 * Range: the chip measures only about +-127 uT around an offset set by one DAC
 * per axis (16 uT a step). The kernel searches the offset itself when an axis
 * is at its end. IONameMatch is deliberately NOT "compass,akm8973s": with that
 * name Apple's CompassPlugIn would run its own search over the same registers.
 *
 * Asleep: the chip switches itself off after every single measurement, so no
 * reader, a dark panel or a halted driver all mean no traffic and no current. */

extern "C" volatile int ios6leo_compass_published;
volatile int ios6leo_compass_published=0; /* read by sysctl hw.model (kern_mib.c) */

enum {LEO_MAG_RESET,LEO_MAG_WRITE,LEO_MAG_GAINS,LEO_MAG_DATA};
enum {LEO_MAG_FROM_ARG=0,LEO_MAG_FROM_DAC=1,LEO_MAG_FROM_GAIN=2};
struct LeoMagOp {uint8_t kind,reg,arg,from,afterMs;};
static const LeoMagOp leoMagWake[]={
 {LEO_MAG_RESET,0,0,0,2},{LEO_MAG_RESET,0,1,0,2},
 {LEO_MAG_WRITE,0xe0,0x02,LEO_MAG_FROM_ARG,2},   /* EEPROM read mode */
 {LEO_MAG_GAINS,0x66,0,0,2},                     /* factory gain trims */
 {LEO_MAG_WRITE,0xe0,0x03,LEO_MAG_FROM_ARG,2},   /* power-down */
 {LEO_MAG_WRITE,0xe4,0,LEO_MAG_FROM_GAIN,2},
 {LEO_MAG_WRITE,0xe1,0,LEO_MAG_FROM_DAC,2}
};
static const LeoMagOp leoMagRange[]={{LEO_MAG_WRITE,0xe1,0,LEO_MAG_FROM_DAC,2}};
static const LeoMagOp leoMagSample[]={
 {LEO_MAG_WRITE,0xe0,0x00,LEO_MAG_FROM_ARG,15},  /* one measurement, then power-down */
 {LEO_MAG_DATA,0xc0,0,0,2}
};
enum {LEO_MAG_MIN_US=50000,LEO_MAG_EDGE=110,LEO_MAG_STEP_UT=16,LEO_MAG_DAC_MAX=127};

static uint8_t leo_mag_dac_code(int n){return n>0?(uint8_t)(0x80|n):(uint8_t)-n;}

class IOS6LeoCompassService : public IOHIDEventService {
 OSDeclareDefaultStructors(IOS6LeoCompassService)
 const LeoMagOp *program;unsigned programCount,programCounter;
 uint32_t intervalUS;
 bool awake,halted,rangeDirty,gainsValid,haveBase;
 uint8_t axisMap[3],gain[3];
 int dac[3],base[3];               /* DAC steps now / after the first search */
 int searchStep;uint8_t searchAxes;bool searchFlipped;int direction;
 int32_t raw[3],temperature;       /* counts around 0 (about 1 uT); 0.1 degree */
 uint64_t programStart,sampleDue,quietUntil,notBefore,searchAfter,probeUntil,sampledAt;
 unsigned seenReleases,consecutive,score,good,late,busyRun;
 unsigned samples,drops,errors,errorLogs,searches;
 int32_t shown[3];
 static void compassTick(OSObject *,IOTimerEventSource *);
 bool publishCompassProperties(void);
 void begin(const LeoMagOp *,unsigned,uint64_t);
 int transact(const LeoMagOp *,bool *usable,bool *ready);
 uint32_t fail(int,const LeoMagOp *,bool,uint64_t);
 uint32_t step(uint64_t);
 bool searching(uint64_t);
 void deliver(void);
 void run(IOTimerEventSource *);
 uint32_t period(uint64_t now){return searchStep?(uint32_t)LEO_MAG_MIN_US:now<probeUntil&&(!intervalUS||!opened||intervalUS>LEO_ACCEL_PROBE_US)?LEO_ACCEL_PROBE_US:opened?intervalUS:0;}
 bool wanted(uint64_t now){return now<probeUntil||(opened&&intervalUS);}
public:
 void command(bool read,char *out,unsigned cap);
 virtual bool init(OSDictionary *dictionary=0);
 virtual bool start(IOService *provider);
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoCompassService,IOHIDEventService)

bool IOS6LeoCompassService::init(OSDictionary *dictionary)
{
 if(!IOHIDEventService::init(dictionary))return false;
 buttons=true; /* "not the touch panel", as in the accelerometer */
 program=0;programCount=programCounter=0;intervalUS=0;
 awake=halted=rangeDirty=gainsValid=haveBase=searchFlipped=false;
 axisMap[0]=2;axisMap[1]=4;axisMap[2]=3;searchStep=0;searchAxes=0;direction=1;temperature=0;
 for(unsigned i=0;i<3;i++){gain[i]=0;dac[i]=base[i]=0;raw[i]=shown[i]=0;}
 programStart=sampleDue=quietUntil=notBefore=searchAfter=probeUntil=sampledAt=0;
 seenReleases=consecutive=score=good=late=busyRun=0;
 samples=drops=errors=errorLogs=searches=0;
 return true;
}
bool IOS6LeoCompassService::publishCompassProperties(void)
{
 setName("IOS6LeoCompass");setProperty("HIDServiceSupport",true);
 setProperty("IONameMatch","compass,leo-akm8973");
 setProperty("PrimaryUsagePage",0xff00,32);setProperty("PrimaryUsage",10,32);
 setProperty("Built-In",true);setProperty("Transport","I2C");
 setProperty("Product","HTC Leo AKM8973 compass");setProperty("Manufacturer","HD2 legacy lab");
 setProperty("VendorID",(unsigned long long)0,32);setProperty("ProductID",10,32);
 setProperty("ReportInterval",(unsigned long long)0,32);setProperty("QueueSize",4096,32);
 OSArray *pairs=OSArray::withCapacity(1);OSDictionary *pair=OSDictionary::withCapacity(2);
 OSNumber *page=OSNumber::withNumber(0xff00ULL,32),*usage=OSNumber::withNumber(10ULL,32);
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
bool IOS6LeoCompassService::start(IOService *provider)
{
 if(!leoAuxBusOwner || !IOService::start(provider))return false;
 uint32_t value=0;
 if(PE_parse_boot_argn("leo_cmap",&value,sizeof(value)) && !leo_accel_parse_map(value,axisMap))
  IOLog("IOS6LEO COMPASS leo_cmap=%u is not a valid map; default kept\n",(unsigned)value);
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
 if(!lock || !queue || !queue->initWithCapacity(4096))return false;
 queueMemory=queue->getMemoryDescriptor();if(!queueMemory)return false;
 loop=IOWorkLoop::workLoop();timer=IOTimerEventSource::timerEventSource(this,compassTick);
 if(!loop || !timer || loop->addEventSource(timer)!=kIOReturnSuccess)return false;
 return publishCompassProperties();
}
IOReturn IOS6LeoCompassService::setProperties(OSObject *properties)
{
 OSDictionary *dictionary=OSDynamicCast(OSDictionary,properties);
 if(!dictionary)return kIOReturnUnsupported;
 OSNumber *number=OSDynamicCast(OSNumber,dictionary->getObject("ReportInterval"));
 /* locationd asks for a new range search with either spelling (6.1.6). */
 bool reset=dictionary->getObject("IOHIDCompasssResetDAC")||dictionary->getObject("IOHIDCompassResetDAC");
 if(!number && !reset)return kIOReturnUnsupported;
 IOLockLock(lock);
 uint32_t us=intervalUS;
 if(number){
  us=number->unsigned32BitValue();
  if(us&0x80000000U)us=0;
  if(us && us<LEO_MAG_MIN_US)us=LEO_MAG_MIN_US;
  if(us>LEO_ACCEL_MAX_US)us=LEO_ACCEL_MAX_US;
 }
 bool changed=intervalUS!=us;intervalUS=us;
 if(reset && !searchStep){searchStep=64;searchAxes=7;searchFlipped=false;for(unsigned i=0;i<3;i++)dac[i]=0;rangeDirty=true;++searches;}
 if((changed||reset) && !halted)(void)timer->setTimeoutMS(LEO_ACCEL_SETTLE_MS);
 IOLockUnlock(lock);
 if(number)setProperty("ReportInterval",us,32);
 static unsigned logs;
 if((changed||reset) && logs<16U){++logs;IOLog("IOS6LEO COMPASS ReportInterval=%u us%s\n",(unsigned)us,reset?", new range search":"");}
 return kIOReturnSuccess;
}
void IOS6LeoCompassService::begin(const LeoMagOp *ops,unsigned count,uint64_t now)
{program=ops;programCount=count;programCounter=0;programStart=now;}
/* One transaction under the touch lock. Lock order: this service, then touch. */
int IOS6LeoCompassService::transact(const LeoMagOp *op,bool *usable,bool *ready)
{
 IOHIDEventService *touch=leoAuxBusOwner;uint8_t b[5]={0,0,0,0,0};int r=LEO_TOUCH_ARGUMENT;unsigned i;
 *ready=true;
 IOLockLock(touch->lock);
 if(touch->previousDown)r=LEO_TOUCH_NOT_READY;
 else switch(op->kind){
  case LEO_MAG_RESET:r=leo_touch_compass_reset(&touch->state,op->arg);break;
  case LEO_MAG_WRITE:
   if(op->from==LEO_MAG_FROM_GAIN && !gainsValid){r=LEO_TOUCH_OK;break;}
   b[0]=op->arg;
   if(op->from==LEO_MAG_FROM_DAC)for(i=0;i<3;i++)b[i]=leo_mag_dac_code(dac[i]);
   if(op->from==LEO_MAG_FROM_GAIN)for(i=0;i<3;i++)b[i]=gain[i];
   r=leo_touch_compass_write(&touch->state,op->reg,b,op->from==LEO_MAG_FROM_ARG?1U:3U);
   if(r==LEO_TOUCH_OK && op->from==LEO_MAG_FROM_DAC)rangeDirty=false;
   break;
  case LEO_MAG_GAINS:r=leo_touch_compass_read(&touch->state,op->reg,b,3);
   if(r==LEO_TOUCH_OK){
    gainsValid=(b[0]|b[1]|b[2]) && (b[0]&b[1]&b[2])!=0xffU;
    for(i=0;i<3;i++)gain[i]=b[i];
   }
   break;
  case LEO_MAG_DATA:r=leo_touch_compass_read(&touch->state,op->reg,b,5);
   if(r!=LEO_TOUCH_OK)break;
   if(b[0]==0xffU && b[1]==0xffU){r=LEO_TOUCH_PROTOCOL;break;} /* floating bus */
   if(!(b[0]&1U)){*ready=false;break;}
   for(i=0;i<3;i++)raw[i]=(int32_t)b[2+i]-128;
   temperature=1100-((int32_t)b[1]*25)/4;
   break;
 }
 *usable=touch->state.ready!=0;
 IOLockUnlock(touch->lock);
 return r;
}
uint32_t IOS6LeoCompassService::fail(int result,const LeoMagOp *op,bool usable,uint64_t now)
{
 ++errors;good=0;
 if(consecutive<LEO_ACCEL_CONSECUTIVE)++consecutive;
 if(score<LEO_ACCEL_SCORE)++score;
 if(errorLogs<16U){++errorLogs;IOLog("IOS6LEO COMPASS transfer error=%d op=%u reg=%x consecutive=%u score=%u\n",
  result,(unsigned)op->kind,(unsigned)op->reg,consecutive,score);}
 if(program!=leoMagSample || consecutive>=3U)awake=false;
 program=0;
 if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  halted=true;searchStep=0;
  IOLog("IOS6LEO COMPASS stopped for this boot (%s); touch keeps the bus\n",usable?"repeated errors":"bus not usable");
  return 0;
 }
 uint32_t ms=250U<<(consecutive>5U?4U:consecutive-1U);
 notBefore=now+(uint64_t)ms*LEO_ACCEL_MS;
 return ms;
}
/* Range search, one step per sample. True = this sample is not for iOS. */
bool IOS6LeoCompassService::searching(uint64_t now)
{
 unsigned i;
 if(!searchStep){
  uint8_t ends=0;
  for(i=0;i<3;i++)if(raw[i]>=LEO_MAG_EDGE||raw[i]<=-LEO_MAG_EDGE)ends|=(uint8_t)(1U<<i);
  if(!ends || now<searchAfter){
   if(!ends && !haveBase){haveBase=true;for(i=0;i<3;i++)base[i]=dac[i];}
   return false;
  }
  /* A plain binary search from the middle: up to 7 more samples. */
  searchAxes=ends;searchStep=64;searchFlipped=false;++searches;rangeDirty=true;
  for(i=0;i<3;i++)if(ends&(1U<<i))dac[i]=0;
  return true;
 }
 if(searchStep==256){ /* the sample after the last step: did it help? */
  bool stuck=false;
  for(i=0;i<3;i++)if((searchAxes&(1U<<i))&&(raw[i]>=LEO_MAG_EDGE||raw[i]<=-LEO_MAG_EDGE))stuck=true;
  if(stuck && !searchFlipped){ /* the DAC works the other way round: once more */
   direction=-direction;searchFlipped=true;searchStep=64;rangeDirty=true;
   for(i=0;i<3;i++)if(searchAxes&(1U<<i))dac[i]=0;
   return true;
  }
  if(stuck && searchFlipped)direction=-direction;
  searchStep=0;searchAfter=now+(stuck?10000ULL:1000ULL)*LEO_ACCEL_MS;
  if(!haveBase && !stuck){haveBase=true;for(i=0;i<3;i++)base[i]=dac[i];}
  static unsigned logs;
  if(logs<12U){++logs;IOLog("IOS6LEO COMPASS range dac=%d,%d,%d raw=%d,%d,%d direction=%d%s\n",dac[0],dac[1],dac[2],
   (int)raw[0],(int)raw[1],(int)raw[2],direction,stuck?" STILL AT THE END":"");}
  return stuck;
 }
 for(i=0;i<3;i++)if(searchAxes&(1U<<i)){
  int n=dac[i]+(raw[i]>0?-searchStep:searchStep)*direction;
  dac[i]=n>LEO_MAG_DAC_MAX?LEO_MAG_DAC_MAX:n<-LEO_MAG_DAC_MAX?-LEO_MAG_DAC_MAX:n;
 }
 rangeDirty=true;searchStep=searchStep>1?searchStep/2:256;
 return true;
}
void IOS6LeoCompassService::deliver(void)
{
 uint64_t now=nowNanoseconds(0);int32_t field[3],v[3];
 sampledAt=now;
 if(searching(now))return;
 /* Raising the DAC raises the reading; take the change since the first search
  * out again, so a later search does not look like a turn of the phone. */
 for(unsigned i=0;i<3;i++)field[i]=raw[i]-(dac[i]-base[i])*LEO_MAG_STEP_UT*direction;
 leo_accel_map(axisMap,field,v);
 for(unsigned i=0;i<3;i++)shown[i]=v[i];
 LeoAccelPacket packet;bzero(&packet,sizeof(packet)); /* same 60-byte axis event */
 packet.timeStamp=mach_absolute_time();packet.eventCount=1;
 packet.size=44;packet.type=21;packet.sender=getRegistryEntryID();
 packet.x=v[0]*65536;packet.y=v[1]*65536;packet.z=v[2]*65536; /* uT, 16.16 */
 ++samples;
 if(opened && !queue->enqueue(&packet,sizeof(packet)))++drops;
 if(samples<=4U)IOLog("IOS6LEO COMPASS raw=%d,%d,%d ios=%d,%d,%d uT temp=%d dac=%d,%d,%d\n",(int)raw[0],(int)raw[1],(int)raw[2],
  (int)v[0],(int)v[1],(int)v[2],(int)temperature/10,dac[0],dac[1],dac[2]);
}
uint32_t IOS6LeoCompassService::step(uint64_t now)
{
 IOHIDEventService *touch=leoAuxBusOwner;const LeoMagOp *op=&program[programCounter];
 bool down=touch->previousDown || touch->state.last_contacts;
 unsigned releases=touch->state.releases;
 if(down || releases!=seenReleases){seenReleases=releases;quietUntil=now+150ULL*LEO_ACCEL_MS;}
 if(now<quietUntil){if(program==leoMagSample)program=0;return 40;}
 if(!touch->state.ready){program=0;awake=false;return 1000;} /* someone else's bus fault */
 bool usable=true,ready=true;int r=transact(op,&usable,&ready);
 if(r==LEO_TOUCH_NOT_READY && usable){
  if(++busyRun>50U)return 40;
  return 4;
 }
 busyRun=0;
 if(r==LEO_TOUCH_NOT_READY){program=0;awake=false;return 1000;}
 if(r!=LEO_TOUCH_OK)return fail(r,op,usable,now);
 if(!ready){ /* measurement still running */
  if(++late<5U)return 5;
  late=0;return fail(LEO_TOUCH_TIMEOUT,op,usable,now);
 }
 late=0;
 if(++programCounter<programCount)return op->afterMs;
 const LeoMagOp *finished=program;program=0;
 if(finished==leoMagWake){awake=true;sampleDue=0;}
 else if(finished==leoMagSample){
  consecutive=0;
  if(++good>=100U){good=0;if(score)--score;}
  sampleDue=programStart+(uint64_t)period(now)*1000ULL;
  deliver();
 }
 return op->afterMs;
}
void IOS6LeoCompassService::run(IOTimerEventSource *source)
{
 uint32_t next=0;
 IOLockLock(lock);
 if(!halted){
  uint64_t now=nowNanoseconds(0);
  bool want=wanted(now) && !ios6leo_display_is_dark();
  if(now<notBefore){
   uint64_t left=notBefore-now;
   next=left>1000ULL*LEO_ACCEL_MS?1000U:(uint32_t)left/1000000U+1U;
  }else{
   if(!program){
    if(want && !awake)begin(leoMagWake,LEO_ACCEL_COUNT(leoMagWake),now);
    else if(want && rangeDirty)begin(leoMagRange,LEO_ACCEL_COUNT(leoMagRange),now);
    else if(want && now>=sampleDue)begin(leoMagSample,LEO_ACCEL_COUNT(leoMagSample),now);
    else if(want){
     uint64_t left=sampleDue-now;
     next=left>1000ULL*LEO_ACCEL_MS?1000U:(uint32_t)left/1000000U+1U;
    }else if(intervalUS || now<probeUntil)next=500; /* panel dark or reader closed */
   }
   /* Nothing to send to sleep: at most finish the measurement that runs. */
   if(program)next=step(now);
  }
  if(next && !halted && source->setTimeoutMS(next)!=kIOReturnSuccess){
   halted=true;IOLog("IOS6LEO COMPASS re-arm failed; stopped\n");
  }
 }
 IOLockUnlock(lock);
}
void IOS6LeoCompassService::compassTick(OSObject *owner,IOTimerEventSource *source)
{
 IOS6LeoCompassService *service=OSDynamicCast(IOS6LeoCompassService,owner);
 if(service)service->run(source);
}
static IOS6LeoCompassService *compassService;static IOService *compassPlatform;
void IOS6LeoCompassService::command(bool read,char *out,unsigned cap)
{
 IOLockLock(lock);
 uint64_t now=nowNanoseconds(0);
 if(read && !halted){probeUntil=now+LEO_ACCEL_PROBE_MS*LEO_ACCEL_MS;sampleDue=0;(void)timer->setTimeoutMS(LEO_ACCEL_SETTLE_MS);}
 if(sampledAt)snprintf(out,cap,"compass raw x=%d y=%d z=%d  ios x=%d y=%d z=%d uT  temp=%d.%d C, %u ms ago\n",
  (int)raw[0],(int)raw[1],(int)raw[2],(int)shown[0],(int)shown[1],(int)shown[2],(int)temperature/10,(int)(temperature<0?-temperature:temperature)%10,
  (unsigned)((now-sampledAt)/LEO_ACCEL_MS));
 else snprintf(out,cap,"compass: no sample yet\n");
 unsigned used=(unsigned)strlen(out);
 snprintf(out+used,cap-used," published=%u interval=%uus reader=%u stopped=%u samples=%u drops=%u errors=%u searches=%u%s\n dac=%d,%d,%d direction=%d gain=%02x,%02x,%02x%s map=%u%u%u\n",
  ios6leo_compass_published?1U:0U,(unsigned)intervalUS,opened?1U:0U,halted?1U:0U,samples,drops,errors,searches,searchStep?" (searching)":"",
  dac[0],dac[1],dac[2],direction,gain[0],gain[1],gain[2],gainsValid?"":" (not used)",axisMap[0],axisMap[1],axisMap[2]);
 IOLockUnlock(lock);
}
extern "C" void ios6leo_compass_command(bool read,char *out,unsigned cap)
{
 if(!compassService && read && compassPlatform && leoAuxBusOwner){ /* not registered: iOS does not find it */
  IOS6LeoCompassService *service=new IOS6LeoCompassService;
  bool attached=service && service->init() && service->attach(compassPlatform);
  if(attached && service->start(compassPlatform))compassService=service;
  else{if(attached)service->detach(compassPlatform);if(service)service->release();}
 }
 if(compassService)compassService->command(read,out,cap);
 else snprintf(out,cap,read?"compass: could not start\n":"compass: not running; compass read = sample for 30 s\n");
}
/* leo_compass absent or 0: one boot-arg lookup and nothing else. */
static void ios6leo_register_compass(IOService *platform)
{
 compassPlatform=platform;
 int enabled=0;
 if(!PE_parse_boot_argn("leo_compass",&enabled,sizeof(enabled)) || enabled<=0)return;
 if(!leoAuxBusOwner){IOLog("IOS6LEO COMPASS no touch bus owner; not published\n");return;}
 IOS6LeoCompassService *service=new IOS6LeoCompassService;if(!service)return;
 bool attached=service->init() && service->attach(platform);
 if(attached && service->start(platform)){
  compassService=service;service->retain();
  service->registerService();ios6leo_compass_published=1;OSMemoryBarrier();
  IOLog("IOS6LEO COMPASS published usage ff00/10 event21; bus idle until a client asks\n");
 }else if(attached)service->detach(platform);
 service->release();
}
#endif
