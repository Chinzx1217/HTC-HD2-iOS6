#ifndef IOS6_LEO_KEYLIGHT_H
#define IOS6_LEO_KEYLIGHT_H
/* Light of the five keys below the screen. Included once, by IOS6LeoAlerts.cpp (nowNs, ledBoot, ledPolicy).
 *
 * One pin for all five: HTCLEO_GPIO_KP_LED = GPIO 48, high = on (board-htcleo.h, board-htcleo-keypad.c:
 * gpio_direction_output(48, 0), then gpio_set_value; no pin multiplexer call). OUT_2 / OE_2 / IN_2 are GPIO1
 * +0x804 / +0x824 / +0x854 for GPIO 43..67, bit 5 (gpio_hw.h). Bluetooth changes other bits of the first two,
 * so only masked updates with interrupts off, as there.
 *
 * On when the screen comes on or a key other than volume is pressed, off after the time-out, always off with the
 * screen. The hooks only leave a note and start one thread call; all work is done there, under one lock.
 * No effect running: one timer, for the end of the time-out, and none with the screen off.
 *
 * The pin has no brightness. An effect switches it in periods of TICKS timer ticks (about 100 a second), LEVELS steps.
 * A missed notification breathes at most LEO_KEYS_BREATHS times, one every 12 s or more; then nothing runs any more.
 *
 * leo_keylight=0: nothing here runs and the pin is not touched. Absent or 1: the defaults of leo_keys.h. */
#include <libkern/OSAtomic.h>
#include "leo_keys.h"
enum{KL_OUT=0x804/4,KL_OE=0x824/4,KL_IN=0x854/4,KL_BIT=1U<<(48-43)};
enum{KL_TICKS=10,KL_LEVELS=2*KL_TICKS,KL_TICK_NS=976563};
enum{KL_BLINK=120,KL_DIP=100,KL_DIP_AFTER=600,KL_GAP=12000};                                  /* ms */
enum{KL_SCREEN=1,KL_KEY=2,KL_CHANGED=4,KL_NOTICE=8,KL_PLAY=16};                              /* notes */
enum{KL_STILL,KL_FADE_IN,KL_FADE_OUT,KL_BREATHE,KL_BLINKS,KL_DIPS,KL_DIPS_LATER};
static const uint32_t klLow[8]={0,0,5,0,0,0,1000,0},klHigh[8]={0,1,60,LEO_ANIM_END-1,2000,2000,8000,1};
static const uint32_t klDefault[8]={0,1,LEO_KEYS_D_TIMEOUT,LEO_ANIM_NONE,LEO_KEYS_D_FADE_IN,LEO_KEYS_D_FADE_OUT,LEO_KEYS_D_BREATH,0};
static uint32_t klValue[8];
static volatile uint32_t *klRegs;static IOLock *klLock;static thread_call_t klCall;
static volatile bool klReady,klScreen;static volatile UInt32 klNotes;
static bool klShow;static uint64_t klUntil;                       /* the light should be on, and how long */
static unsigned klEffect;static uint64_t klStart;                 /* effect and its first moment */
static unsigned klPlay,klPlayEffect;static uint64_t klPlayAt;     /* preview: 1 dark, 2 the effect, 3 its end */
static unsigned klBreaths;static uint64_t klBreathAt;             /* missed notification: breaths left, start of this one */
static unsigned klOffTicks;static uint64_t klEdge;static bool klHalf;
static uint32_t klFoundOut,klFoundOe,klCalls,klSwitches,klNotices;

static void klPin(bool on)
{
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint32_t v=klRegs[KL_OUT],want=on?v|KL_BIT:v&~(uint32_t)KL_BIT;
 if(want!=v){klRegs[KL_OUT]=want;__asm__ __volatile__("dsb sy":::"memory");++klSwitches;}
 ml_set_interrupts_enabled(enabled);
}
/* The timer looks for work 1024 times a second: ask a little before the wanted tick. */
static void klIn(uint64_t ns)
{
 AbsoluteTime deadline;if(ns>60000000000ULL)ns=60000000000ULL;
 clock_interval_to_deadline((uint32_t)(ns/1000ULL)+1U,kMicrosecondScale,&deadline);thread_call_enter_delayed(klCall,deadline);
}
static void klTicks(unsigned n){klIn((uint64_t)n*KL_TICK_NS-400000ULL);}
static void klNote(unsigned note){OSBitOrAtomic(note,&klNotes);thread_call_enter(klCall);}

