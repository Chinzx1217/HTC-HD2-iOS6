/* kern.leokeyvib: the motor for a key of the on-screen keyboard. Part of IOS6LeoAlerts.cpp, uses its motor and its lock.
 * Off (level 0) unless the page asks. A tap never waits and is never kept for later: while anything vibrates (a call, also in the
 * pauses of its pattern, a message, the key before) it is dropped. A vibration that iOS asks for replaces a running pulse at once.
 * The lengths are a guess to be tuned by hand: `keyvib ms N`. */
#include "leo_keyvib.h"
enum{KV_MIN=5,KV_MAX=80,KV_REST=25};                          /* ms; the motor rests that long between two pulses */
static uint32_t kvMs[LEO_KEYVIB_LEVELS]={0,20,30,45};
static volatile unsigned kvLevel;static uint64_t kvNext;static uint32_t kvTaps,kvPulses,kvSkipped;

static void kvTap(void)
{
 const unsigned level=kvLevel;
 if(!level||level>=LEO_KEYVIB_LEVELS||!vibBoot)return;
 ++kvTaps;
 if(!vibAllowed||ios6leo_display_is_dark()||!IOLockTryLock(vibLock)){++kvSkipped;return;}
 const uint64_t now=nowNs();
 if(vibAllowed&&!vibActive&&now>=kvNext){
  const uint32_t ms=kvMs[level];
  vibSegment[0].on=true;vibSegment[0].ms=ms;vibCount=1;vibRepeat=false;vibPid=0;vibAt=0;vibSteady=0;
  vibLimit=now+1000000000ULL;kvNext=now+(uint64_t)(ms+KV_REST)*1000000ULL;vibActive=true;stepLocked();++kvPulses;
 }else ++kvSkipped;
 IOLockUnlock(vibLock);
}
/* who may do what is checked in kern_exec.c */
extern "C" int ios6leo_keyvib_set(unsigned key,unsigned value)
{
 if(key==LEO_KEYVIB_TAP&&!value){kvTap();return 0;}
 if(key!=LEO_KEYVIB_LEVEL||value>=LEO_KEYVIB_LEVELS||!vibBoot)return -1;
 kvLevel=value;return 0;
}
extern "C" unsigned ios6leo_keyvib_level(void){return kvLevel;}
extern "C" void ios6leo_keyvib_state(struct leo_keyvib_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_KEYVIB_VERSION;s->have=vibBoot?1U:0U;s->level=kvLevel;s->ready=vibAllowed?1U:0U;
 for(unsigned i=0;i<LEO_KEYVIB_LEVELS;i++)s->ms[i]=kvMs[i];
 s->taps=kvTaps;s->pulses=kvPulses;s->skipped=kvSkipped;
}
/* serial. what: 0 state, 1 level = value, 2 one tap, 3 length of the present level = value */
extern "C" void ios6leo_keyvib_command(unsigned what,unsigned value,char *out,unsigned cap)
{
 int r=0;
 if(what==1U)r=ios6leo_keyvib_set(LEO_KEYVIB_LEVEL,value);
 else if(what==2U)kvTap();
 else if(what==3U){if(kvLevel&&value>=KV_MIN&&value<=KV_MAX)kvMs[kvLevel]=value;else r=-1;}
 snprintf(out,cap,"keyvib%s level=%u ms=%u,%u,%u have=%u ready=%u taps=%u pulses=%u skipped=%u\n",r?" REFUSED":"",(unsigned)kvLevel,
  (unsigned)kvMs[1],(unsigned)kvMs[2],(unsigned)kvMs[3],vibBoot?1U:0U,vibAllowed?1U:0U,(unsigned)kvTaps,(unsigned)kvPulses,(unsigned)kvSkipped);
}
