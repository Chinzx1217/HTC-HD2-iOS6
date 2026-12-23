from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class TouchIRQLogger(unittest.TestCase):
 def test_stalled_contact_still_records_finite_later_irq_snapshots(self):
  s=(ROOT/'IOS7LeoSDLogger.cpp').read_text()
  self.assertIn('bool IOS7LeoSDLogger::appendTouchIRQ(',s,'missing independently scheduled IRQ evidence')
  body=s[s.index('bool IOS7LeoSDLogger::appendTouchIRQ('):s.index('bool IOS7LeoSDLogger::observeGraphicsRejections(')]
  code=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <assert.h>
#include "IOS7LeoTouchObservation.h"
#define LEO_LOG_PAYLOAD 436U
#define kIOReturnNoSpace -1
static uint64_t tick;static LeoTouchObservation sample;
static uint64_t log_now_ns(){return tick;}
extern "C" uint32_t ios7leo_touch_observe(LeoTouchObservation*out){*out=sample;return 1;}
class IOS7LeoSDLogger {public:
 uint64_t startNs=100;int result=0,loggerState=0;enum{Failed=2};bool fail=false;std::vector<std::string> lines;
 bool appendObservation(uint8_t*p,uint32_t n,uint8_t*){assert(n<436);if(fail)return false;lines.emplace_back((char*)p,n);return true;}
 bool appendTouchIRQ(const LeoTouchObservation&,unsigned,uint8_t*,uint8_t[512]);
 bool observeTouch(bool[5],uint32_t&,uint8_t*,uint8_t[512]);
};
'''+body+r'''
int main(){IOS7LeoSDLogger l;bool logged[5]={};uint32_t stage=0;uint8_t payload[436],sector[512];sample.version=IOS7_LEO_TOUCH_OBSERVATION_VERSION;sample.known=sample.init_valid=sample.init_ready=1;
 tick=100;assert(l.observeTouch(logged,stage,payload,sector));assert(logged[0]&&!logged[1]&&stage==0);
 sample.polls=200;sample.skips=200;sample.reads=20;sample.irq_high=1;sample.fallback_reads=20;
 tick=5000000100ULL;assert(l.observeTouch(logged,stage,payload,sector));assert(stage==1);
 bool found=false;for(auto &x:l.lines)if(x.find("K=5 ")!=std::string::npos&&x.find("GPIO92_HIGH=1")!=std::string::npos&&x.find("FALLBACK_READS=20")!=std::string::npos)found=true;assert(found);
 tick=30000000100ULL;assert(l.observeTouch(logged,stage,payload,sector));assert(stage==2);
 tick=120000000100ULL;assert(l.observeTouch(logged,stage,payload,sector));assert(stage==3);size_t n=l.lines.size();
 tick=600000000100ULL;assert(l.observeTouch(logged,stage,payload,sector));assert(l.lines.size()==n);
 IOS7LeoSDLogger e;bool all[5]={true,true,true,true,true};uint32_t no=0;e.fail=true;assert(!e.observeTouch(all,no,payload,sector));assert(no==0);
 return 0;}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
