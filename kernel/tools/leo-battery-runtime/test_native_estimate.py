"""Exercise the production header with the same native-format input cases."""
from pathlib import Path
import subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parent
DRIVER=HERE.parents[1]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class NativeEstimateTests(unittest.TestCase):
 def test_production_model_live_discharge_stale_and_failure(self):
  header=DRIVER/'IOS6LeoBatteryEstimate.h'
  self.assertTrue(header.exists(),'kernel has no BB81100 estimate core')
  code=r'''
#include <assert.h>
#include "IOS6LeoBatteryEstimate.h"
int main(){
 LeoBatteryRuntime r={};leo_battery_reset(&r,LEO_BATTERY_PACK_BB81100_1230,60000000000ULL,120000000000ULL);
 LeoBatterySample s={};s.ns=1000000000ULL;s.valid=1;s.status=0x73;s.voltage_mv=3742;
 s.current_ma=-384;s.temp_adc=276;s.id_adc=137;s.acr_raw=18349;s.cable_known=1;s.identity_epoch=1;
 LeoBatteryEstimate a=leo_battery_feed(&r,&s,s.ns);assert(a.valid&&a.estimated&&!a.calibrated);
 assert(a.percent_001>0&&a.percent_001<9900&&a.capacity_mah<1230&&!a.charging_observed);
 s.ns+=30000000000ULL;s.acr_raw-=9;s.cable_raw=1;
 LeoBatteryEstimate b=leo_battery_feed(&r,&s,s.ns);assert(b.valid&&b.percent_001<a.percent_001&&!b.charging_observed);
 assert(!leo_battery_view(&r,s.ns+60000000001ULL).valid);
 s.ns+=30000000000ULL;s.result=-5;assert(!leo_battery_feed(&r,&s,s.ns).valid);
 s.ns+=30000000000ULL;s.result=0;s.acr_raw-=18;assert(leo_battery_feed(&r,&s,s.ns).valid);
 s.ns+=30000000000ULL;s.identity_epoch=2;assert(!leo_battery_feed(&r,&s,s.ns).valid);
 return 0;
}
'''
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
    '-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_production_publisher_clears_stale_estimates_and_never_sets_charge_control(self):
  source=(DRIVER/'IOS6LeoBatteryTelemetry.cpp').read_text()
  lo=source.index(' void publishEstimate(');hi=source.index(' static void tick(',lo)
  code=r"""
#include <assert.h>
#include <stdint.h>
#include <map>
#include <string>
#include "IOS6LeoBatteryEstimate.h"
struct Publisher {
 bool estimateVisible;
 std::map<std::string,uint64_t> values;
 void setProperty(const char *key,bool v){values[key]=v;}
 void setProperty(const char *key,unsigned long long v,unsigned){values[key]=v;}
 void removeProperty(const char *key){values.erase(key);}
"""+source[lo:hi]+r"""
};
int main(){
 LeoBatteryRuntime state={};leo_battery_reset(&state,0,1,1);
 assert(!leo_battery_feed(&state,0,0).valid&&!leo_battery_view(&state,0).valid);
 Publisher p;p.estimateVisible=false;LeoBatteryEstimate e={};
 e.valid=e.estimated=1;e.percent_001=4234;e.capacity_mah=520;
 e.temperature_model_01c=280;p.publishEstimate(e,1);
 assert(p.values["EstimatedPercentHundredths"]==4234);
 assert(p.values["EstimatedCapacityMilliampHours"]==520);
 assert(!p.values.count("IsCharging")&&!p.values.count("ExternalConnected"));
 assert(!p.values.count("ChargingObserved"));
 e.charging_known=1;e.charging_observed=0;p.publishEstimate(e,2);
 assert(p.values.count("ChargingObserved")&&!p.values["ChargingObserved"]);
 e.valid=0;e.reason=LEO_BATTERY_STALE;p.publishEstimate(e,3);
 assert(!p.estimateVisible&&!p.values["CapacityEstimateValid"]);
 for(const char *k:{"EstimatedPercentHundredths","EstimatedCapacityMilliampHours",
  "EstimatedTemperatureTenthsC","EstimateSampleNanoseconds","ChargingObserved","ChargingObservationKnown"})
  assert(!p.values.count(k));
 return 0;
}
"""
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
    '-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
