/* PC test: the real motor code cut out of the patched IOS6LeoAlerts.cpp (motor.inc) with IOS6LeoVibStart.h, on a virtual clock. */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
typedef int boolean_t;typedef uint64_t AbsoluteTime;typedef void *thread_call_param_t;typedef void *proc_t;
#define FALSE 0
struct Call{void (*f)(void *,void *);uint64_t at;};typedef Call *thread_call_t;
struct IOLock{int held;};
static uint64_t now_;static int bad;static uint32_t regs[1024];
#define CHECK(x) do{if(!(x)){++bad;if(bad<20)printf("FAILED line %d at %llu ms: %s\n",__LINE__,(unsigned long long)(now_/1000000),#x);}}while(0)
static uint64_t mach_absolute_time(void){return now_;}
static void absolutetime_to_nanoseconds(uint64_t t,uint64_t *n){*n=t;}
static boolean_t ml_set_interrupts_enabled(boolean_t){return 1;}
static void OSMemoryBarrier(void){}
enum{kMillisecondScale=1000000};
static void clock_interval_to_deadline(uint32_t n,uint32_t scale,AbsoluteTime *d){*d=now_+(uint64_t)n*scale;}
static void thread_call_enter_delayed(thread_call_t c,AbsoluteTime d){c->at=d;}
static void thread_call_cancel(thread_call_t c){c->at=0;}
static void IOLockLock(IOLock *l){CHECK(!l->held);l->held=1;}
static void IOLockUnlock(IOLock *l){CHECK(l->held);l->held=0;}
static bool IOLockTryLock(IOLock *l){if(l->held)return false;l->held=1;return true;}
static proc_t proc_find(int){return (void *)1;}static void proc_rele(proc_t){}
extern "C" int ios6leo_display_is_dark(void){return 0;}
static uint32_t pictures_;static char log_[300];
extern "C" void ios6leo_fps_stats(uint32_t *o){memset(o,0,64);o[1]=pictures_;}
#define IOLog(...) snprintf(log_,sizeof(log_),__VA_ARGS__)
#include "motor.inc"
#include "IOS6LeoVibStart.h"

static bool on(void){return regs[MOTOR_OUT]&MOTOR_BIT;}
static Call step,guard;static IOLock lock_;
static std::vector<unsigned> pulses;static uint64_t onAt,firstAt,second;static bool was;
static void run(uint64_t ms){                                /* timers on the 1024 Hz tick; alerts_tick once a second */
 const uint64_t end=now_+ms*1000000ULL;
 while(now_<end){
  now_+=976562;
  for(Call *c:{&step,&guard})if(c->at&&c->at<=now_){c->at=0;c->f(0,0);}
  if(now_>=second){second=now_+1000000000ULL;motorCheck();vibStartTick();}
  if(on()!=was){was=on();if(was){onAt=now_;if(pulses.empty())firstAt=now_;}else pulses.push_back((unsigned)((now_-onAt)/1000000));}
 }
}
static void reset(int arg){                                   /* a start of the phone */
 now_=5000000000ULL;second=0;step.at=guard.at=0;motorOn=false;regs[MOTOR_OUT]&=~(uint32_t)MOTOR_BIT;vibBoot=vibAllowed=true;vibActive=vibRepeat=false;
 vibPulses=vibRequests=vibForced=0;pictures_=0;vibStart=arg;vsState=vsTicks=vsPulses=0;vsAt=0;pulses.clear();was=false;log_[0]=0;firstAt=0;lock_.held=0;
}
static void ios(void){                                        /* ConnectedToPower as setProperties starts it */
 IOLockLock(vibLock);++vibRequests;if(vibAllowed)stopLocked();
 vibSegment[0].on=true;vibSegment[0].ms=400;vibSegment[1].on=false;vibSegment[1].ms=100;vibCount=2;vibRepeat=true;vibPid=7;vibAt=0;vibSteady=0;
 vibLimit=nowNs()+300000000000ULL;if(vibAllowed){vibActive=true;stepLocked();}IOLockUnlock(vibLock);
}
static void iosStop(void){IOLockLock(vibLock);if(vibAllowed)stopLocked();IOLockUnlock(vibLock);}
static bool two(void){return pulses.size()==2&&pulses[0]>=398&&pulses[0]<=402&&pulses[1]>=398&&pulses[1]<=402;}
static void untilOn(void){while(!on()&&now_<20000000000ULL)run(1);CHECK(on());}

int main(){
 motorRegs=regs;step.f=vibStep;guard.f=vibGuard;vibStepCall=&step;vibGuardCall=&guard;vibLock=&lock_;
 for(unsigned i=0;i<1024;i++)regs[i]=0x5a5a5a5aU&~(uint32_t)MOTOR_BIT;
 for(unsigned shift=0;shift<1000;shift+=50){                  /* every position of the tick */
  /* no cable: two pulses, 1 to 2 s after picture 5, never again */
  reset(1);run(100000+shift);CHECK(pulses.empty());pictures_=4;run(3500);CHECK(pulses.empty()&&!vsTicks);
  pictures_=5;uint64_t five=now_;run(5000);CHECK(two()&&vsState==VS_HERE&&strstr(log_,"from the kernel"));
  CHECK(firstAt>=five+950000000ULL&&firstAt<=five+2050000000ULL);pictures_=900;run(60000);CHECK(two()&&!on());
  /* cable: iOS asks just before picture 5 and stops after 1 s; nothing is added */
  reset(1);run(100000+shift);pictures_=4;run(3500);ios();run(5);pictures_=5;run(990);iosStop();run(20000);
  CHECK(two()&&vsState==VS_IOS&&strstr(log_,"iOS has"));
  /* argument absent: nothing at all */
  reset(0);run(100000+shift);pictures_=50;run(20000);CHECK(pulses.empty()&&!log_[0]&&!strcmp(vibStartText(),"unused"));
 }
 /* the switch is off: quiet, also after it comes on */
 reset(1);run(1000);vibAllowed=false;pictures_=9;run(5000);CHECK(pulses.empty()&&vsState==VS_OFF);vibAllowed=true;run(9000);CHECK(pulses.empty());
 /* a request of iOS lands on ours: replaces it, ends by its own stop */
 reset(1);run(1000);pictures_=5;untilOn();run(200);ios();run(990);iosStop();run(9000);CHECK(!on()&&!vibActive);
 /* iOS says stop in the middle of ours: off at once, not repeated */
 reset(1);run(1000);pictures_=5;untilOn();run(100);iosStop();run(9000);CHECK(pulses.size()==1&&!on());
 /* lock busy: the tick does not wait, it comes a second later */
 reset(1);run(1000);pictures_=5;lock_.held=1;run(5000);CHECK(pulses.empty());lock_.held=0;run(5000);CHECK(two());
 /* no motor at this start */
 reset(1);vibBoot=vibAllowed=false;pictures_=9;run(5000);CHECK(pulses.empty()&&!vsState);
 for(unsigned i=0;i<1024;i++)CHECK(regs[i]==(0x5a5a5a5aU&~(uint32_t)MOTOR_BIT));
 if(bad)printf("%d FAILED\n",bad);else printf("start vibration test: OK\n");
 return bad!=0;
}
