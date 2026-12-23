"""Actual PE presentation body: source ownership ends before genuine DMA wait."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
PE=ROOT/'xnu/pexpert/arm'
def method(s,name):
 a=s.index(name);b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
class SourceReleaseTests(unittest.TestCase):
 def test_real_present_releases_only_after_capture_and_kick_without_false_fence(self):
  s=(PE/'pe_qsd8250_leo.c').read_text();new='int ios7leo_display_present_with_source_release('
  has=new in s
  body=method(s,new if has else 'int ios7leo_display_present(')
  if has:body+='\n'+method(s,'int ios7leo_display_present(')
  prefix=r'''
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "leo_scanout.h"
#include "leo_mdp_ppp.h"
#include "leo_frame_profile.h"
typedef int boolean_t;
#define FALSE 0
static uint32_t original[480*800],privatePPP[480*800];static volatile uint32_t *leo_pixels=original;
static unsigned mode,rows,kicks,releaseCalls,failPhase;static uint64_t tick;static bool interrupts=true,expectRelease=true;
static unsigned leo_obs_attempts,leo_obs_last_rows,leo_obs_rows,leo_graphics_late_pending,leo_graphics_faulted,leo_fatal_active,leo_graphics_owner,leo_obs_normal_at_claim,leo_obs_normal_kicks,leo_frame_yields,leo_refresh_pending,leo_obs_graphics_kicks;
static unsigned leo_mdp=1;static LeoFrameProfile leo_frame_profile;
static uint64_t leo_ppp_now(void*){return tick+=1000;}
static uint64_t mach_absolute_time(){return tick+=1000000;}
static void nanoseconds_to_absolutetime(uint64_t n,uint64_t*out){*out=n;}
static int leo_obs_failed(unsigned p){failPhase=p;return 0;}
static int leo_graphics_failed(unsigned p,uint64_t,uint64_t,unsigned){failPhase=p;return 0;}
static int leo_graphics_retire_late(){return 1;}
static boolean_t ml_set_interrupts_enabled(int on){int old=interrupts;interrupts=on;return old;}
static int ml_get_interrupts_enabled(){return interrupts;}
static int ios7leo_display_ready(){return 1;}static int switch_to_serial_console(){return 0;}
static int leo_drain_refresh(){return 1;}
static uint32_t leo_ppp_read(void*,uint32_t){return 0;}static void leo_ppp_write(void*,uint32_t,uint32_t){}
static void leo_ppp_fence(void*){}static int leo_ppp_alive(void*){return 1;}
int ios6leo_ppp_blit(const uint8_t*,unsigned,unsigned,unsigned,unsigned,unsigned,const LeoPPPIO*,const uint8_t**out){if(mode!=1&&mode!=2)return 0;for(unsigned i=0;i<480*800;i++)privatePPP[i]=0xffd45731;*out=(const uint8_t*)privatePPP;return 1;}
void ios6leo_ppp_last_timing(uint64_t*t){t[0]=t[1]=t[2]=0;}
uint32_t ios6leo_ppp_scanout_address(const uint8_t*p){return p==(uint8_t*)privatePPP?0x21000000:0;}
static int PE_parse_boot_argn(const char*,void*p,unsigned){*(int*)p=mode!=2;return 1;}
void leo_scanout_fast_copy_row(volatile uint32_t*d,const volatile uint32_t*s){for(unsigned i=0;i<480;i++)d[i]=s[i];++rows;}
void leo_scanout_fast_expand_row(volatile uint32_t*d,const uint8_t*s,unsigned w,unsigned f){leo_scanout_expand_row(d,s,w,f);++rows;if(mode==5&&rows==400)leo_fatal_active=1;}
static int leo_bind_scanout(const uint8_t*,int){assert(!releaseCalls);return mode!=6;}
static int leo_dma_ok(){return 1;}static void leo_sync(){}static int leo_mdp_ack_done(){return 1;}
static void leo_write(unsigned reg,unsigned value){assert(reg==0x44&&value==0&&!releaseCalls);++kicks;}
void ios6leo_display_pause(){}
static int leo_graphics_try_complete(uint64_t*out,int){if(expectRelease)assert(releaseCalls==1);assert(kicks==1);if(mode==3)return 0;*out=99;return 1;}
struct Context{uint8_t*pixels;uint64_t*completed;};
static void consumed(void*arg){assert(interrupts&&releaseCalls==0&&kicks==1);Context*c=(Context*)arg;assert(*c->completed==777);assert((mode==1&&rows==0)||rows==800);const volatile uint32_t*out=mode==1?privatePPP:original;for(unsigned i=0;i<480*800;i++)assert(out[i]==0xffd45731);++releaseCalls;memset(c->pixels,0xa5,614400);free(c->pixels);c->pixels=0;}
'''
  main=r'''
int main(int argc,char**argv){mode=argc>1?atoi(argv[1]):0;uint8_t*p=(uint8_t*)malloc(614400);for(unsigned i=0;i<614400;i+=4){p[i]=0x31;p[i+1]=0x57;p[i+2]=0xd4;p[i+3]=0xff;}uint64_t complete=777;Context c={p,&complete};int ok;
 if(mode==7){expectRelease=false;ok=ios7leo_display_present(p,614400,1280,0x42475241,320,480,&complete);assert(ok&&complete==99&&!releaseCalls);}
 else{unsigned bytes=mode==4?1:614400;CALL;bool shouldCopy=mode!=4&&mode!=5&&mode!=6;assert(releaseCalls==(unsigned)shouldCopy);if(mode==3||mode==4||mode==5||mode==6)assert(!ok&&complete==777);else assert(ok&&complete==99);}
 if(c.pixels)free(c.pixels);return 0;}
'''
  call='ok=ios7leo_display_present_with_source_release(p,bytes,1280,0x42475241,320,480,&complete,consumed,&c)' if has else 'ok=ios7leo_display_present(p,bytes,1280,0x42475241,320,480,&complete)'
  code=prefix+body+main.replace('CALL',call)
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code);subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(PE),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   for n in range(8):
    r=subprocess.run([str(p/'test'),str(n)],capture_output=True,text=True);self.assertEqual(r.returncode,0,'case%d: '%n+r.stderr)
if __name__=='__main__':unittest.main()
