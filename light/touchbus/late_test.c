/* PC test of the real leo_touch_transport.c. Model: 90 us a byte; the thread is stopped now and then for 0.05 to 0.6 ms, but not while
 * interrupts are off. A LAST word that comes while a byte is on the wire ends the read after it. One that comes after the panel got its
 * ACK cannot make a STOP: the panel holds SDA low (next bit 0) and the bus stays busy, or (next bit 1) one more byte follows.
 * This behaviour of controller and panel is an ASSUMPTION. The test proves the logic and the times, not the phone. */
#include <stdio.h>
#include <string.h>
#include "leo_touch_transport.c"
#define US 1000ULL
static uint64_t T=1000000000ULL,offAt,longestOff;
static int off,bad,pauses=1,muted;static unsigned seed=1,stuckCount,extraCount,late;
#define OK(x) do{if(!(x)){bad=1;printf("  WRONG line %d: %s\n",__LINE__,#x);}}while(0)
static unsigned rnd(void){seed=seed*1103515245u+12345u;return seed>>16&32767u;}
static struct{int on,reading,stuck,full,shift,last,lastSeen,sent,addr,cmds;uint64_t done;uint8_t buf;}b;
static uint8_t reply(int k){static const uint8_t p[9]={0x5a,0x12,0x34,0x56,0,0,0,0,3};return b.addr==0x15?(k<9?p[k]:0):(uint8_t)(0x40+k);}
static int nextBit=0,ignored; /* the bit after the last wanted byte; every third late word is ignored */
static void run(void)
{
 for(;;){
  if(!b.on||!b.reading||b.stuck)return;
  if(b.shift==2){                       /* a byte waits in the shift register, SCL held */
   if(b.full)return;
   b.buf=reply(b.sent++);b.full=1;b.shift=1;b.done=T+90*US;continue;
  }
  if(T<b.done)return;
  if(b.last){ if(b.full){return;} b.buf=reply(b.sent++);b.full=1;b.on=0;b.last=0;return; }
  b.shift=2;                            /* ACK given */
 }
}
static void pause(void){if(pauses&&!off&&!muted&&rnd()%400==0){T+=(50+rnd()%550)*US;}}
static uint32_t rdr(void *c,uint32_t r,uint32_t o)
{
 (void)c;T+=300;pause();run();
 if(r==LEO_TOUCH_GPIO1)return o==0x858?0:0;
 if(r!=LEO_TOUCH_I2C)return 0;
 if(o==8)return b.stuck?0x2100u|(b.full?2u:0):(b.on?0x300u|(b.reading?0x1800u:0):0)|(b.full?2u:0);
 if(o==0x10)return b.stuck?0x100u:0x300u;
 if(o==0xc){uint8_t v=b.buf;b.full=0;run();return v;}
 return 0;
}
static void wrr(void *c,uint32_t r,uint32_t o,uint32_t v)
{
 (void)c;T+=300;pause();if(r!=LEO_TOUCH_I2C||o)return;run();
 if(b.stuck)return;
 if((v&0x300)==0x300){memset(&b,0,sizeof b);return;}
 if(v&0x100){OK(!b.full);memset(&b,0,sizeof b);b.on=1;b.reading=v&1;b.addr=v>>1&0x7f;b.shift=1;b.done=T+180*US;return;}
 if(b.reading){
  if(!(v&0x200))return;
  if(b.shift==2){                       /* too late: the ACK is out */
   late++;
   if(nextBit==0&&!ignored){b.stuck=1;stuckCount++;if(!b.full){b.buf=reply(b.sent++);b.full=1;}else {b.lastSeen=1;}return;}
   if(ignored){extraCount++;return;}
   extraCount++;b.last=0;b.on=1;
   return;
  }
  b.last=1;return;
 }
 T+=90*US;if(v&0x200)memset(&b,0,sizeof b);
}
static uint32_t rdStuck(void *c,uint32_t r,uint32_t o)
{ /* the byte behind the full buffer still comes when the buffer is read */
 uint32_t v=rdr(c,r,o);
 if(r==LEO_TOUCH_I2C&&o==0xc&&b.stuck&&b.lastSeen){b.lastSeen=0;b.buf=reply(b.sent++);b.full=1;}
 return v;
}
static uint64_t now(void *c){(void)c;T+=600;return T;} /* a look then costs 0.9 us: the read takes 1 ms as measured on the phone */
static int wait_us(void *c,uint32_t us){(void)c;if(us>1000)OK(!off);T+=us*US;run();return 1;}
static uint32_t guard(void *c,uint32_t on,uint32_t before)
{(void)c;if(on){OK(!off);off=1;offAt=T;return 1;}OK(off&&before==1);off=0;if(T-offAt>longestOff)longestOff=T-offAt;pause();return 0;}
static unsigned clears;static int clearFails;
static int clearBus(void *c){(void)c;clears++;T+=2000*US;if(clearFails)return LEO_TOUCH_TIMEOUT;memset(&b,0,sizeof b);return LEO_TOUCH_OK;}
static LeoTouchState s;
static void fresh(uint32_t tight)
{
 LeoTouchIO io={0,rdStuck,wrr,now,wait_us,4096,clearBus,guard};
 memset(&s,0,sizeof s);memset(&b,0,sizeof b);s.io=io;s.ready=1;s.tight=tight;clears=stuckCount=extraCount=late=0;off=0;longestOff=0;seed=1;clearFails=0;ignored=0;T+=1000000000ULL;
}
static int many(const char *what,uint32_t tight,int bit,int ign)
{
 LeoTouchReport r;int good=0,wrong=0;uint64_t longest=0;
 fresh(tight);nextBit=bit;ignored=ign;
 for(int i=0;i<20000;i++){
  uint64_t t=T;int p=leo_touch_transport_poll(&s,&r);
  if(p==1){good++;if(r.raw[0]!=0x5a||r.raw[8]!=3||r.raw[3]!=0x56)wrong++;}
  if(T-t>longest)longest=T-t;
  T+=8000*US;
 }
 printf(" %-34s good %5d of 20000, late words %4u, stuck %4u, clears %4u, extra bytes %4u, longest read %5u us, interrupts off at most %u us, longest gap %u us\n",
  what,good,late,stuckCount,clears,(unsigned)s.extra_bytes,(unsigned)(longest/US),(unsigned)(longestOff/US),(unsigned)s.gap_us);
 OK(!wrong);return good;
}
int main(void)
{
 pauses=0;OK(many("no pauses, as before",0,0,0)==20000);OK(!longestOff&&!clears);
 OK(many("no pauses, tight",1,0,0)==20000);OK(!clears&&!s.extra_bytes&&longestOff<130*US);
 pauses=1;int g=many("pauses, as before",0,0,0);OK(g<20000&&stuckCount>0&&clears>0);OK(s.fault_gap>=50);
 OK(many("pauses, tight",1,0,0)==20000);OK(!stuckCount&&!clears&&longestOff<130*US);
 /* a late word all the same: the packet is kept, the bus is cleared at once */
 fresh(1);b.stuck=0;LeoTouchReport r;pauses=0;
 { /* tight code, but the model calls the ACK early: byte time 0 after the second-last */
  s.io.guard=0;pauses=1;int lost=0;for(int i=0;i<20000;i++){if(leo_touch_transport_poll(&s,&r)!=1)lost++;T+=8000*US;}
  printf(" tight without the interrupt lock:   lost %d of 20000, stuck %u, clears %u, first=%08x got=%u gap=%uus\n",lost,stuckCount,clears,(unsigned)s.fault_first,(unsigned)s.fault_got,(unsigned)s.fault_gap);
  OK(stuckCount>0&&clears==stuckCount&&lost<=20&& /* a second fault within 0.1 s waits for its clear */ s.fault_got==9);
 }
 /* the clear does not help: no endless work, no packet invented */
 fresh(1);b.on=1;b.stuck=1;clearFails=1;pauses=0;uint64_t t=T,busy=0;while(T-t<10000000000ULL){uint64_t a=T;OK(leo_touch_transport_poll(&s,&r)!=1);busy+=T-a;T+=20000*US;}
 printf(" bus dead for 10 s: %u clears, busy %u ms\n",clears,(unsigned)(busy/1000000ULL));
 /* two-byte reads and the other chips, both ways */
 for(uint32_t tight=0;tight<2;tight++){uint8_t d[10];fresh(tight);pauses=0;b.on=0;T+=5000*US;
  OK(leo_touch_sensor_read(&s,0x83,d,3,0)==0&&d[0]==0x40&&d[2]==0x42);T+=5000*US;
  OK(leo_touch_aux_read(&s,0x26,8,d,10)==0&&d[9]==0x49);
  OK(!clears&&s.extra_bytes==0);}
 puts(bad?"FAILED":"PC TEST OK");return bad;
}
