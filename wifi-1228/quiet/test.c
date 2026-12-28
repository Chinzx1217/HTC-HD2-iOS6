/* leo_wifi_quiet.h, and the bytes of a search order with the patched leo_wifi_sdio.c (test.py puts it here as patched.c) */
#include <stdio.h>
#include <string.h>
#include "patched.c"
#include "leo_wifi_quiet.h"
int leo_wifi_download_plan(const struct leo_wifi_report *a,uint32_t b,const uint8_t *c,uint32_t d,const uint8_t e[6],struct leo_wifi_download_layout *f){return -1;}
int leo_wifi_download_segment(const struct leo_wifi_download_layout *a,unsigned b,uint32_t c,struct leo_wifi_download_span *d){return -1;}
static int bad,all;
#define OK(text,x) do{++all;if(!(x)){++bad;printf("BAD %s (line %d)\n",text,__LINE__);}}while(0)
#define S LEO_QUIET_S
int main(void)
{
 leo_wifi_quiet q;uint64_t t=1000*S;uint32_t e=5;int i,n,wait;
 memset(&q,0,sizeof q);
 leo_wifi_quiet_touch(&q,t,e,0);
 for(i=0;i<20;i++)OK("not joined: always",leo_wifi_quiet_ask(&q,t+i,0,1,LEO_QUIET_PAGE)==LEO_QUIET_GO);
 OK("opens",leo_wifi_quiet_ask(&q,t,1,1,LEO_QUIET_PAGE)==LEO_QUIET_GO);
 OK("second",leo_wifi_quiet_ask(&q,t+S,1,1,LEO_QUIET_PAGE)==LEO_QUIET_GO);
 OK("third",leo_wifi_quiet_ask(&q,t+2*S,1,1,LEO_QUIET_PAGE)==LEO_QUIET_NO);
 OK("no list yet",leo_wifi_quiet_ask(&q,t+2*S,1,0,LEO_QUIET_PAGE)==LEO_QUIET_GO);
 OK("not joined any more",leo_wifi_quiet_ask(&q,t+3*S,0,1,LEO_QUIET_PAGE)==LEO_QUIET_GO);
 OK("place",leo_wifi_quiet_ask(&q,t+3*S,1,1,LEO_QUIET_PLACE)==LEO_QUIET_GO);
 /* the present page asks 60 s after the end of the last one: an hour of it */
 for(n=0,i=1;i<=60;i++)n+=leo_wifi_quiet_ask(&q,t+(uint64_t)i*66*S,1,1,LEO_QUIET_PAGE)==LEO_QUIET_GO;
 OK("one in five minutes",n>=11&&n<=15);
 /* long away: two again, not more */
 t+=100000*S;for(n=0,i=0;i<9;i++)n+=leo_wifi_quiet_ask(&q,t+i,1,1,LEO_QUIET_PAGE)==LEO_QUIET_GO;OK("two after a rest",n==2);
 /* a finger that never stops */
 t+=100000*S;for(wait=0,i=0;i<200;i++){leo_wifi_quiet_touch(&q,t+(uint64_t)i*S/10,++e,1);if(leo_wifi_quiet_ask(&q,t+(uint64_t)i*S/10,1,1,LEO_QUIET_PLACE)==LEO_QUIET_WAIT)++wait;else break;}
 OK("waits 8 s at most",wait==80);
 /* the finger goes up: two seconds later */
 t+=1000*S;leo_wifi_quiet_touch(&q,t,++e,0);for(i=0;leo_wifi_quiet_ask(&q,t+(uint64_t)i*S/10,1,1,LEO_QUIET_PAGE)==LEO_QUIET_WAIT;i++)leo_wifi_quiet_touch(&q,t+(uint64_t)i*S/10,e,0);
 OK("two seconds of rest",i==20);
 /* the order for the chip */
 static struct leo_wifi_session s;uint8_t b[64],o[64];
 s.magic=SESSION_MAGIC;s.scan_mode=1;s.stats.association=1;
 memset(b,255,64);scan_dwell(&s,b);memcpy(o,b,64);OK("old pause",load_le32(b+56)==0xffffffffU);
 leo_wifi_session_home(&s,250);memset(b,255,64);scan_dwell(&s,b);OK("250 ms",load_le32(b+56)==250U);OK("only that",!memcmp(b,o,56)&&!memcmp(b+60,o+60,4));
 s.stats.association=0;memset(b,255,64);scan_dwell(&s,b);OK("not joined: as before",!memcmp(b,o,64));
 printf("%d checks, %d failed\n",all,bad);return bad!=0;
}
