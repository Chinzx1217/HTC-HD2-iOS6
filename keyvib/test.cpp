/* PC test: the real motor code cut out of the patched IOS6LeoAlerts.cpp (motor.inc) with IOS6LeoKeyVib.h, on a virtual clock. */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <vector>
typedef int boolean_t;typedef uint64_t AbsoluteTime;typedef void *thread_call_param_t;typedef void *proc_t;
#define FALSE 0
#define bzero(p,n) memset(p,0,n)
struct Call{void (*f)(void *,void *);uint64_t at;};typedef Call *thread_call_t;
struct IOLock{int held;};
static uint64_t now_;static bool dark_;static int bad;static uint32_t regs[1024];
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
extern "C" int ios6leo_display_is_dark(void){return dark_;}
#include "motor.inc"
#include "IOS6LeoKeyVib.h"

static bool on(void){return regs[MOTOR_OUT]&MOTOR_BIT;}
static Call step,guard;static IOLock lock_;
static void run(uint64_t ms){                                /* timers on the 1024 Hz tick, so never early */
 const uint64_t end=now_+ms*1000000ULL;
 while(now_<end){
  now_+=976562;
  for(Call *c:{&step,&guard})if(c->at&&c->at<=now_){c->at=0;c->f(0,0);}
 }
}
static uint64_t pulse(void){uint64_t n=0;while(on()&&n<200000){now_+=100000;for(Call *c:{&step,&guard})if(c->at&&c->at<=now_){c->at=0;c->f(0,0);}++n;}return n/10;}
static void ring(std::vector<std::pair<bool,uint32_t>> p,bool repeat){ /* the end of IOS6LeoVibrator::setProperties */
 IOLockLock(vibLock);if(vibAllowed)stopLocked();
 vibCount=0;for(auto &s:p){vibSegment[vibCount].on=s.first;vibSegment[vibCount++].ms=s.second;}
 vibRepeat=repeat;vibPid=7;vibAt=0;vibSteady=0;vibLimit=nowNs()+(uint64_t)(repeat?VIB_REPEAT_MAX:VIB_TOTAL_MAX)*1000000ULL;
 if(vibAllowed){vibActive=true;stepLocked();}
 IOLockUnlock(vibLock);
}
static void hush(void){IOLockLock(vibLock);stopLocked();IOLockUnlock(vibLock);}
static int level(unsigned n){return ios6leo_keyvib_set(LEO_KEYVIB_LEVEL,n);}
static int tap(void){return ios6leo_keyvib_set(LEO_KEYVIB_TAP,0);}

int main(){
 now_=5000000000ULL;motorRegs=regs;step.f=vibStep;guard.f=vibGuard;vibStepCall=&step;vibGuardCall=&guard;vibLock=&lock_;
 for(unsigned i=0;i<1024;i++)regs[i]=0x5a5a5a5aU&~(uint32_t)MOTOR_BIT;
 /* no motor at this start */
 CHECK(level(1)==-1);CHECK(tap()==0);CHECK(!on()&&!kvTaps);
 vibBoot=vibAllowed=true;
 /* off by default */
 CHECK(tap()==0);CHECK(!on()&&!kvTaps);
 CHECK(level(4)==-1&&level(~0U)==-1&&ios6leo_keyvib_set(0,0)==-1&&ios6leo_keyvib_set(3,0)==-1&&ios6leo_keyvib_set(2,1)==-1&&!kvLevel);
 /* lengths */
 for(unsigned n=1;n<4;n++){CHECK(!level(n));tap();CHECK(on());uint64_t ms=pulse();CHECK(ms>=kvMs[n]-1&&ms<=kvMs[n]+1);run(200);CHECK(!on());}
 /* a second key during a pulse: not longer, nothing afterwards */
 tap();run(20);tap();tap();run(27);CHECK(!on());run(500);CHECK(!on());
 /* very fast typing, 1000 keys with 5..120 ms between them: never on longer than one pulse, rest between, quiet 50 ms after the last */
 srand(3);uint64_t since=0,longest=0,rest=1000000000,offAt=0;bool was=false;unsigned starts=0;
 for(unsigned k=0;k<1000;k++){
  tap();
  for(unsigned t=5+rand()%116;t;t--){
   if(on()!=was){was=on();if(was){++starts;since=now_;if(offAt&&now_-offAt<rest)rest=now_-offAt;}else{offAt=now_;if(now_-since>longest)longest=now_-since;}}
   run(1);
  }
 }
 run(50);CHECK(!on());printf("fast typing: 1000 keys, %u pulses, longest %llu ms, shortest rest %llu ms\n",starts,(unsigned long long)longest/1000000,(unsigned long long)rest/1000000);
 CHECK(longest<=48000000&&rest>=20000000&&starts>400);
 /* dark, switch off, lock in use: nothing and no waiting */
 run(200);dark_=true;tap();CHECK(!on());dark_=false;vibAllowed=false;tap();CHECK(!on());vibAllowed=true;
 lock_.held=1;tap();CHECK(!on()&&lock_.held==1);lock_.held=0;
 /* a call rings: keys change nothing, neither while on nor in the pauses */
 std::vector<bool> a,b;
 for(int keys=0;keys<2;keys++){
  now_=100000000000ULL;step.at=guard.at=0;kvNext=0;hush();run(300);ring({{true,400},{false,300},{true,100},{false,1200}},true);
  for(int i=0;i<9000;i++){if(keys&&i%37==0)tap();run(1);(keys?b:a).push_back(on());}
  hush();run(300);CHECK(!on());
 }
 CHECK(a==b);
 /* a message arrives in the middle of a key pulse: its own full length */
 tap();run(10);ring({{true,400}},false);run(395);CHECK(on());run(10);CHECK(!on());
 /* key right after it works again; the page's switch ends a pulse */
 tap();CHECK(on());hush();CHECK(!on());run(300);
 for(unsigned i=0;i<1024;i++)CHECK(regs[i]==(0x5a5a5a5aU&~(uint32_t)MOTOR_BIT));  /* no other pin */
 char text[200];ios6leo_keyvib_command(3,81,text,200);CHECK(kvMs[3]==45&&strstr(text,"REFUSED"));ios6leo_keyvib_command(3,60,text,200);CHECK(kvMs[3]==60);
 leo_keyvib_state s;ios6leo_keyvib_state(&s);CHECK(s.version==1&&s.have&&s.ready&&s.level==3&&s.ms[3]==60&&s.taps==s.pulses+s.skipped&&sizeof s==64);
 printf("%s",text);printf(bad?"%d FAILED\n":"motor test: OK\n",bad);return bad!=0;
}
