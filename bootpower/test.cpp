// The real key code of pe_qsd8250_leo.c (cut out by check.py) on made-up GPIO, screen and modem registers.
#include <cstdint>
#include <cstdio>
#include <cstring>
#define FALSE 0
typedef uintptr_t vm_offset_t;typedef int boolean_t;
static int bad;
#define OK(x) do{if(!(x)){bad=1;printf("WRONG line %d: %s\n",__LINE__,#x);}}while(0)
static uint32_t keysReg[1024],powerReg[1024],smem[1024],csr[1024],pixels[480*800];
static volatile uint32_t *leo_pixels=pixels;static vm_offset_t leo_mdp=1;
static unsigned leo_graphics_owner,leo_fatal_active,leo_continuation_active=1,leo_bgra_active=1;
static uint32_t T;static bool volume,power94,powerMatrix,home,refuse;static int offs,toggles;static uint32_t offAt;
struct Off{};
static void leo_sync(){
 uint32_t out=keysReg[0xc00/4],in=0x07000000U;
 if(!(out&(1U<<17))&&volume)in&=~(1U<<25);
 if(!(out&(1U<<16))&&powerMatrix)in&=~(1U<<24);
 if(!(out&(1U<<15))&&home)in&=~(1U<<25);
 keysReg[0xc20/4]=in;
 if(csr[0x418/4]){csr[0x418/4]=0;OK(smem[0]==10&&!smem[2]&&!smem[3]);offs++;offAt=T;if(!refuse||offs>=4)throw Off();smem[0]=1;}
}
extern "C" uint64_t Leo_get_timebase(void){static uint64_t t;return ++t;}
static int ml_set_interrupts_enabled(int){return 1;}
extern "C" {void ios6leo_motor_kill(void){}void ios6leo_torch_kill(void){}void ios6leo_lastlog_end(uint32_t h){OK(h==0x10a);}}
static int arg=1;static int PE_parse_boot_argn(const char *n,void *v,int){OK(!strcmp(n,"leo_boot_off"));*(int *)v=arg;return 1;}
static vm_offset_t ml_io_map(uint32_t p,uint32_t){return (vm_offset_t)(p==0x00100000U?smem:p==0xac100000U?csr:p==0xa9000000U?powerReg:0);}
static int leo_ack_refresh(){return 1;}static void leo_refresh(){}static void leo_write(unsigned,unsigned){}
static unsigned leo_logo_mode;enum{LEO_BOOT_LOGO_W=200,LEO_BOOT_LOGO_H=200};static unsigned char leo_boot_logo_rgb[200*200*3];
static void leo_boot_logo_paint(int){}
static void clear(){for(auto &p:pixels)p=0xff000000U;}
static int ios6leo_boot_verbose_toggle(){toggles++;clear();return 1;}
#include "keys.inc"
static uint32_t every=32;
static void run(double s){for(uint32_t e=T+(uint32_t)(s*32768);(int32_t)(e-T)>0;T+=every){
  powerReg[0x858/4]=power94?0:1U<<26;
  leo_boot_off_tick(T);if(!leo_graphics_owner)leo_boot_keys_tick(T); // the order of ios7leo_timer_observe
  OK((keysReg[0xc00/4]&0x38000U)==0x38000U);}}
static int squares(){int n=0;for(int i=0;i<5;i++)n+=pixels[(775*480)+150+i*40+3]==0xffffffffU;return n;}
static bool off(double s){int before=offs;try{run(s);}catch(Off &){return offs>before;}return false;}
static void fresh(bool gui=false,bool held=false,int on=1){arg=on;leo_off_gpio=0;leo_off=leo_boot_off();leo_off_shown=0;leo_keys_gpio=(vm_offset_t)keysReg;smem[0]=0;smem[5]=1;
 volume=home=refuse=false;if(!held)power94=powerMatrix=false;leo_boot_keys_busy=0;leo_graphics_owner=gui;leo_card_writing=0;offs=toggles=0;every=32;clear();leo_boot_off_init();run(.3);}