/* The eye sees a square: x 0..1000 to 0..KL_LEVELS, only 0 is dark. */
static unsigned klCurve(uint32_t x){if(x>1000U)x=1000U;return x?(x*x/1000U*KL_LEVELS+999U)/1000U:0U;}
/* Brightness of an effect after ms. *next: 0 = it changes all the time, else ms until the next change. *done: over, light still on */
static unsigned klShape(unsigned effect,uint32_t ms,uint32_t *next,bool *done)
{
 *next=0;*done=false;
 switch(effect){
 case KL_FADE_IN:if(ms>=klValue[LEO_KEYS_FADE_IN])break;return klCurve(1U+ms*999U/klValue[LEO_KEYS_FADE_IN]);
 case KL_FADE_OUT:if(ms>=klValue[LEO_KEYS_FADE_OUT]){*done=true;return 0;}return klCurve(1000U-ms*999U/klValue[LEO_KEYS_FADE_OUT]);
 case KL_BREATHE:{uint32_t whole=klValue[LEO_KEYS_BREATH],at=ms%whole,half=whole/2U;return klCurve(at<half?at*1000U/half:(whole-at)*1000U/(whole-half));}
 case KL_BLINKS:if(ms>=4U*KL_BLINK)break;*next=KL_BLINK-ms%KL_BLINK;return ms/KL_BLINK&1U?0U:(unsigned)KL_LEVELS;
 case KL_DIPS:if(ms>=KL_DIP)break;*next=KL_DIP-ms;return 0;
 case KL_DIPS_LATER:if(ms<KL_DIP_AFTER){*next=KL_DIP_AFTER-ms;return KL_LEVELS;}if(ms>=KL_DIP_AFTER+KL_DIP)break;*next=KL_DIP_AFTER+KL_DIP-ms;return 0;
 }
 *done=true;return KL_LEVELS;
}
static unsigned klOnEffect(void)
{
 switch(klValue[LEO_KEYS_ANIM]){
 case LEO_ANIM_FADE:return klValue[LEO_KEYS_FADE_IN]?KL_FADE_IN:KL_STILL;
 case LEO_ANIM_BREATH:return KL_BREATHE;
 case LEO_ANIM_BLINK:return KL_BLINKS;
 }
 return KL_STILL;
}
static unsigned klOffEffect(void){return klValue[LEO_KEYS_ANIM]==LEO_ANIM_FADE&&klValue[LEO_KEYS_FADE_OUT]?KL_FADE_OUT:KL_STILL;}
static uint32_t klMs(uint64_t from,uint64_t now){return now>from?(uint32_t)((now-from)/1000000ULL):0U;}
static uint32_t klPlayMs(void)                                    /* length of the middle part */
{
 switch(klPlayEffect){
 case KL_FADE_IN:return klValue[LEO_KEYS_FADE_IN]+800U;
 case KL_BREATHE:return 2U*klValue[LEO_KEYS_BREATH];
 case KL_BLINKS:return 4U*KL_BLINK+800U;
 }
 return 1500U;
}
static void klStep(thread_call_param_t,thread_call_param_t)
{
 IOLockLock(klLock);
 uint64_t now=nowNs();uint32_t notes=OSBitAndAtomic(0,&klNotes);bool lit=klScreen;++klCalls;
 if(klHalf&&!notes){                                              /* second part of a period */
  if(now>=klEdge){klHalf=false;klPin(false);klTicks(klOffTicks);}
  else klIn(klEdge-now);
  IOLockUnlock(klLock);return;
 }
 klHalf=false;
 if(!klValue[LEO_KEYS_LIGHT]){klShow=false;klEffect=KL_STILL;klPlay=0;klBreaths=0;}
 else if(!lit){
  klShow=false;klEffect=KL_STILL;klPlay=0;
  if((notes&KL_NOTICE)&&klValue[LEO_KEYS_MISSED]){++klNotices;klBreaths=LEO_KEYS_BREATHS;klBreathAt=now;}
  if(!klValue[LEO_KEYS_MISSED])klBreaths=0;
 }else{
  klBreaths=0;
  if(notes&(KL_SCREEN|KL_KEY|KL_CHANGED)){
   uint32_t seconds=klValue[LEO_KEYS_TIMEOUT];
   klUntil=seconds==LEO_KEYS_SCREEN?~0ULL:now+(uint64_t)seconds*1000000000ULL;
   if(!klShow||(notes&KL_CHANGED)){klShow=true;klEffect=klOnEffect();klStart=now;}
   else if((notes&KL_KEY)&&klValue[LEO_KEYS_ANIM]==LEO_ANIM_FLASH){klEffect=KL_DIPS;klStart=now;}
  }
  if(klShow&&now>=klUntil){klShow=false;klEffect=klOffEffect();klStart=now;}
  if(notes&(KL_KEY|KL_CHANGED))klPlay=0;
  if(notes&KL_PLAY){klPlay=1;klPlayAt=now;}
 }
 /* what is seen now */
 uint64_t wait=klShow&&klUntil!=~0ULL?klUntil-now:~0ULL;          /* ns to the next thing to do */
 unsigned effect=klEffect,level=klShow?(unsigned)KL_LEVELS:0U;uint64_t start=klStart;bool moving=false,done=false;uint32_t next=0;
 if(klPlay){
  uint32_t part=klPlay==1U?300U:klPlay==2U?klPlayMs():(klPlayEffect==KL_FADE_OUT?klValue[LEO_KEYS_FADE_OUT]:0U)+400U,ms=klMs(klPlayAt,now);
  if(ms>=part){
   klPlayAt=now;ms=0;++klPlay;
   if(klPlay==2U){klPlayEffect=klValue[LEO_KEYS_ANIM]==LEO_ANIM_FLASH?KL_DIPS_LATER:klOnEffect();part=klPlayMs();}
   else if(klPlay==3U){klPlayEffect=klOffEffect();part=(klPlayEffect==KL_FADE_OUT?klValue[LEO_KEYS_FADE_OUT]:0U)+400U;}
   else{klPlay=0;if(klEffect!=KL_BREATHE)effect=klEffect=KL_STILL;}   /* as it was, without its beginning */
  }
  if(klPlay){
   effect=klPlay==1U?KL_STILL:klPlayEffect;start=klPlayAt;level=klPlay==2U?(unsigned)KL_LEVELS:0U;
   uint64_t left=(uint64_t)(part-ms)*1000000ULL;if(left<wait)wait=left;
  }
 }else if(klBreaths){
  uint32_t ms=klMs(klBreathAt,now),whole=klValue[LEO_KEYS_BREATH],gap=whole+4000U>KL_GAP?whole+4000U:(uint32_t)KL_GAP;
  if(ms>=whole&&klBreaths==1U)klBreaths=0;
  else{
   if(ms>=gap){--klBreaths;klBreathAt=now;ms=0;}
   if(ms<whole){effect=KL_BREATHE;start=klBreathAt;}
   else wait=(uint64_t)(gap-ms)*1000000ULL;
  }
 }
 if(effect!=KL_STILL){
  level=klShape(effect,klMs(start,now),&next,&done);
  if(done){if(!klPlay)klEffect=KL_STILL;}
  else if(!next)moving=true;
  else if((uint64_t)next*1000000ULL<wait)wait=(uint64_t)next*1000000ULL;
 }
 if(moving){
  static bool other;other=!other;
  unsigned on=(level+(other?1U:0U))/2U;                           /* half steps: every other period */
  if(on>=KL_TICKS||!on){klPin(on!=0);klTicks(KL_TICKS);}
  else{klPin(true);klHalf=true;klOffTicks=KL_TICKS-on;klEdge=now+(uint64_t)on*KL_TICK_NS-500000ULL;klTicks(on);}
 }else{
  klPin(level!=0);
  if(wait!=~0ULL)klIn(wait+500000ULL);
 }
 IOLockUnlock(klLock);
}

