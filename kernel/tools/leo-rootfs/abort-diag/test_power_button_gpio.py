"""Actual GPIO poll routes debounced power outside its lock; native wire unchanged."""
from pathlib import Path
import subprocess,tempfile,unittest
D=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class PowerGPIOTests(unittest.TestCase):
 def test_native_edges_and_backpressure_keep_hardware_hook_outside_gpio_lock(self):
  s=(D/'IOS7LeoHIDTouch.cpp').read_text();body=s[s.index('void IOHIDEventService::pollButtons('):s.index('void IOHIDEventService::poll(void)')]
  self.assertTrue('ios6leo_physical_power_key(' in body,'physical GPIO does not yet apply real short-key blanking')
  code=r'''
#include <stdint.h>
#include <assert.h>
#include <vector>
#include "IOS6LeoButtonWire.h"
#include "IOS6LeoPowerButton.h"
struct S{uint32_t stable=0,rawMatrix=0,ready=1,errors=0;uint64_t lastSample=0;};
static bool held,valid=true;static uint32_t nextMask;static uint64_t ns=100000000;
static unsigned ticks;static std::vector<unsigned>edges;
static void IOLockLock(void*){assert(!held);held=true;}static void IOLockUnlock(void*){assert(held);held=false;}
static void IOLog(const char*,...){}
extern "C" void ios6leo_physical_power_key(uint32_t down,uint64_t time){assert(!held&&time==ns);edges.push_back(down);}
extern "C" void ios6leo_physical_power_tick(){assert(!held);++ticks;}
static int leo_buttons_poll(S*s,uint64_t now,uint32_t*out){assert(held);if(!valid)return 0;s->stable=nextMask;s->lastSample=now;*out=nextMask;return 1;}
typedef uint32_t UInt32;
static uint32_t leoLastPhysicalButtonUsage,leoPowerQueueDown,leoPowerQueueUp;
static uint64_t mach_absolute_time(){return ns;}
struct Q{bool fail=false;std::vector<LeoButtonPacket>events;unsigned readerHead(){return 0;}unsigned writerTail(){return 0;}bool enqueue(const void*p,unsigned n){assert(n==56);if(fail)return false;events.push_back(*(const LeoButtonPacket*)p);return true;}};
class IOHIDEventService{public:
 void*lock=(void*)1;Q actual,*queue=&actual;unsigned observedHead=0,readerLogs=0,buttonPolls=0,eventLogs=0,packetLogs=0,transferLogs=0;bool opened=true,buttonLastValid=false;S buttonState;
 LeoButtonPacket buttonLast={};LeoButtonFIFO buttonFIFO={};uint64_t buttonSampleAbsolute=0;
 static uint64_t nowNanoseconds(void*){return ns;}static uint32_t readRegister(void*,uint32_t,uint32_t){return ~0U;}uint64_t getRegistryEntryID(){return 7;}
 void pollButtons();
};
'''+body+r'''
static void sample(IOHIDEventService&s,unsigned mask){nextMask=mask;ns+=20000000;s.pollButtons();assert(!held);}
int main(){IOHIDEventService s;sample(s,2);assert(edges==std::vector<unsigned>{1});sample(s,2);assert(edges.size()==1);sample(s,0);assert((edges==std::vector<unsigned>{1,0}));sample(s,0);assert(s.actual.events.size()==2);assert(s.actual.events[0].usage==0x30&&s.actual.events[0].down==1&&s.actual.events[1].usage==0x30&&!s.actual.events[1].down);assert(leoPowerQueueDown==1&&leoPowerQueueUp==1);
 size_t n=edges.size();sample(s,1);sample(s,0);sample(s,0);assert(edges.size()==n); // Home untouched
 s.actual.fail=true;sample(s,2);sample(s,0);assert(edges.size()==n+2&&s.buttonFIFO.count==2);s.actual.fail=false;sample(s,0);assert(s.buttonFIFO.count==0); // hardware hook independent of native queue progress
 s.opened=false;n=edges.size();sample(s,2);sample(s,0);assert(edges.size()==n);
 s.opened=true;valid=false;sample(s,2);assert(edges.size()==n);assert(ticks>0);
 return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(D),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
