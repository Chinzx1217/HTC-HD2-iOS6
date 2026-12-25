/* PC test: the real leo_touch_transport.c + leo_touch_bus_clear.h against a model of the bus with a chip that keeps a line low.
 * Built twice: -DOLD with the files as they are now (shows what stays dead), without it with the changed ones (must all pass).
 * The model is an ASSUMPTION about the chips and the controller. It proves the logic and the time limits, not the phone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_touch_transport.c"
#include "leo_touch_bus_clear.h"
#define MS 1000000ULL
#define S 1000000000ULL
#ifdef OLD
#define NEW 0
#else
#define NEW 1
#endif
static int bad;
#define OK(x) do{if(!(x)){bad=1;printf("  WRONG line %d: %s\n",__LINE__,#x);}}while(0)

static uint64_t T=S;
/* ---- the chip that holds a line */
enum{NONE,SENDER,PANEL,LOCKED,STRETCH,CTRL_MASTER,CTRL_READ,FULL};
static const char *const names[]={"nothing wrong","chip stopped in the middle of sending a byte","touch panel holds SDA until its power is off","SDA held for 20 s, whatever is done",
 "SCL held low for 5 s","controller still master","controller with an unread byte","WR_FULL for 5 s"};
static struct{int kind;uint8_t byte;int bit;int held;uint64_t until;} f;        /* SENDER: byte on the wire, bit 0..7, 8 = ack clock */
static int gpio;static uint32_t oe,out_;static int panelPower=1,panelReady=1;    /* panelReady: enable command taken */
static int scl(void){return !(gpio&&(oe&1))&&!(f.kind==STRETCH&&T<f.until);}
static int chip_sda(void)
{
 if(f.kind==SENDER)return f.bit>7?1:(f.byte>>(7-f.bit))&1;
 if(f.kind==PANEL)return 0;
 if(f.kind==LOCKED)return T>=f.until;
 return 1;
}
static int sda(void){return !(gpio&&(oe&2))&&chip_sda();}
static int wasScl=1,wasSda=1;
static void edges(void)
{
 int c=scl(),d=sda();
 if(f.kind==SENDER){
  if(c&&!wasScl&&f.bit==8)f.held=!d;                                             /* ack clock: SDA low = send the next byte */
  if(!c&&wasScl){if(f.bit==8){if(f.held)f.bit=0;else f.kind=NONE;}else f.bit++;}
  else if(c&&wasScl&&d!=wasSda)f.kind=NONE;                                      /* START or STOP */
  d=sda();
 }
 wasScl=c;wasSda=d;
}
/* ---- controller */
static struct{int active,reading,failed,stopping;unsigned at;uint8_t address,reply[10];unsigned written;} b;
static int preemptAt=-1,reads;static unsigned statusReads;static int nack;
static uint32_t status(void)
{
 uint32_t s=0;
 if(f.kind==CTRL_MASTER)return 0x300;
 if(f.kind==CTRL_READ)return 0x302;
 if(f.kind==FULL&&T<f.until)s|=1;
 if(!gpio&&(!scl()||!sda()))s|=0x100;
 if(gpio&&(!chip_sda()||(f.kind==STRETCH&&T<f.until)))s|=0x100;
 if(b.active)s|=0x300;
 if(b.failed)s|=0xc8;
 if(b.active&&b.reading&&!b.failed)s|=0x1802;
 return s;
}
static uint32_t rd_reg(void *c,uint32_t region,uint32_t off)
{
 (void)c;T+=300;edges();
 if(region==LEO_TOUCH_GPIO1){
  if(off==0x82c)return oe;
  if(off==0x80c)return out_;
  if(off==0x85c)return (uint32_t)(scl()|sda()<<1);
  if(off==0x858)return 1u<<14;                                                    /* line 92 low: a report waits */
  if(off==0x868)return panelPower?1u<<7:0;
  return 0;
 }
 if(region!=LEO_TOUCH_I2C)return 0;
 if(off==8){statusReads++;return status();}
 if(off==0x10)return (uint32_t)(scl()<<8|sda()<<9);
 if(off==0x0c){
  if(f.kind==CTRL_READ&&b.stopping){f.kind=NONE;b.stopping=0;return 0;}
  if(!b.reading)return 0;
  if((int)b.at==preemptAt){preemptAt=-1;T+=40*MS;}
  uint8_t v=b.reply[b.at++];
  if(b.stopping&&++b.stopping==3){memset(&b,0,sizeof b);reads++;}                 /* one byte after the STOP was asked */
  return v;
 }
 return 0;
}
static void wr_reg(void *c,uint32_t region,uint32_t off,uint32_t v)
{
 (void)c;T+=300;
 if(region==LEO_TOUCH_GPIO1){
  if(off==0x82c)oe=v;else if(off==0x80c)out_=v;
  else if(off==0x818){int on=(v>>7)&1;if(!on){panelReady=0;if(f.kind==PANEL)f.kind=NONE;}panelPower=on;}
  edges();return;
 }
 if(region!=LEO_TOUCH_I2C||off)return;
 if(v==0x2ff&&f.kind==CTRL_MASTER){f.kind=NONE;return;}
 if(v==0x200&&f.kind==CTRL_READ){b.stopping=1;return;}
 if(gpio)return;
 if((v&0x300)==0x300){memset(&b,0,sizeof b);return;}                              /* address and STOP */
 if(v&0x100){
  if(status()&0x100&&!b.active){OK(!"START on a busy bus");return;}
  memset(&b,0,sizeof b);b.active=1;b.address=(uint8_t)((v>>1)&0x7f);b.reading=(int)(v&1);
  if(nack==b.address||(b.address==0x15&&!panelPower)){b.failed=1;b.reading=0;}
  b.reply[0]=b.address==0x15?0x5a:0;
  if(b.address==0x15&&!panelReady)b.reply[0]=0x55;
  return;
 }
 if(b.reading){if(v==0x200)b.stopping=b.address==0x26?2:1;return;}     /* 0x26: one byte only */
 if(b.active){if(b.address==0x15&&b.written==0&&(v&0xff)==0xd0)panelReady=1;b.written++;T+=90000;if(v&0x200)memset(&b,0,sizeof b);}
}
static uint64_t now(void *c){(void)c;return T;}
static int noSleep(void);
static int wait_us(void *c,uint32_t us){(void)c;OK(noSleep());T+=us*1000ULL;edges();return 1;}
static int muxFails;
static int mux(void *c,uint32_t pin,uint32_t fn,uint32_t o,uint32_t drive){(void)c;(void)o;(void)drive;T+=50000;if(muxFails&&!fn)return -1;if(pin==96)gpio=!fn;edges();return 0;}
static LeoTouchState s;static unsigned clears;
#ifdef OLD
#define GUARD
#else
#define GUARD ,guard
static unsigned off,longestOff;static uint64_t offAt;
static uint32_t guard(void *c,uint32_t on,uint32_t before)
{(void)c;if(on){OK(!off);off=1;offAt=T;return 1;}OK(off&&before==1);off=0;if(T-offAt>longestOff)longestOff=(unsigned)(T-offAt);return 0;}
#endif
static int recoverIt(void *c)
{
 (void)c;clears++;
#ifdef OLD
 const LeoTouchBusClearIO io={0,rd_reg,wr_reg,wait_us,mux};
#else
 const LeoTouchBusClearIO io={0,rd_reg,wr_reg,wait_us,mux,&s.clear_note,guard};
#endif
 return leo_touch_bus_clear(&io);
}
static int noSleep(void)
{
#ifdef OLD
 return 1;
#else
 return !off;
#endif
}
static void fresh(void)
{
 LeoTouchIO io={0,rd_reg,wr_reg,now,wait_us,4096,recoverIt GUARD};
 memset(&s,0,sizeof s);memset(&b,0,sizeof b);memset(&f,0,sizeof f);s.io=io;s.ready=1;T+=100*S;gpio=0;oe=out_=0;panelPower=panelReady=1;clears=0;preemptAt=-1;nack=0;muxFails=0;
}
/* 20 ms ticks as the driver, one battery read a second; returns the ms until touch AND battery work again, or -1 */
static long run(uint64_t most,uint64_t *slowest)
{
 uint64_t begin=T;LeoTouchReport r;uint8_t g;*slowest=0;wasScl=scl();wasSda=sda(); /* the fault itself is no START */
 for(unsigned n=0;T-begin<most;n++){
  uint64_t t=T;int p=leo_touch_transport_poll(&s,&r);if(T-t>*slowest)*slowest=T-t;
  if(p>0){t=T;p=leo_touch_aux_read(&s,0x26,1,&g,1);if(T-t>*slowest)*slowest=T-t;if(p==0)return (long)((T-begin)/MS);}
  else if(n%50==25){t=T;(void)leo_touch_aux_read(&s,0x26,1,&g,1);if(T-t>*slowest)*slowest=T-t;}
  T+=20*MS;
 }
 return -1;
}
static void one(int kind,const char *more,uint64_t want)
{
 uint64_t slow;long ms=run(60*S,&slow);
 printf(" %-46s %-22s ",names[kind],more);
 if(ms<0)printf("DEAD after 60 s");else printf("works after %5ld ms",ms);
 printf("  clears=%u  longest call %u ms\n",clears,(unsigned)(slow/MS));
#ifndef OLD
 OK(ms>=0&&(uint64_t)ms<=want/MS);OK(slow<1300*MS);OK(!s.panel_pending&&s.ready&&panelReady);
#else
 (void)want;
#endif
}
int main(void)
{
 char t[60];uint64_t slow;long ms;
 puts(NEW?"-- changed files":"-- files as they are now");
 fresh();one(NONE,"",100*MS);
#ifndef OLD
 OK(!clears&&!s.bus_faults&&!s.panel_resets);
#endif
 for(int bit=0;bit<8;bit+=7){fresh();f.kind=SENDER;f.byte=0x5a;f.bit=bit;sprintf(t,"byte 5a, bit %d",bit);one(SENDER,t,300*MS);}
 long worst=0;int dead=0;
 for(unsigned v=0;v<256;v++)for(int bit=0;bit<8;bit++){
  fresh();f.kind=SENDER;f.byte=(uint8_t)v;f.bit=bit;ms=run(20*S,&slow);if(ms<0)dead++;else if(ms>worst)worst=ms;
#ifndef OLD
  OK(!s.panel_resets);
#endif
 }
 printf(" all 256 bytes x 8 bits: %d of 2048 stay dead, longest of the others %ld ms\n",dead,worst);
 if(NEW)OK(!dead&&worst<300);
 fresh();f.kind=SENDER;one(SENDER,"zeros",300*MS);
 fresh();f.kind=PANEL;one(PANEL,"",3*S);
 fresh();f.kind=CTRL_MASTER;one(CTRL_MASTER,"",300*MS);
 fresh();f.kind=CTRL_READ;one(CTRL_READ,"",300*MS);
 fresh();f.kind=STRETCH;f.until=T+5*S;one(STRETCH,"",12*S);
 fresh();f.kind=FULL;f.until=T+5*S;one(FULL,"",12*S);
 fresh();f.kind=LOCKED;f.until=T+20*S;one(LOCKED,"",26*S);

 /* the thread does not run for 40 ms in the middle of a good read */
 fresh();preemptAt=4;LeoTouchReport r;int p=leo_touch_transport_poll(&s,&r);
 printf(" 40 ms pause in the middle of a good touch read: %s\n",p==1?"read complete":"CUT OFF");if(NEW)OK(p==1&&s.ready);
 /* the first clears hold, each later fault is cleared quickly again */
 fresh();worst=0;for(int i=0;i<200;i++){f.kind=SENDER;f.byte=0x5a;f.bit=i&7;ms=run(20*S,&slow);if(ms<0){worst=-1;break;}if(ms>worst)worst=ms;T+=200*MS;}
 printf(" 200 faults, 0.2 s apart: longest dead time %ld ms\n",worst);if(NEW)OK(worst>=0&&worst<300);
#ifndef OLD
 OK(s.bus_faults>=100&&!s.panel_resets&&s.sda_low>=100);
 /* a line that never comes back: bounded work, for ever, and panel restarts 30 s apart */
 fresh();f.kind=LOCKED;f.until=~0ULL;uint64_t begin=T,busy=0;
 while(T-begin<600*S){uint64_t a=T;(void)leo_touch_transport_poll(&s,&r);busy+=T-a;T+=20*MS;}
 printf(" 10 minutes dead: %u clears, %u panel restarts, bus lock held %.1f %% of the time\n",clears,s.panel_resets,100.0*(double)busy/(600.0*1e9));
 OK(clears>150&&clears<300&&s.panel_resets>=18&&s.panel_resets<=21&&busy<30*S);
 f.kind=NONE;ms=run(60*S,&slow);printf(" and then the line comes free: works after %ld ms, longest-dead=%u ms\n",ms,s.longest_dead_ms);OK(ms>=0&&ms<4000&&s.longest_dead_ms>550000);
 /* a panel that does not answer after its restart must not keep the battery from the bus */
 fresh();f.kind=PANEL;nack=0x15;begin=T;while(T-begin<10*S){(void)leo_touch_transport_poll(&s,&r);T+=20*MS;}
 uint8_t g;T+=600*MS;OK(s.panel_pending==1&&s.ready&&leo_touch_aux_read(&s,0x26,1,&g,1)==0);nack=0;ms=run(40*S,&slow);OK(ms>=0&&ms<1500&&!s.panel_pending);
 printf(" panel silent after its restart: battery reads go on, touch is back %ld ms after it answers\n",ms);
 /* pins cannot be switched for a while */
 fresh();f.kind=SENDER;f.byte=0;muxFails=1;(void)run(5*S,&slow);muxFails=0;ms=run(20*S,&slow);OK(ms>=0&&ms<3600);printf(" pins could not be switched for 5 s: works %ld ms after\n",ms);
 /* a plain NACK is no bus fault: no clear, no restart */
 fresh();nack=0x15;for(int i=0;i<100;i++){(void)leo_touch_transport_poll(&s,&r);T+=20*MS;}OK(!clears&&!s.panel_resets&&s.ready);
 OK(!off&&longestOff<5000);
#endif
 (void)statusReads;
 puts(bad?"PC TEST FAILED":NEW?"PC TEST OK":"(only for comparison)");return bad;
}
