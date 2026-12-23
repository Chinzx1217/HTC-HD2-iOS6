#if defined(BOARD_CONFIG_QSD8250_LEO)
/* HTC HD2 vibration motor and notification light.
 *
 * Motor: GPIO 100, high = on, no voltage or speed control (board-htcleo.c
 * timed_gpio "vibrator"). OUT_4 / OE_4 / IN_4 are GPIO1 +0x80c / +0x82c /
 * +0x85c, bit 5; bits 0 and 1 of the same registers are the touch I2C pins,
 * so only masked updates with interrupts off.
 *
 * iOS side (read out of CoreMedia, iOS 6.1.6, FigVibrator*): mediaserverd looks
 * for a service whose name is "vibrator" and drives it only with
 * IORegistryEntrySetCFProperties:
 *   number 0                              stop
 *   { hertz_millisecs = [ X, ms, X, ms, ... ], repeat = bool }
 *                                         X = false: pause; true, a number or
 *                                         { intensity = percent }: motor on
 * Silent switch, sound settings and alert patterns are decided by iOS before
 * that call. Nothing here vibrates by itself.
 *
 * The motor always stops: every stretch is at most 5 s (iOS's own limit), a
 * pattern at most 30 s, a repeating one at most 5 min and only while the
 * process that asked is alive. A second timer switches off without any lock,
 * the once-a-second tick checks again, and panic and restart switch off first.
 *
 * Light: microP command 0x51 {0, mode} on the touch bus (board-htcleo-leds.c):
 * 0 off, 1 green, 2 amber, 3 slow green blink made by the microP itself.
 *   cable in           amber, screen on or off
 *   full, cable in     green, screen on or off (HTC's rule in
 *                      ds2746_battery.c: 4110 mV and at most 50 mA in three
 *                      readings, until below 4100 mV)
 *   notification       slow green blink, only while the screen is off
 * "Notification", while the screen is off, is one of
 *   - leo-notify (work/leo-notify, a listener of iOS's own notification service)
 *     set { leo-notification = true } on the vibrator service; also with
 *     do-not-disturb and without any sound;
 *   - iOS asked for a vibration. One within about 3 s of a key (the mute key)
 *     and a repeating one (alarm, call) do not count.
 * It blinks if the screen then stays off for 2 to 3 seconds. An alert that
 * lights the screen never blinks, not even after the screen goes dark again.
 * The blink ends when the screen comes on.
 * One write per change of state, one attempt, never while a finger is down;
 * after a bus error nothing for a minute.
 *
 * Everything is off without its boot argument:
 * leo_vib=1: iOS gets the motor. Without it iOS sees a phone without one and
 *            GPIO 100 is not touched (only the command `vib` does).
 * leo_led=1: charging and full. leo_led=2: also the notification blink; iOS then
 *            sees the vibrator service even without leo_vib=1, but it only
 *            listens and the motor stays off. Its property LeoNotify tells
 *            leo-notify to work; without it that program ends at once.
 * leo_lockview=0: leo-notify puts back the "View in Lock Screen" values that it
 *            switched off (once per app) and leaves them alone.
 *            Without it the light is not touched (only the command `led` does). */
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
extern "C" {
#include <mach/mach_time.h>
#include <kern/thread_call.h>
#include <sys/proc.h>
int ios6leo_hardware_led(unsigned mode);
int ios6leo_display_is_dark(void);
unsigned ios6leo_input_count(void);
}
#include "IOS6LeoAlerts.h"

enum{MOTOR_OUT=0x80c/4,MOTOR_OE=0x82c/4,MOTOR_IN=0x85c/4,MOTOR_BIT=1U<<5};
static bool vibAllowed;static volatile bool ledAsked,ledTold;  /* in the dark: a vibration asked for, a notification reported */
static int ledPolicy=0;static uint32_t ledReports;
enum{VIB_SEGMENTS=64,VIB_ON_MAX=5000,VIB_OFF_MAX=60000,VIB_TOTAL_MAX=30000,VIB_REPEAT_MAX=300000,VIB_TEST_MAX=1000};
static volatile uint32_t *motorRegs;
static IOLock *vibLock;static thread_call_t vibStepCall,vibGuardCall;
static volatile bool motorOn;static volatile uint64_t motorUntil;
static struct{uint32_t ms;bool on;}vibSegment[VIB_SEGMENTS];
static unsigned vibCount,vibAt,vibSteady;static bool vibActive,vibRepeat;static uint64_t vibLimit;static int vibPid;
static uint32_t vibRequests,vibStops,vibForced,vibBad,vibLastCount,vibLastMs;

