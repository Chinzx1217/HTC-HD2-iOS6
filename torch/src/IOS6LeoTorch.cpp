#if defined(BOARD_CONFIG_QSD8250_LEO)
/* HTC HD2 camera LED as a flashlight: continuous light only.
 *
 * Chip: AAT1271. Two pins (board-htcleo.h):
 *   GPIO 143  flash strobe. It is only ever written low here; there is no code
 *             that sets it, so the flash current cannot be switched on.
 *   GPIO 159  EN/SET, one-wire control (AAT1271 data sheet, "AS2Cwire"): a burst
 *             of 17..20 rising edges selects register 0..3, high for 500 us
 *             takes it over, a burst of 1..16 edges is the value, high for
 *             500 us again. Low for 500 us switches the chip off and clears it.
 * Continuous levels, the three that HTC's own driver uses (msm_flashlight.c,
 * read for the values only):
 *            register 3 (part of the flash current)  register 0   result
 *   1 low    8 = 1/13.8                              15 = 20 %    about 1.5 %
 *   2 medium 4 = 1/7.3                               15 = 20 %    about 2.7 %
 *   3 high   1 = 1/2                                 15 = 20 %    10 %
 * and register 2 = 4, outputs on, always last. No other value is ever sent.
 *
 * Pulse timing: low 0.3..75 us, high up to 75 us. The timer of this kernel ticks
 * every 30 us, too coarse, so a pulse is a fixed number of reads of the pin
 * register (uncached, 0.1 us or more each). Interrupts are off during a burst; one
 * that still took too long may have been taken over half way: the light goes off
 * and the caller gets an error.
 *
 * Goes off by itself: after 10 minutes (5 at level 3), battery below 3500 mV
 * (not switched on below 3600 mV), panic, restart, power off. Off at boot.
 *
 * Users: service "leo-torch", IORegistryEntrySetCFProperties with a number or
 * { level = 0..3 }; its property "level" is the present state, "minutes" the limit.
 * leo_torch=0: no service and the pins are not touched. */
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
extern "C" {
#include <mach/mach_time.h>
#include <kern/thread_call.h>
}
#include "IOS6LeoProcComm.h"
#include "IOS6LeoTorch.h"

enum{PIN_FLASH=143,PIN_TORCH=159};
enum{FLASH_OUT=0x814/4,FLASH_OE=0x834/4,TORCH_OUT=0x818/4,TORCH_OE=0x838/4,TORCH_IN=0x868/4};
#define FLASH_BIT (1U<<(PIN_FLASH-122))
#define TORCH_BIT (1U<<(PIN_TORCH-153))
enum{PULSE_READS=8,BURST_MAX_US=450,MV_OFF=3500,MV_ON=3600};

static volatile uint32_t *torchRegs;
static IOLock *torchLock;static thread_call_t torchCall;static IOService *torchService;
static volatile bool torchDead;static bool torchPins;
static volatile unsigned torchLevel;static volatile uint64_t torchUntil;
static uint32_t torchMv,torchSets,torchTimeouts,torchLow,torchFaults,torchBurstUs;static int torchLast;