/* From the key timer, 25 to 50 times a second, no lock held: is the screen on, as iOS wants it and as the key left it? */
extern "C" void ios6leo_keylight_screen(int lit)
{
 bool on=lit!=0;
 if(!klReady||on==klScreen)return;
 klScreen=on;OSMemoryBarrier();klNote(KL_SCREEN);
}
/* A key other than volume went down. Under the HID lock: takes none, does not wait. */
extern "C" void ios6leo_keylight_key(void){if(klReady&&klScreen)klNote(KL_KEY);}
/* From ios6leo_alerts_tick: a notification was missed and the screen stayed off. */
static void ios6leo_keylight_notice(void){if(klReady&&!klScreen&&klValue[LEO_KEYS_MISSED])klNote(KL_NOTICE);}

extern "C" int ios6leo_keys_set(unsigned key,unsigned value)
{
 if(!klReady||!key||key>=LEO_KEYS_END)return -1;
 if(key==LEO_KEYS_PREVIEW){
  if(value!=1U||!klScreen||!klValue[LEO_KEYS_LIGHT])return -1;
  klNote(KL_PLAY);return 0;
 }
 if(key==LEO_KEYS_DEFAULTS){if(value!=1U)return -1;}
 else if((value<klLow[key]||value>klHigh[key])&&!(key==LEO_KEYS_TIMEOUT&&value==LEO_KEYS_SCREEN))return -1;
 bool changed=false;
 IOLockLock(klLock);
 for(unsigned i=1;i<8U;i++)if(key==i||key==LEO_KEYS_DEFAULTS){uint32_t v=key==i?value:klDefault[i];if(klValue[i]!=v){klValue[i]=v;changed=true;}}
 IOLockUnlock(klLock);
 if(changed)klNote(KL_CHANGED);
 return 0;
}
extern "C" void ios6leo_keys_state(struct leo_keys_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_KEYS_VERSION;
 for(unsigned i=1;i<8U;i++)s->defaults[i]=klDefault[i];
 if(!klReady)return;
 s->have=((1U<<LEO_KEYS_END)-2U)&~(ledBoot>=2?0U:1U<<LEO_KEYS_MISSED);
 if(ledBoot>=2&&ledPolicy<2)s->have|=LEO_KEYS_LED_OFF;
 s->light=klValue[1];s->timeout=klValue[2];s->anim=klValue[3];s->fade_in=klValue[4];s->fade_out=klValue[5];s->breath=klValue[6];s->missed=klValue[7];
 s->previewing=klPlay||(klNotes&KL_PLAY)?1U:0U;
}

