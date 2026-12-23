"""Exercise real final-byte I2C errors, including the intentional read NACK."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
CODE=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "leo_touch_transport.c"
struct Model {uint64_t ns;unsigned active,reading,error,late,nread,expected;};
static uint32_t readreg(void *p,uint32_t region,uint32_t off){
 Model*m=(Model*)p;if(region)return 0;
 if(off==8)return (m->active?0x300:0)|(m->reading&&m->active?0x1802:0)|(m->error?4:0);
 if(off==12){if(++m->nread==m->expected){m->active=0;m->error=1;}return 0xa5;}
 return 0;
}
static void writereg(void*p,uint32_t region,uint32_t off,uint32_t val){
 Model*m=(Model*)p;if(region||off)return;
 if(val&0x100){m->active=1;m->reading=val&1;m->error=0;}
 if((val&0x200)&&!m->reading){m->active=0;if(m->late)m->error=1;}
}
static uint64_t now(void*p){return ((Model*)p)->ns+=1000;}
static int delay(void*,uint32_t){return 1;}
static LeoTouchState state(Model*m){LeoTouchState s={};s.ready=1;s.io.cookie=m;s.io.read=readreg;s.io.write=writereg;s.io.now_ns=now;s.io.delay_us=delay;s.io.poll_bound=1000;return s;}
int main(){
 Model m={};m.late=1;LeoTouchState s=state(&m);
 assert(write_enable_once(&s)==LEO_TOUCH_BUS_ERROR);assert(s.last_status&4);
 m=Model{};m.late=1;s=state(&m);uint8_t b=1;
 assert(auxiliary_write_once(&s,0x66,0x26,&b,1)==LEO_TOUCH_BUS_ERROR);assert(s.last_status&4);
 m=Model{};m.late=1;s=state(&m);
 assert(auxiliary_write_once(&s,0x26,8,0,0)==LEO_TOUCH_BUS_ERROR);
 m=Model{};s=state(&m);assert(write_enable_once(&s)==LEO_TOUCH_OK);
 m=Model{};s=state(&m);assert(auxiliary_write_once(&s,0x66,0x26,&b,1)==LEO_TOUCH_OK);
 m=Model{};m.expected=9;s=state(&m);uint8_t out[9]={};assert(read_once(&s,out,9)==LEO_TOUCH_OK);
 for(unsigned i=0;i<9;i++)assert(out[i]==0xa5);assert(m.error==1);
 return 0;
}'''
class TouchCompletion(unittest.TestCase):
 def test_final_write_nack_is_failure_but_read_terminal_nack_is_allowed(self):
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'test.cpp').write_text(CODE)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_irq_low_and_high_fallback_counters_follow_real_reads(self):
  self.assertIn('fallback_reads',(ROOT/'IOS7LeoTouchTransport.h').read_text(),'missing attention/fallback evidence')
  code=CODE[:CODE.index('int main()')].replace('unsigned active,reading,error,late,nread,expected;','unsigned active,reading,error,late,nread,expected,irqHigh;').replace('Model*m=(Model*)p;if(region)return 0;', 'Model*m=(Model*)p;if(region==LEO_TOUCH_GPIO1&&off==0x858)return m->irqHigh?(1U<<24):0;if(region)return 0;')+r"""
int main(){Model m={};m.irqHigh=1;m.expected=9;LeoTouchState s=state(&m);LeoTouchReport r;memset(&r,0x77,sizeof(r));
for(unsigned i=0;i<9;i++)assert(leo_touch_transport_poll(&s,&r)==0);
assert(s.polls==9&&s.reads==0&&s.irq_high==1&&s.irq_reads==0&&s.fallback_reads==0&&m.nread==0);
assert(leo_touch_transport_poll(&s,&r)==LEO_TOUCH_PROTOCOL);
assert(s.reads==1&&s.fallback_reads==1&&s.irq_reads==0&&m.nread==9);
for(unsigned i=0;i<sizeof(r);i++)assert(((uint8_t*)&r)[i]==0x77);
m=Model{};m.expected=9;s=state(&m);assert(leo_touch_transport_poll(&s,&r)==LEO_TOUCH_PROTOCOL);
assert(s.reads==1&&s.irq_high==0&&s.irq_reads==1&&s.fallback_reads==0);return 0;}
"""
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