static uint64_t torchNow(void){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
static inline uint32_t regRead(unsigned r){return torchRegs[r];}
static inline void regWrite(unsigned r,uint32_t v){torchRegs[r]=v;__asm__ __volatile__("dsb sy":::"memory");}
/* The other bits of these registers belong to the jack and the headset amplifier:
 * always read, change one bit, write, with interrupts off. */
static void torchPin(bool high){
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint32_t v=regRead(TORCH_OUT);regWrite(TORCH_OUT,high&&!torchDead?v|TORCH_BIT:v&~TORCH_BIT);
 ml_set_interrupts_enabled(enabled);
}
static void flashPinLow(void){
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 regWrite(FLASH_OUT,regRead(FLASH_OUT)&~FLASH_BIT);
 ml_set_interrupts_enabled(enabled);
}
/* Any context, no lock: panic, restart. */
extern "C" void ios6leo_torch_kill(void){
 torchDead=true;if(!torchRegs)return;
 torchPin(false);flashPinLow();
}
static void pulseWait(void){for(unsigned i=0;i<PULSE_READS;i++)(void)regRead(TORCH_IN);}
/* n rising edges, stays high. false: took too long or the phone is going down. */
static bool burst(unsigned n){
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint64_t begin=torchNow();
 for(unsigned i=0;i<n&&!torchDead;i++){
  uint32_t v=regRead(TORCH_OUT);
  regWrite(TORCH_OUT,v&~TORCH_BIT);pulseWait();
  regWrite(TORCH_OUT,v|TORCH_BIT);pulseWait();
 }
 torchBurstUs=(uint32_t)((torchNow()-begin)/1000ULL);
 bool good=!torchDead&&torchBurstUs<=BURST_MAX_US;
 if(!good)regWrite(TORCH_OUT,regRead(TORCH_OUT)&~TORCH_BIT);
 ml_set_interrupts_enabled(enabled);
 return good;
}
static bool chipWrite(unsigned reg,unsigned value){
 if(!burst(17U+reg))return false;
 IOSleep(2);
 if(!burst(value))return false;
 IOSleep(2);return true;
}
static void publishLocked(void){
 if(!torchService)return;
 torchService->setProperty("level",torchLevel,32);
}
static void offLocked(void){
 torchPin(false);flashPinLow();
 IOSleep(2);                                                 /* the chip forgets everything */
 torchLevel=0;thread_call_cancel(torchCall);publishLocked();
}
static bool pinsLocked(void){
 if(torchPins)return true;
 const unsigned pins[2]={PIN_FLASH,PIN_TORCH};
 for(unsigned i=0;i<2;i++){                                  /* GPIO, output, no pull, 2 mA */
  uint32_t cfg=(pins[i]<<4)|(1U<<14),off=0,status=0;
  int r=ios6leo_proc_comm(37U /* GPIO_TLMM_CONFIG_EX */,&cfg,&off,&status);
  if(r){IOLog("leo-torch: GPIO %u refused r=%d status=%u\n",pins[i],r,(unsigned)status);return false;}
 }
 torchPins=true;return true;
}
static uint32_t minutesFor(unsigned level){return level>=3U?5U:10U;}
static void callAt(uint64_t ns){
 AbsoluteTime deadline;uint64_t now=torchNow();
 clock_interval_to_deadline(ns>now?(uint32_t)((ns-now)/1000000ULL)+20U:20U,kMillisecondScale,&deadline);
 thread_call_enter_delayed(torchCall,deadline);
}
static IOReturn setLocked(unsigned level){
 static const uint8_t ratio[4]={0,8,4,1};
 if(level>3U)return kIOReturnBadArgument;
 if(!torchRegs||torchDead)return kIOReturnNotReady;
 if(level&&level==torchLevel)return kIOReturnSuccess;        /* the time limit keeps running */
 if(level&&!torchLevel&&torchMv&&torchMv<MV_ON){++torchLow;return kIOReturnNoPower;}
 if(level&&!pinsLocked())return kIOReturnIOError;
 uint64_t until=torchLevel?torchUntil:0;                     /* another level does not start the time again */
 offLocked();
 if(!level)return kIOReturnSuccess;
 if(!chipWrite(3U,ratio[level])||!chipWrite(0U,15U)||!chipWrite(2U,4U)){++torchFaults;offLocked();return kIOReturnIOError;}
 uint64_t limit=torchNow()+(uint64_t)minutesFor(level)*60000000000ULL;
 torchUntil=until&&until<limit?until:limit;torchLevel=level;++torchSets;
 callAt(torchUntil);publishLocked();
 if(torchSets<=8U)IOLog("leo-torch: level %u\n",level);
 return kIOReturnSuccess;
}
static IOReturn torchSet(unsigned level){
 if(!torchLock)return kIOReturnNotReady;
 IOLockLock(torchLock);IOReturn r=setLocked(level);torchLast=(int)r;IOLockUnlock(torchLock);return r;
}
static void checkLocked(void){
 if(torchLevel&&torchNow()>=torchUntil){++torchTimeouts;offLocked();}
 else if(torchLevel&&torchMv&&torchMv<MV_OFF){++torchLow;offLocked();}
 else if(!torchLevel&&(regRead(TORCH_OUT)&TORCH_BIT)){++torchFaults;offLocked();}
 if(regRead(FLASH_OUT)&FLASH_BIT){++torchFaults;flashPinLow();}
}
static void torchLimit(thread_call_param_t,thread_call_param_t){
 IOLockLock(torchLock);checkLocked();if(torchLevel)callAt(torchUntil);IOLockUnlock(torchLock);
}
void ios6leo_torch_tick(void){
 if(!torchRegs||torchDead)return;
 IOLockLock(torchLock);checkLocked();IOLockUnlock(torchLock);
}
void ios6leo_torch_gauge(bool valid,uint32_t mv){if(valid)torchMv=mv;}

class IOS6LeoTorch : public IOService {
 OSDeclareDefaultStructors(IOS6LeoTorch)
public:
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoTorch,IOService)
IOReturn IOS6LeoTorch::setProperties(OSObject *properties)
{
 OSNumber *number=OSDynamicCast(OSNumber,properties);
 if(OSDictionary *d=OSDynamicCast(OSDictionary,properties))number=OSDynamicCast(OSNumber,d->getObject("level"));
 return number?torchSet(number->unsigned32BitValue()):kIOReturnBadArgument;
}

/* ---- debug monitor ---- */
extern "C" void ios6leo_torch_command(int level,char *out,unsigned cap){
 int r=0;if(level>=0)r=(int)torchSet((unsigned)level);
 if(!torchRegs){snprintf(out,cap,"torch: off by leo_torch=0 or not mapped\n");return;}
 uint64_t now=torchNow();unsigned on=torchLevel;
 snprintf(out,cap,"torch level=%u left=%us r=%x pins=%u%u%u battery=%umV sets=%u timeouts=%u low=%u faults=%u burst=%uus\n",on,
  on&&torchUntil>now?(unsigned)((torchUntil-now)/1000000000ULL):0U,(unsigned)r,(regRead(TORCH_OUT)&TORCH_BIT)?1U:0U,
  (regRead(TORCH_IN)&TORCH_BIT)?1U:0U,(regRead(FLASH_OUT)&FLASH_BIT)?1U:0U,(unsigned)torchMv,(unsigned)torchSets,
  (unsigned)torchTimeouts,(unsigned)torchLow,(unsigned)torchFaults,(unsigned)torchBurstUs);
}

void ios6leo_register_torch(IOService *platform)
{
 int allowed=1;(void)PE_parse_boot_argn("leo_torch",&allowed,sizeof(allowed));
 if(allowed<=0||!platform)return;
 IOLock *lock=IOLockAlloc();torchCall=thread_call_allocate(torchLimit,0);
 IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(0xa9000000U,4096,kIODirectionInOut);
 IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;              /* kept for good */
 if(!lock||!torchCall||!m||!m->getAddress()){IOLog("leo-torch: no memory or GPIO map\n");return;}
 torchLock=lock;torchRegs=(volatile uint32_t *)m->getAddress();
 torchPin(false);flashPinLow();                              /* low first, then outputs */
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 regWrite(FLASH_OE,regRead(FLASH_OE)|FLASH_BIT);regWrite(TORCH_OE,regRead(TORCH_OE)|TORCH_BIT);
 ml_set_interrupts_enabled(enabled);
 IOS6LeoTorch *s=new IOS6LeoTorch;
 if(s&&s->init()){
  s->setName("leo-torch");s->setProperty("level",0ULL,32);s->setProperty("levels",3ULL,32);
  if(s->attach(platform)){torchService=s;s->registerService();IOLog("leo-torch: service published, light off\n");return;}
 }
 if(s)s->release();
}
#endif