/* serial: keylight [on|off|time N|screen|anim N|in MS|out MS|breath MS|missed 0,1|play|default|notice] */
static bool klWord(const char **p,const char *name)
{
 const char *s=*p;while(*name&&*s==*name){++s;++name;}
 if(*name||(*s&&*s!=' '))return false;
 while(*s==' ')++s;*p=s;return true;
}
extern "C" void ios6leo_keylight_command(const char *rest,char *out,unsigned cap)
{
 static const char *const anims[LEO_ANIM_END]={"none","fade","breathing","double blink","flash"};
 static const struct{const char *name;unsigned key,value;}words[]={{"on",1,1},{"off",1,0},{"screen",2,LEO_KEYS_SCREEN},{"play",8,1},{"default",9,1},
  {"time",2,~0U},{"anim",3,~0U},{"in",4,~0U},{"out",5,~0U},{"breath",6,~0U},{"missed",7,~0U}};
 while(*rest==' ')++rest;
 if(!klReady){snprintf(out,cap,"keylight: off by leo_keylight=0, or no memory; the pin was not touched\n");return;}
 int r=0;
 if(klWord(&rest,"notice")){if(klScreen||!klValue[LEO_KEYS_MISSED])r=-1;else ios6leo_keylight_notice();}
 else if(*rest){
  r=-1;
  for(unsigned i=0;i<sizeof(words)/sizeof(words[0]);i++)if(klWord(&rest,words[i].name)){
   uint32_t v=words[i].value;
   if(v==~0U){if(*rest<'0'||*rest>'9')break;v=0;while(*rest>='0'&&*rest<='9'&&v<100000U)v=v*10U+(uint32_t)(*rest++-'0');}
   r=ios6leo_keys_set(words[i].key,v);break;
  }
  if(!r)IOSleep(20);
 }
 uint32_t o=klRegs[KL_OUT],e=klRegs[KL_OE],in=klRegs[KL_IN];
 snprintf(out,cap,"%skeylight %s time=%u%s anim=%s in=%u out=%u breath=%u ms missed=%u\n screen=%u wanted=%u playing=%u breaths-left=%u pin out=%u oe=%u reads=%u (found out=%u oe=%u) calls=%u switches=%u notices=%u\n",
  r?"refused; [on|off|time 5..60|screen|anim 0..4|in|out|breath MS|missed 0,1|play|default|notice]\n":"",klValue[1]?"on":"off",(unsigned)klValue[2],klValue[2]==LEO_KEYS_SCREEN?" (with the screen)":" s",
  anims[klValue[3]],(unsigned)klValue[4],(unsigned)klValue[5],(unsigned)klValue[6],(unsigned)klValue[7],klScreen?1U:0U,klShow?1U:0U,klPlay,klBreaths,
  o&KL_BIT?1U:0U,e&KL_BIT?1U:0U,in&KL_BIT?1U:0U,(unsigned)klFoundOut,(unsigned)klFoundOe,(unsigned)klCalls,(unsigned)klSwitches,(unsigned)klNotices);
}
static void ios6leo_keylight_start(void)
{
 uint32_t allowed=1;(void)PE_parse_boot_argn("leo_keylight",&allowed,sizeof(allowed));
 if(!allowed||klReady)return;
 for(unsigned i=0;i<8U;i++)klValue[i]=klDefault[i];
 klLock=IOLockAlloc();klCall=thread_call_allocate(klStep,0);
 IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(0xa9000000U,4096,kIODirectionInOut);
 IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;                /* kept for good */
 if(!klLock||!klCall||!m||!m->getAddress()){IOLog("leo-keylight: no memory or GPIO map\n");return;}
 klRegs=(volatile uint32_t *)m->getAddress();
 klFoundOut=klRegs[KL_OUT]&KL_BIT?1U:0U;klFoundOe=klRegs[KL_OE]&KL_BIT?1U:0U;
 klPin(false);                                                 /* low first, then make it an output */
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 klRegs[KL_OE]|=KL_BIT;__asm__ __volatile__("dsb sy":::"memory");
 ml_set_interrupts_enabled(enabled);
 OSMemoryBarrier();klReady=true;
 IOLog("leo-keylight: ready, pin found out=%u oe=%u\n",(unsigned)klFoundOut,(unsigned)klFoundOe);
}
#endif
