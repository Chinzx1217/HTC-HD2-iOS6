#include <stdio.h>
#include <stdint.h>
#include "leo_gps_dark.h"
static int bad;
#define CHECK(x) do{if(!(x)){bad++;printf("BAD line %d: %s\n",__LINE__,#x);}}while(0)
#define S LEO_GPS_DARK_S
/* a night of `hours`: receiver on time in seconds. A position from posFrom to posTo; openS/shutS: seconds open and closed by iOS, 0 = always open */
static double night(double hours,int dark,uint64_t posFrom,uint64_t posTo,uint64_t openS,uint64_t shutS,uint64_t *longest)
{
 struct leo_gps_dark d={0,0,0,0};uint64_t t=1000*S,end=t+(uint64_t)(hours*3600)*S,on=0,run=0;*longest=0;
 while(t<end){uint64_t s=(t-1000*S)/S;int open=!openS||s%(openS+shutS)<openS;
  if(!open||leo_gps_dark_rests(&d,t,dark)){run=0;t+=S;continue;}
  (void)leo_gps_dark_step(&d,t,dark,s>=posFrom&&s<posTo);on+=20000000ULL;run+=20000000ULL;if(run>*longest)*longest=run;t+=20000000ULL;}
 return (double)on/S;
}
int main(void)
{
 uint64_t l;double on=night(8,1,0,0,0,0,&l);
 printf("8 dark hours, nobody finds a position: on %.0f s, longest %.0f s\n",on,(double)l/S);CHECK(on>1700&&on<2050&&l<=121*S);
 on=night(8,0,0,0,0,0,&l);printf("screen on: %.0f s\n",on);CHECK(on>28799);
 on=night(3,1,0,10800,0,0,&l);CHECK(on>10799);                                              /* navigating in the dark: never stopped */
 on=night(3,1,0,3600,0,0,&l);printf("position for 1 h, then none for 2 h: on %.0f s\n",on);CHECK(on>3600+900&&on<3600+900+6*121);
 on=night(8,1,0,0,30,30,&l);printf("opened 30 s of every minute: on %.0f s\n",on);CHECK(on<2050);  /* many short searches count together */
 struct leo_gps_dark d={0,0,0,0};uint64_t t=5*S;
 while(!leo_gps_dark_step(&d,t,1,0))t+=20000000ULL;
 CHECK(leo_gps_dark_rests(&d,t+S,1)&&leo_gps_dark_rests(&d,t+1799*S,1)&&!leo_gps_dark_rests(&d,t+1801*S,1));
 CHECK(!leo_gps_dark_rests(&d,t+2*S,0)&&!leo_gps_dark_rests(&d,t+3*S,1));                   /* light ends the rest, also afterwards */
 leo_gps_dark_failed(&d,t,0);CHECK(!leo_gps_dark_rests(&d,t,1));
 leo_gps_dark_failed(&d,t,1);CHECK(leo_gps_dark_rests(&d,t+299*S,1)&&!leo_gps_dark_rests(&d,t+301*S,1));
 d.fix=t;leo_gps_dark_failed(&d,t+S,1);CHECK(!leo_gps_dark_rests(&d,t+2*S,1));             /* the modem started anew while somebody navigates */
 puts(bad?"FAILED":"ALL OK");return bad!=0;
}