"""Run the actual LCDC switch helper with bounded MMIO and framebuffer guards."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
H=ROOT/'xnu/pexpert/arm/leo_framebuffer.h'
HARNESS=r"""
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "leo_framebuffer.h"
struct M {uint32_t cfg,size,addr,stride,xy,en;unsigned writes,phase;int fail;};
static uint32_t rd(void*c,uint32_t o){M*m=(M*)c;switch(o){case 0x90000:return m->fail&&m->phase>=2&&m->cfg==0x051021bf?0:m->cfg;case 0x90004:return m->size;case 0x90008:return m->addr;case 0x9000c:return m->stride;case 0x90010:return m->xy;case 0xe0000:return m->en;}abort();}
static void wr(void*c,uint32_t o,uint32_t v){M*m=(M*)c;m->writes++;switch(o){case 0xe0000:if(m->fail==2&&!v)break;if(m->fail==3&&v&&m->cfg==0x051021bf)break;m->en=v;if(!v)m->phase=1;else m->phase=3;break;case 0x90000:assert(!m->en);m->cfg=v;m->phase=2;break;case 0x90008:assert(!m->en);m->addr=v;break;case 0x9000c:assert(!m->en);m->stride=v;break;default:abort();}}
static void fence(void*){}
int main(){static uint32_t pixels[384000+32];for(unsigned i=0;i<384032;i++)pixels[i]=0xa5a5a5a5;
 M m={0x02102116,0x032001e0,0x03800000,960,0,1,0,0,0};LeoFramebufferIO io={&m,rd,wr,fence};
 assert(LEO_FB_BYTES==1536000&&LEO_FB_ROW==1920&&LEO_FB_CONFIG==0x051021bf);
 assert(leo_framebuffer_switch_bgra(&io,pixels+16,0x03800000,1536000));
 assert(m.cfg==0x051021bf&&m.stride==1920&&m.addr==0x03800000&&m.en==1&&m.size==0x032001e0&&m.xy==0);
 for(unsigned i=0;i<384000;i++)assert(pixels[16+i]==0);for(unsigned i=0;i<16;i++)assert(pixels[i]==0xa5a5a5a5&&pixels[384016+i]==0xa5a5a5a5);
 for(unsigned scenario=0;scenario<9;scenario++){m={0x02102116,0x032001e0,0x03800000,960,0,1,0,0,0};uint32_t pa=0x03800000,bytes=1536000;
 if(scenario==0)pa=0x03a00000;if(scenario==1)bytes--;if(scenario==2)m.en=0;if(scenario==3)m.stride=1920;if(scenario==4)m.cfg=0x041021bf;if(scenario==5)m.xy=1;if(scenario==6)m.fail=1;if(scenario==7)m.fail=2;if(scenario==8)m.fail=3;
 assert(!leo_framebuffer_switch_bgra(&io,pixels+16,pa,bytes));if(scenario<6)assert(m.writes==0);else if(scenario==7)assert(m.writes==2&&m.en==1&&m.cfg==0x02102116&&m.stride==960);else assert(m.cfg==0x02102116&&m.stride==960&&m.addr==0x03800000&&m.en==1);
 }
 m={0x02102116,0x032001e0,0x03989000,960,0,1,0,0,0};assert(leo_framebuffer_switch_bgra(&io,pixels+16,0x03989000,1536000));
 m={0x02102116,0x032001e0,0x03989004,960,0,1,0,0,0};assert(!leo_framebuffer_switch_bgra(&io,pixels+16,0x03989004,1536000)&&m.writes==0);
 return 0;}
"""
class FramebufferSwitchTests(unittest.TestCase):
 def test_actual_switch_order_bounds_and_rollback(self):
  self.assertTrue(H.exists(),'native 32-bit framebuffer switch is missing')
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'switch.cpp').write_text(HARNESS);subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(H.parent),str(p/'switch.cpp'),'-o',str(p/'switch')],check=True);subprocess.run([str(p/'switch')],check=True)
 def test_real_early_and_native_diagnostic_pixel_width(self):
  s=(ROOT/'xnu/pexpert/arm/pe_qsd8250_leo.c').read_text();a=s.index('static void leo_put_pixel(');b=s.index('/* Fixed four-bit',a)
  code=r"""
#include <stdint.h>
#include <assert.h>
static uint32_t data[480*800+32];static volatile uint32_t *leo_pixels=data+16;static unsigned leo_bgra_active;
"""+s[a:b]+r"""
int main(){for(unsigned i=0;i<480*800+32;i++)data[i]=0xa5a5a5a5;
 leo_put_pixel(0,0xf800);leo_put_pixel(383999,0x07e0);assert(((uint16_t*)(data+16))[0]==0xf800&&((uint16_t*)(data+16))[383999]==0x07e0);assert(data[16+192000]==0xa5a5a5a5);
 leo_bgra_active=1;leo_put_pixel(0,0xf800);leo_put_pixel(383999,0x07e0);assert(data[16]==0xffff0000&&data[16+383999]==0xff00ff00);
 leo_put_pixel(1,0x001f);assert(data[17]==0xff0000ff);for(unsigned i=0;i<16;i++)assert(data[i]==0xa5a5a5a5&&data[384016+i]==0xa5a5a5a5);}
"""
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'pixels.cpp').write_text(code);subprocess.run(['c++','-fsanitize=address,undefined',str(p/'pixels.cpp'),'-o',str(p/'pixels')],check=True);subprocess.run([str(p/'pixels')],check=True)
if __name__=='__main__':unittest.main()
