#ifndef LEO_BOOT_OFF_H
#define LEO_BOOT_OFF_H
/* Power key alone held 5 s during the start, 10 s later = off (leo_boot_off=1).
 * Timing only. limit = seconds that hold now; what held at the press stays.
 * raw: bit 0 = GPIO94, bit 1 = key matrix; both are the same key. An input counts
 * only after it was seen released (3 samples), so a key still held from switching
 * on, or one that is stuck, does nothing. ticks: 32768 Hz, may wrap.
 * Result: 0 = not held, 1..5 = squares to show (the first at once, then one per
 * second), 6 = held long enough. */
enum { LEO_OFF_SECOND=32768, LEO_OFF_GAP=49152 };
struct leo_boot_off { unsigned int upCount[2],down,change,since,last,limit; };
static unsigned int leo_boot_off_step(struct leo_boot_off *s,unsigned int ticks,unsigned int raw,unsigned int limit)
{
 unsigned int i,now=0,held;
 for(i=0;i<2U;i++){
  if(!(raw&(1U<<i))){if(s->upCount[i]<3U)++s->upCount[i];}
  else if(s->upCount[i]>=3U)now=1;
  else s->upCount[i]=0;
 }
 if(now==s->down)s->change=0;
 else if(++s->change>=2U){s->down=now;s->change=0;s->since=ticks;s->limit=limit;} /* two samples agree: no bounce */
 /* Not looked for 1.5 s (asleep it is one second at most): a release may have been missed, count anew. */
 if((unsigned int)(ticks-s->last)>LEO_OFF_GAP)s->since=ticks;
 s->last=ticks;
 if(!s->down)return 0;
 held=(ticks-s->since)/LEO_OFF_SECOND;
 return held>=s->limit?6U:held<5U?held+1U:5U;
}
#endif
