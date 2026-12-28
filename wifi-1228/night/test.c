/* leo_wifi_night.h, and sleep / wake of the patched leo_wifi_sdio.c against a made-up chip that knows CMD52 and its clock register */
#include <stdio.h>
#include <string.h>
#include "patched.c"
#include "leo_wifi_night.h"
int leo_wifi_download_plan(const struct leo_wifi_report *a,uint32_t b,const uint8_t *c,uint32_t d,const uint8_t e[6],struct leo_wifi_download_layout *f){return -1;}
int leo_wifi_download_segment(const struct leo_wifi_download_layout *a,unsigned b,uint32_t c,struct leo_wifi_download_span *d){return -1;}
static int bad,all;
#define OK(text,x) do{++all;if(!(x)){++bad;printf("BAD %s (line %d)\n",text,__LINE__);}}while(0)
#define S 1000000000ULL

static uint64_t clock_ns=S;
static uint32_t arg,answer,wrote[64],nwrote,asked,late=3,dead,others;
static uint8_t csr;
static uint32_t rd_(void *p,unsigned off){(void)p;clock_ns+=100;return off==0x34?(dead==2?(1U<<2):(1U<<6)|(1U<<7)|(1U<<19)|(1U<<23)):off==0x14?answer:0;}
static void wr_(void *p,unsigned off,uint32_t v)
{
 (void)p;clock_ns+=100;
 if(off==8)arg=v;
 if(off!=0xc||(v&63U)!=52U||!v)return;
 uint32_t fn=(arg>>28)&7U,addr=(arg>>9)&0x1ffffU;
 if(fn!=1||addr!=0x1000e){++others;answer=0;return;}
 if(arg>>31){csr=(uint8_t)arg;asked=0;if(nwrote<64)wrote[nwrote++]=csr;answer=csr;return;}
 answer=csr;                                              /* the fast clock comes a few looks after it was asked for */
 if((csr&0x12U)&&dead!=1&&++asked>=late)answer|=0xc0U;
}
static uint64_t now_(void *p){(void)p;return clock_ns;}
static int delay_(void *p,uint32_t us){(void)p;clock_ns+=us*1000ULL;return 1;}
static int rpc_(void *p,uint32_t c,uint32_t *a,uint32_t *b,uint32_t *s){(void)p;(void)c;(void)a;(void)b;*s=0;return 0;}
static void sh_(void *p,int on){(void)p;(void)on;}
static uint32_t gate_(void *p,int on){(void)p;(void)on;return 0;}
static uint32_t irq_(void *p){(void)p;return 0;}
static struct leo_wifi_session s;
static void fresh(void)
{
 static const struct leo_wifi_io io={0,rd_,wr_,now_,delay_,rpc_,sh_,gate_,irq_,3000000U,0};
 memset(&s,0,sizeof s);s.magic=SESSION_MAGIC;s.io=io;s.p.io=&s.io;s.p.r=&s.wire;s.p.write_delay_us=1;s.stats.active=1;s.p.live_active=1;s.rx_limit=8;
 nwrote=asked=dead=others=0;csr=0x12;
}
int main(void)
{
 leo_wifi_night n;uint64_t t=100*S;int i;uint32_t c=9;
 memset(&n,0,sizeof n);
 OK("lit",leo_wifi_night_step(&n,t,0,1,0)==0);
 OK("dark, just idle",leo_wifi_night_step(&n,t,1,1,0)==0);
 OK("4 s",leo_wifi_night_step(&n,t+4*S,1,1,0)==0);
 OK("5 s",leo_wifi_night_step(&n,t+5*S,1,1,0)==LEO_NIGHT_REST);
 OK("899 s",leo_wifi_night_step(&n,t+899*S,1,1,0)==LEO_NIGHT_REST);
 OK("cable, always, data: awake",leo_wifi_night_step(&n,t+899*S,1,1,1)==0);
 OK("and the time begins again",leo_wifi_night_step(&n,t+900*S,1,1,0)==0&&leo_wifi_night_step(&n,t+1799*S,1,1,0)==LEO_NIGHT_REST);
 OK("15 minutes",leo_wifi_night_step(&n,t+1800*S,1,1,0)==LEO_NIGHT_OFF);
 OK("a search",leo_wifi_night_step(&n,t+1801*S,1,0,0)==0);
 OK("screen on",leo_wifi_night_step(&n,t+1802*S,0,1,0)==0);
 OK("power taken",leo_wifi_night_power(&n,t,1)==1&&!n.tries);
 OK("three tries",!leo_wifi_night_power(&n,t,0)&&n.next==t+5*S&&!leo_wifi_night_power(&n,t,0)&&leo_wifi_night_power(&n,t,0)==1);

 fresh();s.stats.association=1;
 OK("joined: refused, chip untouched, no fault",leo_wifi_session_sleep(&s,&c)==-1&&!nwrote&&!s.stats.fault);
 s.stats.association=0;
 OK("sleeps: 0 written, clock gone",leo_wifi_session_sleep(&s,&c)==1&&nwrote==1&&!wrote[0]&&!(c&0xc0U)&&s.asleep);
 for(i=0;i<9;i++)OK("then the chip is left alone",leo_wifi_session_sleep(&s,&c)==0);
 OK("nothing else was touched",nwrote==1&&!others&&!s.p.runtime_active);
 session_begin(&s,1000000U);
 OK("wakes: asked, waited for, held as after the start",!session_awake(&s)&&nwrote==3&&wrote[1]==0x10&&wrote[2]==0xd2U&&!s.asleep);
 OK("awake: no exchange",!session_awake(&s)&&nwrote==3);
 session_result(&s,0);
 (void)leo_wifi_session_sleep(&s,&c);nwrote=0;
 (void)leo_wifi_session_poll(&s,8,1000000U);
 OK("a look at the chip wakes it first",nwrote>=2&&wrote[0]==0x10&&!s.asleep);
 fresh();(void)leo_wifi_session_sleep(&s,&c);nwrote=0;
 {uint8_t b[4]={0};uint32_t k;(void)leo_wifi_session_ioctl(&s,85,0,b,4,&k,2000000U);}
 OK("an order too",nwrote>=2&&wrote[0]==0x10&&!s.asleep);
 fresh();(void)leo_wifi_session_sleep(&s,&c);nwrote=0;(void)session_drain_before_join(&s);
 OK("a join too",nwrote>=2&&wrote[0]==0x10&&!s.asleep);
 fresh();(void)leo_wifi_session_sleep(&s,&c);dead=1;
 OK("clock never comes: fault, ends within 2 s",({uint64_t b=clock_ns;int e=leo_wifi_session_poll(&s,8,1000000U);e<0&&s.stats.fault&&clock_ns-b<2*S;}));
 fresh();(void)leo_wifi_session_sleep(&s,&c);nwrote=0;s.wire.boot.attempted=1;radio_lease=1;
 (void)leo_wifi_session_close(&s,0);
 OK("closed in its sleep: woken first, given back",nwrote>=3&&wrote[0]==0x10&&wrote[nwrote-1]==0x21&&!s.stats.active&&!radio_lease);
 fresh();dead=2;
 OK("bus dead: fault",leo_wifi_session_sleep(&s,&c)<0&&s.stats.fault);
 printf("%d checks, %d failed\n",all,bad);return bad!=0;
}
