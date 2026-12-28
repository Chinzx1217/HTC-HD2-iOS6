/* the rhythm with made-up traffic: looks per second and how late an answer is seen, new against old */
#include <stdio.h>
#include "leo_wifi_calm.h"
#define MS 1000000ULL
static int bad;
static void ok(const char *w,int good){printf("%s %s\n",good?"ok  ":"BAD ",w);bad|=!good;}
/* one frame out every `every` ms, `answers` answers, the first after `rtt` ms, then `gap` ms apart; noise: a frame from others every `noise` ms */
static void run(int calm,unsigned every,unsigned rtt,unsigned answers,unsigned gap,unsigned noise,unsigned *looks,unsigned *late){
 leo_wifi_calm c={0};uint64_t t=0,until=0;uint32_t frames=0,seen=0;unsigned n=0,worst=0;
 unsigned long long next_noise=noise?noise:~0ULL,round=0;unsigned got=answers;
 while(t<20000*MS){
  int work=0;uint64_t ms=t/MS;uint32_t s;
  if(every&&ms>=round*every){round++;frames++;got=0;work++;}
  while(got<answers&&ms>=(round-1)*every+rtt+got*gap){unsigned l=(unsigned)(ms-((round-1)*every+rtt+got*gap));if(l>worst)worst=l;got++;work++;}
  while(ms>=next_noise){next_noise+=noise;work++;}
  n++;
  if(work>=8)s=1;
  else if(calm){s=leo_wifi_calm_ms(&c,t,frames,work);if(!s)s=20;}
  else{if(frames!=seen){seen=frames;until=t+300*MS;}s=t<until?2:20;}
  t+=s*MS+MS/5;
 }
 *looks=n/20;*late=worst;
}
int main(void){
 unsigned a,b,c,d;
 run(0,0,0,0,0,0,&a,&c);run(1,0,0,0,0,0,&b,&d);printf("idle                looks/s %u -> %u\n",a,b);ok("idle as before",a==b);
 run(0,250,5,1,0,0,&a,&c);run(1,250,5,1,0,0,&b,&d);printf("small frame / 250ms looks/s %u -> %u, answer late %u -> %u ms\n",a,b,c,d);ok("at most half",b*2<a);ok("answer at most 9 ms late",d<=9);
 run(0,1000,60,1,0,0,&a,&c);run(1,1000,60,1,0,0,&b,&d);printf("small frame / s     looks/s %u -> %u, answer late %u -> %u ms\n",a,b,c,d);ok("fewer",b<a);ok("answer at most 9 ms late",d<=9);
 run(0,40,8,12,2,0,&a,&c);run(1,40,8,12,2,0,&b,&d);printf("data flows          looks/s %u -> %u, late %u -> %u ms\n",a,b,c,d);ok("rhythm of data kept",b*20>=a*19&&d<=c+2);
 run(0,0,0,0,0,30,&a,&c);run(1,0,0,0,0,30,&b,&d);printf("others talk         looks/s %u -> %u\n",a,b);ok("not faster than before",b<=a);
 return bad;
}