static void tap(){int t=toggles;volume=true;run(.05);volume=false;run(.05);OK(toggles==t+1);}
int main(){
 for(int start=0;start<2;start++){T=start?0xffffffffU-3U*32768U:100000; // the 32-bit counter wraps in the second round
 for(int which=0;which<3;which++){auto press=[&](bool d){if(which!=1)power94=d;if(which!=0)powerMatrix=d;};
  /* during the start */
  fresh();tap();press(true);uint32_t t0=T;run(.05);OK(squares()==1);          // seen at once
  run(1);OK(squares()==2);tap();run(.05);OK(squares()==2);tap();              // volume during the hold, squares come back
  run(3.6);OK(!offs&&squares()==5);OK(off(1));OK((offAt-t0)/32768.0>4.95&&(offAt-t0)/32768.0<5.1);
  fresh();press(true);run(4.8);press(false);run(.1);OK(squares()==0);tap();press(true);run(4.8);press(false);run(1);OK(!offs);tap();
  fresh();press(true);fresh(false,true);run(20);OK(!offs&&!squares());tap();press(false);run(.1);press(true);OK(off(5.2)); // held since switching on: nothing
  fresh();press(true);run(3);T+=60000;run(4);OK(!offs);OK(off(1.2));          // nobody looked for 1.8 s: counts anew
  fresh();press(true);leo_card_writing=1;run(5.5);OK(!offs);leo_card_writing=0;OK(!off(.1));OK(off(.3)); // the card write ends first
  fresh();press(true);leo_card_writing=1;run(7.8);OK(!offs);OK(off(.5));      // but not for ever
  fresh();press(true);run(2);leo_graphics_owner=1;clear();OK(off(3.3));OK(!squares()); // iOS takes the screen in the middle: 5 s stay, no drawing
  fresh();refuse=true;press(true);OK(off(6));OK(offs==4&&pixels[775*480+153]==0xffff0000U); // modem refuses: red, asked again
  fresh(false,false,0);tap();press(true);run(20);OK(!offs&&!squares());tap(); // default: nothing new
  /* iOS runs */
  fresh(true);press(true);t0=T;run(9.8);OK(!offs&&!squares());OK(off(.5));OK((offAt-t0)/32768.0>9.95&&(offAt-t0)/32768.0<10.3);
  fresh(true);press(true);run(9.7);press(false);run(.3);press(true);run(9.7);press(false);run(2);OK(!offs);
  fresh(true);press(true);fresh(true,true);run(40);OK(!offs);press(false);run(.3);press(true);OK(off(10.5));
  fresh(true);press(true);every=32768;OK(!off(9));OK(off(4));                 // asleep, one look per second
  fresh(true);press(true);for(int i=0;i<95;i++){leo_card_writes++;run(.1);}OK(!offs);bool gone=false;for(int i=0;i<40&&!gone;i++){leo_card_writes++;gone=off(.1);}OK(gone); // endless saving
  for(int gui=0;gui<2;gui++){
   fresh(gui);for(int i=0;i<2500;i++){press(i&1);run(.006);}press(false);run(1);OK(!offs); // endless bounce
   fresh(gui);press(true);run(2);home=true;OK(!off(25));press(false);home=false;run(.3);OK(!offs); // both keys: the restart's
   fresh(gui);home=true;run(1);press(true);OK(!off(12));home=false;OK(!off(gui?9.8:4.8));OK(off(.5)); // Home let go: counts from there
   fresh(gui);press(true);run(1);leo_boot_keys_busy=1;OK(off(gui?11:6));      // the button driver hangs in its scan
   fresh(gui);press(true);bool went=false;for(int i=0;i<700&&!went;i++){leo_boot_keys_busy=i&1;went=off(.02);}OK(went); // it scans all the time
  }
 }
 fresh();powerMatrix=true;fresh(false,true);run(1);power94=true;OK(off(5.2)); // one input stuck, the other still works
 }
 puts(bad?"PC TEST FAILED":"PC test: OK");return bad;
}
