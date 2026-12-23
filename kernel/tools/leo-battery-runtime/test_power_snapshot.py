from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
DRIVER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class PowerSnapshotTests(unittest.TestCase):
 def test_real_snapshot_validity_power_semantics_and_freshness(self):
  self.assertTrue((DRIVER/'IOS6LeoBatteryPowerSnapshot.h').exists(),'native power snapshot contract is absent')
  code=r'''#include <assert.h>
#include "IOS6LeoBatteryPowerSnapshot.h"
int main(){
 LeoBatteryEstimate e={};e.valid=e.estimated=1;e.capacity_mah=615;e.percent_001=5000;
 LeoBatterySample s={};s.ns=1000000000ULL;s.valid=1;s.status=0x73;s.voltage_mv=3755;
 s.current_ma=-383;s.temp_adc=279;s.id_adc=138;s.acr_raw=65527;s.cable_known=1;s.identity_epoch=1;
 const uint64_t age=60000000000ULL;
 LeoBatteryRuntime model={};leo_battery_reset(&model,LEO_BATTERY_PACK_BB81100_1230,age,2*age);
 assert(!leo_battery_view(&model,s.ns).valid);
 LeoBatteryEstimate actual=leo_battery_feed(&model,&s,s.ns);
 assert(actual.valid&&leo_battery_power_snapshot(&actual,&s,s.ns,age).valid);

 LeoBatteryPowerSnapshot p=leo_battery_power_snapshot(&e,&s,s.ns,age);
 assert(p.valid&&p.capacity_mah==615&&p.max_capacity_mah==1230&&p.voltage_mv==3755);
 assert(p.current_ma==-383&&!p.external_connected&&!p.charging&&p.estimated&&!p.fully_charged_known);
 assert(leo_battery_power_available(&p,s.ns+age));assert(!leo_battery_power_available(&p,s.ns+age+1));
 assert(!leo_battery_power_available(&p,s.ns-1));
 // Cable presence must not be misrepresented as either confirmed external supply or charging.
 s.cable_raw=1;e.charging_known=1;e.charging_observed=0;
 assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 s.current_ma=45;e.direction=1;e.charging_known=1;e.charging_observed=1;
 p=leo_battery_power_snapshot(&e,&s,s.ns,age);assert(p.valid&&p.external_connected&&p.charging);
 assert(!p.fully_charged_known&&p.capacity_mah<1230);
 s.current_ma=0;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 s.current_ma=45;s.cable_known=0;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 s.cable_known=1;s.result=-5;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 s.result=0;s.valid=0;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 s.valid=1;assert(!leo_battery_power_snapshot(&e,&s,s.ns+age+1,age).valid);
 s.ns=~uint64_t(0)-20;p=leo_battery_power_snapshot(&e,&s,s.ns,age);
 assert(p.valid&&leo_battery_power_available(&p,~uint64_t(0)));
 e.valid=0;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 e.valid=1;e.capacity_mah=1231;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 e.capacity_mah=615;e.percent_001=10000;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 e.percent_001=5000;e.estimated=0;assert(!leo_battery_power_snapshot(&e,&s,s.ns,age).valid);
 assert(!leo_battery_power_snapshot(0,&s,s.ns,age).valid);
 assert(!leo_battery_power_snapshot(&e,0,s.ns,age).valid);
 return 0;
}
'''
  with tempfile.TemporaryDirectory()as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
