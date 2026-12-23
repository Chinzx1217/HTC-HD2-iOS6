from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
D=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class BatteryCaptureIntegration(unittest.TestCase):
 def test_actual_irq_wrappers_and_postquota_drain(self):
  src=(D/'IOS6LeoBatteryTelemetry.cpp').read_text()
  self.assertIn('/* RUN40 raw capture wrappers begin */',src)
  wrappers=src.split('/* RUN40 raw capture wrappers begin */')[1].split('/* RUN40 raw capture wrappers end */')[0]
  logger=(D/'IOS7LeoSDLogger.cpp').read_text()
  start=logger.index('bool IOS7LeoSDLogger::observeBattery(')
  body=logger[start:logger.index('bool IOS7LeoSDLogger::observe(',start)]
  self.assertEqual((D/'IOS6LeoBatteryCapture.h').read_bytes(),(ROOT/'tools/leo-battery-runtime/leo_battery_capture.h').read_bytes())
  self.assertIn('ios6leo_battery_capture_publish(&capture);',src)
  run=logger[logger.index('void IOS7LeoSDLogger::run()'):]
  self.assertLess(run.index('observeBattery('),run.index('if(next>=LEO_LOG_SECTORS-256U){'))
  head=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <string>
#include <vector>
#include "IOS6LeoBatteryCapture.h"
typedef bool boolean_t;
#define FALSE false
static bool irq=true;
static bool ml_set_interrupts_enabled(bool enable){bool old=irq;irq=enable;return old;}
#define OSMemoryBarrier() do{}while(0)
'''
  shim=r'''
#define LEO_LOG_PAYLOAD 436U
#define kIOReturnNoSpace -1
#define kIOReturnError -2
class IOS7LeoSDLogger{public:int result=0,loggerState=0;enum{Failed=1};bool fail=false;std::vector<std::string> lines;
 bool appendObservation(uint8_t*p,uint32_t n,uint8_t*){assert(irq&&n<436U);if(fail)return false;lines.emplace_back((char*)p,n);return true;}
 bool observeBattery(bool&,uint8_t*,uint8_t[512]);};
'''
  tail=r'''
int main(){IOS7LeoSDLogger l;bool noted=false;uint8_t payload[436],sector[512];
 LeoBatteryCaptureSample r={};r.ns=737000000000ULL;r.valid=1;r.status=0x73;r.voltage_mv=3760;r.current_ma=-300;r.temp_adc=1040;r.id_adc=136;r.acr_raw=60000;r.cable_known=1;
 ios6leo_battery_capture_publish(&r);assert(irq);
 l.fail=true;assert(!l.observeBattery(noted,payload,sector)&&l.lines.empty());
 LeoBatteryCaptureRecord rec={};assert(ios6leo_battery_capture_peek(&rec)&&rec.sequence==1);assert(irq);
 l.fail=false;assert(l.observeBattery(noted,payload,sector)&&l.lines.size()==1);
 assert(l.lines[0].find("ACR=60000")!=std::string::npos&&l.lines[0].find("MA=-300")!=std::string::npos&&l.lines[0].find("NS=737000000000")!=std::string::npos);
 assert(!ios6leo_battery_capture_peek(&rec));
 irq=false;r.ns++;r.cable_raw=1;r.current_ma=200;r.acr_raw++;ios6leo_battery_capture_publish(&r);assert(!irq);assert(ios6leo_battery_capture_peek(&rec)&&!irq&&rec.sample.cable_raw==1);assert(ios6leo_battery_capture_commit(rec.sequence)&&!irq);irq=true;
 for(unsigned i=0;i<40;i++){r.ns++;r.cable_raw^=1U;ios6leo_battery_capture_publish(&r);assert(l.observeBattery(noted,payload,sector));}
 for(unsigned i=0;i<30;i++)assert(l.observeBattery(noted,payload,sector));
 assert(noted&&l.lines.size()==16); /* second queued record consumed directly:15 events+one drop summary */
 assert(!ios6leo_battery_capture_peek(&rec)&&rec.dropped_total>0);
 memset(&r,255,sizeof(r));r.ns++;ios6leo_battery_capture_publish(&r);assert(l.observeBattery(noted,payload,sector)&&l.lines.size()==16);
 return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.cpp').write_text(head+wrappers+shim+body+tail)
   subprocess.run(['c++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(D),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
