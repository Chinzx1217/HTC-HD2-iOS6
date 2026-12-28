#include <stdio.h>
#include <stdint.h>
/* a display: a refresh every 16.667 ms while EN=1 raises start and, 15 ms later, done */
static uint64_t T,frame0;static uint32_t en=1,st;static int masked;
typedef int boolean_t;
#define FALSE 0
static boolean_t ml_set_interrupts_enabled(boolean_t e){int o=!masked;masked=!e;return o;}
static uint64_t mach_absolute_time(void){return T;}
static void nanoseconds_to_absolutetime(uint64_t a,uint64_t*b){*b=a;}
static void run(uint64_t us){for(uint64_t i=0;i<us;i++){T+=1000;if(en){uint64_t f=(T-frame0)/1000%16667;if(f==1)st|=1u<<15;if(f==15000)st|=1u<<14;}}}
static uint32_t leo_read(unsigned o){return o==0x24?st:o==0xe0000?en:0;}
static unsigned bad;
static void leo_write(unsigned o,uint32_t v){if(!masked){bad++;}if(o==0x28)st&=~v;if(o==0xe0000){if(v&&!en)frame0=T;en=v;}}
static void leo_sync(void){}
static int leo_late_in,leo_graphics_owner=1,leo_fatal_active,leo_graphics_faulted,leo_refresh_pending,leo_graphics_late_pending,leo_late_pa,leo_panel_start;static int leo_mdp=1;
#define LEO_DONE_BIT (1U<<14)
static int dones;static void leo_watch_status(uint32_t s,int x){(void)x;if(s&(1u<<15))leo_write(0x28,1u<<15);}
static void leo_watch_done(int f){(void)f;dones++;}
static int leo_mdp_ack_done(void){leo_write(0x28,1u<<14);return !(leo_read(0x24)&(1u<<14));}
#include "leo_scan.h"
#include "leo_scan.h"
static int fails;
#define CHECK(x) do{if(!(x)){fails++;printf("BAD line %d: %s\n",__LINE__,#x);}}while(0)
static int tries(int n){for(int i=0;i<n;i++){if(ios6leo_scan_stop())return i+1;run(2000);}return 0;}
static int picture(void){leo_scan_need();boolean_t e=ml_set_interrupts_enabled(0);leo_mdp_ack_done();leo_refresh_pending=1;ml_set_interrupts_enabled(e);
 uint64_t a=T;while(T-a<100000000ull){run(100);if(st&(1u<<14)){e=ml_set_interrupts_enabled(0);leo_mdp_ack_done();leo_refresh_pending=0;ml_set_interrupts_enabled(e);return (int)((T-a)/1000);}}return -1;}
int main(void){
 run(500000);leo_scan_need();CHECK(en&&!leo_scan_ever&&!leo_scan_used);        /* without the word: nothing */
 CHECK(!tries(40)&&en);                                                         /* the first second is refused */
 run(1000000);int n=tries(40);CHECK(n>0&&!en);
 uint64_t phase=(T-frame0)/1000%16667;printf("stopped after %d looks, %u us after the end of a refresh\n",n,(unsigned)(phase>=15000?phase-15000:phase+1667));
 CHECK(ios6leo_scan_stop()==1);
 run(5000000);n=picture();printf("a picture in the dark: done after %d us\n",n);CHECK(n>0&&n<50000&&en);
 CHECK(!tries(40)&&en);run(1000000);CHECK(tries(40)&&!en);
 int *block[]={&leo_fatal_active,&leo_graphics_faulted,&leo_refresh_pending,&leo_graphics_late_pending,&leo_late_pa,&leo_panel_start};
 for(unsigned i=0;i<6;i++){uint32_t o[3];ios6leo_scan_start(o);CHECK(en);run(1500000);*block[i]=1;CHECK(!tries(60)&&en);*block[i]=0;CHECK(tries(40)&&!en);}
 for(unsigned i=0;i<500;i++){run(1000000+i*733%40000);if(en)CHECK(tries(40)&&!en);run(i*977%50000);n=picture();CHECK(n>0&&n<50000);}
 CHECK(!bad&&!masked);printf("writes while interrupts were on: %u; stopped %u started %u\n%s\n",bad,(unsigned)leo_scan_n[0],(unsigned)leo_scan_n[1],fails?"FAILED":"ALL OK");return fails!=0;}