static uint64_t nowNs(void){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
static void motorWrite(bool on){
 if(!motorRegs)return;
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint32_t v=motorRegs[MOTOR_OUT];motorRegs[MOTOR_OUT]=on?v|MOTOR_BIT:v&~(uint32_t)MOTOR_BIT;
 __asm__ __volatile__("dsb sy":::"memory");
 ml_set_interrupts_enabled(enabled);
}
/* Any context, no lock: panic, restart. */
extern "C" void ios6leo_motor_kill(void){motorOn=false;motorWrite(false);}
static void callIn(thread_call_t call,uint32_t ms){
 AbsoluteTime deadline;clock_interval_to_deadline(ms,kMillisecondScale,&deadline);thread_call_enter_delayed(call,deadline);
}
static void motorSet(bool on,uint32_t ms){
 if(on){motorUntil=nowNs()+(uint64_t)(ms+300U)*1000000ULL;OSMemoryBarrier();motorOn=true;callIn(vibGuardCall,ms+300U);motorWrite(true);}
 else{motorOn=false;motorWrite(false);callIn(vibGuardCall,100U);}   /* and look once more */
}
/* Off when it should be off, or has been on past its time. Takes no lock. */
static void motorCheck(void){
 if(!motorRegs)return;
 if(motorOn&&nowNs()<motorUntil)return;
 if(motorOn||(motorRegs[MOTOR_OUT]&MOTOR_BIT)){++vibForced;ios6leo_motor_kill();}
}
static void vibGuard(thread_call_param_t,thread_call_param_t){
 motorCheck();
 if(motorOn)callIn(vibGuardCall,300U);
}
static bool pidAlive(int pid){
 if(!pid)return true;                                       /* the serial test */
 proc_t p=proc_find(pid);if(!p)return false;proc_rele(p);return true;
}
static void stopLocked(void){vibActive=false;thread_call_cancel(vibStepCall);motorSet(false,0);}
static void stepLocked(void){
 if(!vibActive)return;
 if(vibAt>=vibCount){if(!vibRepeat){stopLocked();return;}vibAt=0;}
 if(nowNs()>=vibLimit||!pidAlive(vibPid)){++vibForced;stopLocked();return;}
 uint32_t ms=vibSegment[vibAt].ms;bool on=vibSegment[vibAt].on;++vibAt;
 if(on){
  if(vibSteady>=VIB_ON_MAX){++vibForced;stopLocked();return;}
  if(ms>VIB_ON_MAX-vibSteady)ms=VIB_ON_MAX-vibSteady;
  vibSteady+=ms;motorSet(true,ms);
 }else{if(ms>=20U)vibSteady=0;motorSet(false,0);}
 callIn(vibStepCall,ms);
}
static void vibStep(thread_call_param_t,thread_call_param_t){IOLockLock(vibLock);stepLocked();IOLockUnlock(vibLock);}

static bool motorReady(void){
 if(!vibLock)return false;
 if(motorRegs)return true;
 IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(0xa9000000U,4096,kIODirectionInOut);
 IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;                /* kept for good */
 if(!m)return false;
 motorRegs=(volatile uint32_t *)m->getAddress();if(!motorRegs)return false;
 motorWrite(false);                                          /* low first, then make it an output */
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 motorRegs[MOTOR_OE]|=MOTOR_BIT;__asm__ __volatile__("dsb sy":::"memory");
 ml_set_interrupts_enabled(enabled);
 return true;
}

class IOS6LeoVibrator : public IOService {
 OSDeclareDefaultStructors(IOS6LeoVibrator)
public:
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoVibrator,IOService)
IOReturn IOS6LeoVibrator::setProperties(OSObject *properties)
{
 if(OSNumber *number=OSDynamicCast(OSNumber,properties)){
  if(number->unsigned32BitValue()){++vibBad;return kIOReturnBadArgument;}
  IOLockLock(vibLock);++vibStops;if(vibAllowed)stopLocked();IOLockUnlock(vibLock);return kIOReturnSuccess;
 }
 OSDictionary *dictionary=OSDynamicCast(OSDictionary,properties);
 if(dictionary&&dictionary->getObject("leo-notification")){
  ++ledReports;if(ledPolicy>=2&&ios6leo_display_is_dark())ledTold=true;
  return kIOReturnSuccess;
 }
 OSArray *pattern=dictionary?OSDynamicCast(OSArray,dictionary->getObject("hertz_millisecs")):0;
 if(!pattern||pattern->getCount()<2U){++vibBad;return kIOReturnBadArgument;}
 IOLockLock(vibLock);
 if(vibAllowed)stopLocked();
 vibCount=0;uint32_t total=0;bool any=false;
 for(unsigned i=0;i+1U<pattern->getCount()&&vibCount<VIB_SEGMENTS;i+=2U){
  OSObject *what=pattern->getObject(i);OSNumber *time=OSDynamicCast(OSNumber,pattern->getObject(i+1U));
  if(!time)break;
  bool on=false;
  if(OSBoolean *b=OSDynamicCast(OSBoolean,what))on=b->isTrue();
  else if(OSNumber *n=OSDynamicCast(OSNumber,what))on=n->unsigned32BitValue()!=0;
  else if(OSDictionary *d=OSDynamicCast(OSDictionary,what)){OSNumber *n=OSDynamicCast(OSNumber,d->getObject("intensity"));on=!n||(int32_t)n->unsigned32BitValue()>0;}
  int32_t given=(int32_t)time->unsigned32BitValue();uint32_t ms=given<1?1U:(uint32_t)given;
  if(ms>(on?(uint32_t)VIB_ON_MAX:(uint32_t)VIB_OFF_MAX))ms=on?VIB_ON_MAX:VIB_OFF_MAX;
  vibSegment[vibCount].on=on;vibSegment[vibCount].ms=ms;++vibCount;total+=ms;any=any||on;
 }
 ++vibRequests;vibLastCount=vibCount;vibLastMs=total;
 if(any){
  vibRepeat=dictionary->getObject("repeat")==kOSBooleanTrue&&total>=20U;
  if(!vibRepeat&&ledPolicy>=2&&ios6leo_display_is_dark())ledAsked=true;
  vibPid=proc_selfpid();vibAt=0;vibSteady=0;vibLimit=nowNs()+(uint64_t)(vibRepeat?VIB_REPEAT_MAX:VIB_TOTAL_MAX)*1000000ULL;
  if(vibAllowed){vibActive=true;stepLocked();}
 }
 IOLockUnlock(vibLock);
 if(vibRequests<=8U)IOLog("leo-vib: request %u parts, %u ms, repeat=%u\n",(unsigned)vibLastCount,(unsigned)total,(unsigned)vibRepeat);
 return kIOReturnSuccess;
}

/* ---- light ---- */
enum{LED_OFF,LED_GREEN,LED_AMBER,LED_BLINK,LED_NONE=255};
static unsigned ledApplied=LED_NONE,ledWant=LED_NONE,ledManual=LED_NONE;
static uint64_t ledRetryNs,ledManualUntil,ledInputNs,ledAskedNs;
static uint32_t ledCable,ledInputs,ledWrites,ledErrors,ledWaits,ledFullCount;static int ledLastResult;
static bool ledFull,ledDark,ledWaiting,ledSure,ledPending,ledStarted;
/* After each gauge reading (every 30 s). */
void ios6leo_alerts_gauge(bool valid,uint32_t mv,int32_t ma){
 if(!valid)return;
 if(!ledCable||mv<4100U){ledFull=false;ledFullCount=0;return;}
 if(mv>=4110U&&ma>=0&&ma<=50){if(ledFullCount<3U)++ledFullCount;}else ledFullCount=0;
 if(ledFullCount>=3U)ledFull=true;
}
/* Once a second from the battery work loop; no timer of its own. */
void ios6leo_alerts_tick(bool cableKnown,uint32_t cableRaw){
 motorCheck();
 if(ledPolicy<=0&&ledManual==LED_NONE&&ledApplied==LED_NONE)return;
 uint64_t now=nowNs();uint32_t cable=cableKnown&&cableRaw!=0xffffffffU&&cableRaw?1U:0U,inputs=ios6leo_input_count();
 bool dark=ios6leo_display_is_dark()!=0;
 if(!ledStarted){ledStarted=true;ledCable=cable;ledInputs=inputs;ledInputNs=now;}
 if(cable!=ledCable){ledCable=cable;ledFull=false;ledFullCount=0;}
 if(inputs!=ledInputs){ledInputs=inputs;ledInputNs=now;if(!ledSure)ledWaiting=false;}
 if(ledAsked){ledAsked=false;if(now-ledInputNs>=3000000000ULL&&!ledWaiting){ledWaiting=true;ledSure=false;ledAskedNs=now;}}
 if(ledTold){ledTold=false;if(!ledWaiting)ledAskedNs=now;ledWaiting=ledSure=true;}
 if(!dark)ledWaiting=ledPending=false;
 if(ledWaiting&&now-ledAskedNs>=1900000000ULL){ledWaiting=false;ledPending=true;}
 ledDark=dark;
 unsigned want=ledPolicy<=0?LED_OFF:dark&&ledPending&&ledPolicy>=2?LED_BLINK:!ledCable?LED_OFF:ledFull?LED_GREEN:LED_AMBER;
 if(ledManual!=LED_NONE){if(now<ledManualUntil)want=ledManual;else ledManual=LED_NONE;}
 ledWant=want;
 if(want==ledApplied||now<ledRetryNs)return;
 int r=ios6leo_hardware_led(want);ledLastResult=r;
 if(!r){ledApplied=want;++ledWrites;}
 else if(r==-7)++ledWaits;                                  /* bus in use or finger down: nothing was sent */
 else{++ledErrors;ledApplied=LED_NONE;ledRetryNs=now+60000000000ULL;}   /* leave the bus alone for a minute */
}

/* ---- debug monitor ---- */
extern "C" void ios6leo_vib_command(int ms,char *out,unsigned cap){
 int started=-1;
 if(ms>=0&&motorReady()){
  if(ms>VIB_TEST_MAX)ms=VIB_TEST_MAX;
  IOLockLock(vibLock);stopLocked();
  if(ms){vibSegment[0].on=true;vibSegment[0].ms=(uint32_t)ms;vibCount=1;vibRepeat=false;vibPid=0;vibAt=0;vibSteady=0;
   vibLimit=nowNs()+2000000000ULL;vibActive=true;stepLocked();}
  started=ms;IOLockUnlock(vibLock);
 }
 const volatile uint32_t *r=motorRegs;
 snprintf(out,cap,"vib %d ms: ready=%u out=%u oe=%u pin=%u requests=%u stops=%u last=%u parts %u ms forced-off=%u bad=%u\n",started,
  r?1U:0U,r?(unsigned)(r[MOTOR_OUT]>>5)&1U:0U,r?(unsigned)(r[MOTOR_OE]>>5)&1U:0U,r?(unsigned)(r[MOTOR_IN]>>5)&1U:0U,
  (unsigned)vibRequests,(unsigned)vibStops,(unsigned)vibLastCount,(unsigned)vibLastMs,(unsigned)vibForced,(unsigned)vibBad);
}
/* mode 0..3 = off green amber blink for 30 s, 254 = back to automatic, 255 = only report */
extern "C" void ios6leo_led_command(unsigned mode,char *out,unsigned cap){
 static const char *const names[4]={"off","green","amber","blink"};
 if(mode<4U){ledManualUntil=nowNs()+30000000000ULL;OSMemoryBarrier();ledManual=mode;}
 else if(mode==254U)ledManual=LED_NONE;
 snprintf(out,cap,"led policy=%d want=%s shown=%s manual=%s cable=%u full=%u (%u/3) dark=%u notification=%u reports=%u writes=%u waits=%u errors=%u last=%d\n",
  ledPolicy,ledWant<4U?names[ledWant]:"-",ledApplied<4U?names[ledApplied]:"-",ledManual<4U?names[ledManual]:"-",(unsigned)ledCable,
  (unsigned)ledFull,(unsigned)ledFullCount,(unsigned)ledDark,(unsigned)ledPending,(unsigned)ledReports,(unsigned)ledWrites,(unsigned)ledWaits,(unsigned)ledErrors,ledLastResult);
}

void ios6leo_register_alerts(IOService *platform)
{
 int vib=0;(void)PE_parse_boot_argn("leo_vib",&vib,sizeof(vib));
 (void)PE_parse_boot_argn("leo_led",&ledPolicy,sizeof(ledPolicy));
 vibStepCall=thread_call_allocate(vibStep,0);vibGuardCall=thread_call_allocate(vibGuard,0);
 IOLock *lock=IOLockAlloc();
 if(!vibStepCall||!vibGuardCall||!lock){IOLog("leo-vib: no memory\n");return;}
 vibLock=lock;
 vibAllowed=vib>0;
 if((!vibAllowed&&ledPolicy<2)||!platform)return;
 if(vibAllowed&&!motorReady()){IOLog("leo-vib: GPIO not mapped\n");return;}
 IOS6LeoVibrator *s=new IOS6LeoVibrator;
 if(s&&s->init()){
  s->setName("vibrator");
  if(ledPolicy>=2){
   int view=1;(void)PE_parse_boot_argn("leo_lockview",&view,sizeof(view));
   s->setProperty("LeoNotify",view?kOSBooleanTrue:kOSBooleanFalse);
  }
  if(s->attach(platform)){s->registerService();IOLog("leo-vib: service \"vibrator\" published, motor %s\n",vibAllowed?"on GPIO 100":"off");}
 }
 if(s)s->release();
}
#endif
