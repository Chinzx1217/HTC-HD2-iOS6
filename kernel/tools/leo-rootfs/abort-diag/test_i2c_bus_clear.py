"""Exercise real recovery with the phone's BUS_ACTIVE=0x2100 failure.
Register model substitutes only GPIO/I2C MMIO and completed ProcComm replies.
"""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
CODE=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <vector>
#include "IOS7LeoTouchTransport.h"
#include "leo_touch_bus_clear.h"
struct M{unsigned status=0x2100,out=0xa0,oe=0xb0,pulses=0,mux=0,rpcs=0,writes=0,failAt=0,restoreFail=0,stuck=0,clockLow=0,stuckStatus=0;bool low=false;std::vector<unsigned>cfgs,edges;};
static uint32_t rd(void*p,uint32_t r,uint32_t o){M&m=*(M*)p;if(!r&&o==8)return m.status;if(r==2&&o==0x80c)return m.out;if(r==2&&o==0x82c)return m.oe;if(r==2&&o==0x85c)return ((!m.clockLow&&!(m.oe&1U))?1U:0U)|((!m.stuck&&!(m.oe&2U))?2U:0U);assert(false);return 0;}
static void wr(void*p,uint32_t r,uint32_t o,uint32_t v){M&m=*(M*)p;assert(r==2);assert((o==0x80c||o==0x82c));++m.writes;if(o==0x80c){assert((v&~3U)==(m.out&~3U));m.out=v;}else{assert((v&~3U)==(m.oe&~3U));if((v&1)&&!(m.oe&1))m.low=true;if(!(v&1)&&(m.oe&1)&&m.low){++m.pulses;m.low=false;}if(!(v&2U)&&(m.oe&2U)&&!(v&1U)&&m.pulses&&!m.stuck&&!m.clockLow&&!m.stuckStatus)m.status=0;m.oe=v;m.edges.push_back(v&3U);}}
static int delay(void*,uint32_t u){assert(u==5||u==10||u==20||u==10000);return 1;}
static int rpc(void*p,uint32_t pin,uint32_t fn,uint32_t output,uint32_t drive){M&m=*(M*)p;assert(pin==95||pin==96);assert((fn==0&&output==1&&drive==0)||(fn==1&&output==0&&drive==3));m.cfgs.push_back((pin<<4)|fn);++m.rpcs;return (m.rpcs==m.failAt||(fn==1&&m.restoreFail))?-4:0;}
static int run(M&m){LeoTouchBusClearIO io={&m,rd,wr,delay,rpc};return leo_touch_bus_clear(&io);}
int main(){
 M m;assert(run(m)==0);assert(m.pulses>=1&&m.pulses<=9&&m.cfgs.size()==4&&m.cfgs[0]==(95U<<4)&&m.cfgs[1]==(96U<<4)&&m.cfgs[2]==((95U<<4)|1)&&m.cfgs[3]==((96U<<4)|1));assert(m.out==0xa0&&m.oe==0xb0);assert(m.edges.size()>=6&&m.edges[1]==1U&&m.edges[2]==3U&&m.edges[3]==2U&&m.edges[4]==0U);
 m=M{};m.status=0;assert(run(m)==0&&m.rpcs==0&&m.writes==0);
 m=M{};m.stuck=1;assert(run(m)<0&&m.pulses==9&&m.cfgs.size()==4);
 m=M{};m.stuckStatus=1;assert(run(m)==LEO_TOUCH_TIMEOUT&&m.cfgs.size()==4);
 m=M{};m.clockLow=1;assert(run(m)<0&&m.pulses<=9&&m.cfgs.size()==4);
 for(unsigned at=1;at<=2;++at){m=M{};m.failAt=at;assert(run(m)<0);assert(m.cfgs[m.cfgs.size()-2]==((95U<<4)|1)&&m.cfgs.back()==((96U<<4)|1));}
 m=M{};m.restoreFail=1;assert(run(m)==LEO_TOUCH_GPIO_ERROR);assert(!(m.oe&3U));
 puts("BUS_ACTIVE0x2100: Linux GPIO95/96 clear, idle readback, bounded pulses and all mux failure paths PASS");
}
'''
class I2CBusClear(unittest.TestCase):
 def test_real_gpio_bus_clear_is_bounded_and_restores_i2c_mux(self):
  self.assertTrue((ROOT/'leo_touch_bus_clear.h').exists(),'missing Linux-derived bus recovery')
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'case.cpp').write_text(CODE)
   subprocess.run(['c++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(ROOT),str(p/'case.cpp'),'-o',str(p/'case')],check=True)
   subprocess.run([str(p/'case')],check=True)
 def test_actual_transport_retries_quarantine_and_never_fakes_the_failed_transfer(self):
  self.assertIn('recover_bus',(ROOT/'IOS7LeoTouchTransport.h').read_text(),'no recovery boundary in production transport')
  code=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "leo_touch_transport.c"
struct M {uint32_t status=0x2100,word=0,words=0,repairs=0;uint64_t now=1000000000;int stuck=0;};
static uint32_t rd(void*p,uint32_t r,uint32_t o){M&m=*(M*)p;if(r)return 0;if(o==8)return m.status;return 0;}
static void wr(void*p,uint32_t r,uint32_t o,uint32_t v){M&m=*(M*)p;assert(r==0&&o==0);++m.words;m.word=v;if(v&0x100)m.status=0x300;if(v&0x200)m.status=0;}
static uint64_t now(void*p){return ((M*)p)->now+=100000;}
static int delay(void*p,uint32_t u){((M*)p)->now+=(uint64_t)u*1000;return 1;}
static int repair(void*p){M&m=*(M*)p;++m.repairs;if(m.stuck)return LEO_TOUCH_TIMEOUT;m.status=0;return 0;}
static LeoTouchState state(M&m){LeoTouchState s={};s.ready=1;s.io={&m,rd,wr,now,delay,4096,repair};s.id_word=0x55555555;return s;}
int main(){M m;LeoTouchState s=state(m);uint8_t off=0;
 assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_TIMEOUT);
 assert(!s.ready&&m.words==0&&m.repairs==0); // failed attempt remains failed
 assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==0&&s.ready&&m.repairs==1&&m.words==3);
 m.status=0x2100;assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_TIMEOUT);
 assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_NOT_READY&&m.repairs==1); // idle readmission must not reset cooldown
 m.now+=1000000000;assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==0&&m.repairs==2);
 m.now+=61000000000;assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==0);
 assert(s.bus_recovery_attempts==0); // real acknowledged progress after healthy window
 m=M{};m.stuck=1;s=state(m);assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)<0);
 assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_NOT_READY&&m.repairs==1);
 for(unsigned i=0;i<50;++i)assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_NOT_READY);
 assert(m.repairs==1&&m.words==0);
 for(unsigned i=0;i<10;++i){m.now+=1000000000;assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_NOT_READY);}
 assert(m.repairs==3&&m.words==0&&!s.ready);
 m=M{};s=LeoTouchState{};s.io={&m,rd,wr,now,delay,4096,repair};assert(leo_touch_aux_write(&s,0x66,0x26,&off,1)==LEO_TOUCH_NOT_READY&&m.repairs==0);
 puts("actual quarantined bus: failed call preserved, subsequent native wake recovers, retry cooldown/budget and uninitialized denial PASS");
}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'case.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'case.cpp'),'-o',str(p/'case')],check=True)
   subprocess.run([str(p/'case')],check=True)
 def test_stalled_poll_yields_cpu_but_keeps_deadline_and_clock_failures(self):
  code=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "leo_touch_transport.c"
struct M {uint64_t now=1;unsigned yields=0,fail=0;};
static uint32_t rd(void*,uint32_t,uint32_t){return 0x2100;}
static void wr(void*,uint32_t,uint32_t,uint32_t){assert(false);}
static uint64_t now(void*p){return ((M*)p)->now+=1000;}
static int delay(void*p,uint32_t u){M&m=*(M*)p;assert(u>=2000);++m.yields;m.now+=(uint64_t)u*1000;return !m.fail;}
int main(){M m;LeoTouchState s={};s.io={&m,rd,wr,now,delay,4096,0};s.transfer_start_ns=1;
 assert(wait_status(&s,1,0x100,0,0)==LEO_TOUCH_TIMEOUT);assert(m.yields>0);assert(m.now<23000000);
 m=M{};m.fail=1;s.transfer_start_ns=1;assert(wait_status(&s,1,0x100,0,0)==LEO_TOUCH_CLOCK_ERROR&&m.yields==1);
 puts("actual stuck I2C wait yields CPU, retains20ms deadline, poll bound and clock failure PASS");}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'case.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'case.cpp'),'-o',str(p/'case')],check=True)
   r=subprocess.run([str(p/'case')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
