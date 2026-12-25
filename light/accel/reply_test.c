/* PC test of leo_touch_gsensor_read with the real leo_touch_transport.c. Model: a microP that is busy for BUSY ns after a STOP and then
 * does not answer its address; after a repeated START it holds the clock and answers. -DOLD: the files as they are now.
 * The model is an ASSUMPTION; it proves the logic and the times, not the phone. */
#include <stdio.h>
#include <string.h>
#include "leo_touch_transport.c"
static uint64_t T=1000000000ULL,stopAt;
static int split,lost,bad,acks,nacks;static uint64_t busy=3000000ULL;
static struct{int on,reading,failed,last;unsigned at;uint64_t next;}b;
#define OK(x) do{if(!(x)){bad=1;printf("  WRONG line %d: %s\n",__LINE__,#x);}}while(0)
static uint32_t st(void)
{
 uint32_t s=0;
 if(lost==2)return 0;
 if(b.on)s=0x300;
 if(b.failed)s|=0xc8;
 if(b.on&&b.reading&&!b.failed&&T>=b.next&&b.at<2)s|=0x1802;
 return s;
}
static uint32_t rdr(void *c,uint32_t r,uint32_t off)
{
 (void)c;T+=300;
 if(r==LEO_TOUCH_GPIO1)return off==0x858?1u<<24:0;
 if(r!=LEO_TOUCH_I2C)return 0;
 if(off==8)return st();
 if(off==0x10)return 0x300;
 if(off==0xc){uint8_t v=b.at?0x40:0x3e;b.at++;b.next=T+90000;if(b.at==2&&b.last)b.on=0;return v;}
 return 0;
}
static void wrr(void *c,uint32_t r,uint32_t off,uint32_t v)
{
 (void)c;T+=300;if(r!=LEO_TOUCH_I2C||off)return;
 if((v&0x300)==0x300){memset(&b,0,sizeof b);stopAt=T;return;}
 if(v&0x100){
  int again=b.on;memset(&b,0,sizeof b);b.on=1;b.reading=v&1;b.next=T+(again?400000:180000);
  if(b.reading&&!again){split++;if(T-stopAt<busy){b.failed=1;nacks++;return;}}
  if(b.reading&&lost==1){lost=2;return;}
  acks++;return;
 }
 if(b.reading){if(v&0x200)b.last=1;return;}
 T+=90000;if(v&0x200){memset(&b,0,sizeof b);stopAt=T;}
}
static uint64_t now(void *c){(void)c;return T;}
static int wait_us(void *c,uint32_t us){(void)c;T+=us*1000ULL;return 1;}
int main(void)
{
 LeoTouchState s;uint8_t d[2];memset(&s,0,sizeof s);
 s.io.read=rdr;s.io.write=wrr;s.io.now_ns=now;s.io.delay_us=wait_us;s.io.poll_bound=65536;s.ready=1;
 int good=0;
 for(int i=0;i<100;i++){T+=3000000;d[0]=d[1]=0;if(leo_touch_gsensor_read(&s,0x77U+(unsigned)i%3,d,2)==LEO_TOUCH_OK&&d[0]==0x3e&&d[1]==0x40)good++;}
 printf("%d of 100 reads good, %d NACKs, %d reads after a STOP\n",good,nacks,split);
#ifndef OLD
 OK(good==100&&nacks==0&&split==0);
#endif
 lost=1;T+=3000000;uint64_t t=T;int r;
#ifdef OLD
 busy=0;
#endif
 r=leo_touch_gsensor_read(&s,0x77,d,2);
 printf("a byte that never comes: result %d after %u us, bus %s\n",r,(unsigned)((T-t)/1000),s.ready?"usable":"dead");
#ifndef OLD
 OK(r==LEO_TOUCH_BUS_ERROR&&T-t<8000000ULL&&s.ready);
 lost=0;memset(&b,0,sizeof b);T+=3000000;OK(leo_touch_gsensor_read(&s,0x77,d,2)==LEO_TOUCH_OK);
 s.gsensor_split=1;busy=0;T+=3000000;OK(leo_touch_gsensor_read(&s,0x78,d,2)==LEO_TOUCH_OK&&split==1);
#endif
 printf(bad?"FAILED\n":"done\n");return bad;
}
