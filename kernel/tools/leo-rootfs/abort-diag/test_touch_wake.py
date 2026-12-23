from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class TouchWakeTests(unittest.TestCase):
 def compile_run(self,code,extra=()):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code)
   objects=[]
   for i,source in enumerate(extra):
    obj=p/f'transport{i}.o';subprocess.run(['cc','-std=c99','-fsanitize=address,undefined','-I',str(ROOT),'-c',source,'-o',str(obj)],check=True);objects.append(str(obj))
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(ROOT),str(p/'test.cpp'),*objects,'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_power_transitions_and_followup_survive_early_and_button_quotas(self):
  s=(ROOT/'IOS7LeoSDLogger.cpp').read_text()
  self.assertTrue('bool IOS7LeoSDLogger::observeTouchWake(' in s,'no late power-correlated touch snapshot')
  state=s[s.index('struct LeoTouchWakeState'):s.index('class IOS7LeoSDLogger')]
  body=s[s.index('bool IOS7LeoSDLogger::observeTouchWake('):s.index('void IOS7LeoSDLogger::run()')]
  code=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <string>
#include <vector>
#include "IOS7LeoTouchObservation.h"
#include "IOS6LeoPowerObservation.h"
#define LEO_LOG_PAYLOAD 436U
#define kIOReturnNoSpace -1
static uint64_t tick;static LeoTouchObservation sample;static LeoPowerObservation power;static bool busy;
static uint64_t log_now_ns(){return tick;}
extern "C" uint32_t ios7leo_touch_observe(LeoTouchObservation*out){*out=sample;return !busy;}
extern "C" void ios6leo_backlight_observe(LeoPowerObservation*out){*out=power;}
'''+state+r'''
class IOS7LeoSDLogger {public:
 int result=0,loggerState=0;enum{Failed=2};unsigned attempts=0,failAt=0;std::vector<std::string> lines;
 bool appendObservation(uint8_t*p,uint32_t n,uint8_t*){assert(n<436);if(++attempts==failAt)return false;lines.emplace_back((char*)p,n);return true;}
 bool observeTouchWake(LeoTouchWakeState&,uint8_t*,uint8_t[512]);
};
'''+body+r'''
int main(){IOS7LeoSDLogger l;LeoTouchWakeState w={};uint8_t payload[436],sector[512];
 sample.version=IOS7_LEO_TOUCH_OBSERVATION_VERSION;sample.known=sample.init_ready=sample.opened=1;
 sample.client_pid=13;sample.pending=1;sample.queue_failures=17;sample.reader_head=228;sample.writer_tail=4104;sample.transport_result=-4;sample.transport_diagnostic=0x04000308;sample.transport_status=0x308;sample.aux_calls=9;sample.aux_target=0x66;sample.aux_result=-7;
 power.available=1;power.power1_requests=1;tick=100;
 assert(l.observeTouchWake(w,payload,sector)&&l.lines.empty());
 tick=737000000000ULL;power.power0_requests=1;assert(l.observeTouchWake(w,payload,sector));assert(w.pairs==1&&l.lines.size()==2);
 assert(l.lines[0].find("P0=1 P1=1")!=std::string::npos&&l.lines[0].find("PEND=1")!=std::string::npos);
 assert(l.lines[1].find("RESULT=-4")!=std::string::npos&&l.lines[1].find("DIAG=04000308")!=std::string::npos&&l.lines[1].find("STATUS=00000308")!=std::string::npos&&l.lines[1].find("AUX=9/66/-7")!=std::string::npos);
 tick=738999999999ULL;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==1);
 tick=739000000000ULL;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==2);assert(l.lines[2].find("K=1")!=std::string::npos);
 tick=757000000000ULL;power.power1_requests=2;busy=true;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==2);busy=false;
 power.available=2;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==2);power.available=1;
 assert(l.observeTouchWake(w,payload,sector)&&w.pairs==3);tick+=2000000000ULL;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==4);
 ++power.power0_requests;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==5);++tick;++power.power1_requests;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==6);
 tick+=1999999999ULL;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==6);++tick;assert(l.observeTouchWake(w,payload,sector)&&w.pairs==7);
 while(w.pairs<12){++power.power0_requests;++tick;assert(l.observeTouchWake(w,payload,sector));}
 size_t n=l.lines.size();tick+=900000000000ULL;++power.power1_requests;assert(l.observeTouchWake(w,payload,sector)&&l.lines.size()==n&&n==24);
 IOS7LeoSDLogger e;LeoTouchWakeState f={};assert(e.observeTouchWake(f,payload,sector));++power.power0_requests;e.failAt=2;
 assert(!e.observeTouchWake(f,payload,sector)&&f.pairs==0&&e.lines.size()==1);
 IOS7LeoSDLogger m;LeoTouchWakeState z={};memset(&sample,0xff,sizeof(sample));sample.version=IOS7_LEO_TOUCH_OBSERVATION_VERSION;sample.transport_result=sample.aux_result=INT32_MIN;power.power0_requests=UINT32_MAX-1;power.power1_requests=UINT32_MAX;tick=UINT64_MAX-1;assert(m.observeTouchWake(z,payload,sector));++power.power0_requests;assert(m.observeTouchWake(z,payload,sector)&&m.lines.size()==2);
 // QEMU observation: native brightness can switch off/on while P0/P1 stay
 // unchanged. Capture binary light transitions, without sampling every fade.
 IOS7LeoSDLogger b;LeoTouchWakeState light={};memset(&sample,0,sizeof(sample));power.state_flags=3;power.requested_level=power.applied_level=512;tick=900000000000ULL;
 assert(b.observeTouchWake(light,payload,sector)&&b.lines.empty());
 power.requested_level=power.applied_level=0;tick+=1000000ULL;
 assert(b.observeTouchWake(light,payload,sector)&&light.pairs==1&&b.lines.size()==2);
 power.requested_level=512;tick+=1000000ULL;
 assert(b.observeTouchWake(light,payload,sector)&&light.pairs==2); // failed wake still requested
 power.requested_level=256;tick+=1000000ULL;
 assert(b.observeTouchWake(light,payload,sector)&&light.pairs==2); // nonzero fade does not consume
 power.applied_level=256;tick+=1000000ULL;
 assert(b.observeTouchWake(light,payload,sector)&&light.pairs==3);
 return 0;}
'''
  self.compile_run(code)
 def test_native_publication_captures_real_c_transport_error_without_more_bus_io(self):
  h=(ROOT/'IOS7LeoTouchObservation.h').read_text()
  self.assertTrue('transport_result' in h,'transport result absent from RAM observation')
  s=(ROOT/'IOS7LeoHIDTouch.cpp').read_text()
  microp=s[s.index('int IOHIDEventService::micropWrite('):s.index('extern "C" int ios6leo_hardware_backlight(')]
  accessor=s[s.index('extern "C" uint32_t ios7leo_touch_observe('):s.index('static void leo_touch_inc(')]
  snapshot=s[s.index('void IOHIDEventService::publishSnapshot('):s.index('void IOHIDEventService::notePublished(')]
  code=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "IOS7LeoTouchTransport.h"
#include "IOS7LeoTouchObservation.h"
#include "IOS6LeoBacklightProtocol.h"
#define OSMemoryBarrier() do {} while(0)
static unsigned leo_touch_observer_guard,leo_touch_observer_unknown,leo_touch_observer_loss;static LeoTouchObservation leo_touch_observer_state;
static bool OSCompareAndSwap(unsigned old,unsigned next,volatile unsigned*p){if(*p!=old)return false;*p=next;return true;}
static void leo_touch_observer_lost(){}static void leo_touch_inc(unsigned*p){if(*p!=UINT32_MAX)++*p;}
static void IOLockLock(void*){}static void IOLockUnlock(void*){}
struct Queue {unsigned readerHead(){return 228;}unsigned writerTail(){return 456;}};
class IOHIDEventService {public:
 bool buttons=false,opened=true,pending=true;void*lock=0;Queue actual,*queue=&actual;LeoTouchState state={};
 unsigned initValid=1,initResult=0,published=1,clientPID=13,mapCalls=1,notificationCalls=1,enqueued=2,downEvents=1,moveEvents=1,upEvents=0,queueFailures=7,readerProgress=1,auxCalls=0,auxTarget=0;int auxResult=0;
 static int micropWrite(void*,uint32_t,const uint8_t*,uint32_t);int setHardwareBacklight(uint32_t);int readHardwareGauge(uint8_t*,uint8_t*);void publishSnapshot();
};
struct Bus {unsigned reads=0,writes=0;uint64_t now=0;};
static uint32_t rd(void*c,uint32_t region,uint32_t off){Bus*b=(Bus*)c;++b->reads;return region==0&&off==8?8:0;}
static void wr(void*c,uint32_t,uint32_t,uint32_t){++((Bus*)c)->writes;}
static uint64_t now(void*c){return ++((Bus*)c)->now;}
static int delay(void*,uint32_t){return 1;}
'''+accessor+microp+snapshot+r'''
int main(){IOHIDEventService s;Bus bus;s.state.io={&bus,rd,wr,now,delay,4096};s.state.ready=1;
 assert(s.setHardwareBacklight(512)==-4);assert(bus.writes==0);unsigned reads=bus.reads;
 assert(leo_touch_observer_state.version==3&&sizeof(LeoTouchObservation)==168);
 LeoTouchObservation out={};out.version=2;assert(!ios7leo_touch_observe(&out));out.version=3;assert(ios7leo_touch_observe(&out)&&out.pending==1);assert(bus.reads==reads);
 assert(leo_touch_observer_state.aux_calls==1&&leo_touch_observer_state.aux_target==0x66&&leo_touch_observer_state.aux_result==-4);
 assert(leo_touch_observer_state.transport_diagnostic==0x02000008&&leo_touch_observer_state.transport_status==8);
 LeoTouchReport report={};s.state.irq_high=0;s.state.high_polls=9;
 // Exercise actual C poll, then the actual native RAM publication.
 assert(leo_touch_transport_poll(&s.state,&report)==-4);reads=bus.reads;s.publishSnapshot();assert(bus.reads==reads);
 assert(leo_touch_observer_state.transport_result==-4&&leo_touch_observer_state.transport_errors==1);
 assert(leo_touch_observer_state.opened==1&&leo_touch_observer_state.pending==1&&leo_touch_observer_state.reader_head==228&&leo_touch_observer_state.writer_tail==456);
 uint8_t status=0x71,raw[10];memset(raw,0x71,10);assert(s.readHardwareGauge(&status,raw)==-4);assert(status==0x71&&raw[0]==0x71&&bus.writes==0);
 assert(leo_touch_observer_state.aux_target==0x26&&leo_touch_observer_state.aux_result==-4&&leo_touch_observer_state.aux_calls==2);
 return 0;}
'''
  self.compile_run(code,(str(ROOT/'leo_touch_transport.c'),))
if __name__=='__main__':unittest.main()
