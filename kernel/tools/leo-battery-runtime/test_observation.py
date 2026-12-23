from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
DRIVER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class ObservationTests(unittest.TestCase):
 def test_actual_model_sessions_confirmation_gap_and_saturation(self):
  self.assertTrue((DRIVER/'IOS6LeoBatteryObservation.h').exists(),'observation recovery contract is absent')
  code=r'''#include <assert.h>
#include "IOS6LeoBatteryObservation.h"
int main(){
 LeoBatteryObservation o={};const uint64_t sec=1000000000ULL;
 leo_battery_observation_reset(&o,LEO_BATTERY_PACK_BB81100_1230,60*sec,120*sec);
 LeoBatterySample s={};s.ns=100*sec;s.valid=1;s.status=0x73;s.voltage_mv=3755;
 s.current_ma=-383;s.temp_adc=279;s.id_adc=138;s.acr_raw=65527;s.cable_known=1;
 assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;LeoBatteryEstimate e=leo_battery_observation_feed(&o,&s,s.ns);
 assert(e.valid&&e.estimated&&!e.calibrated);uint64_t epoch=o.epoch;uint32_t oldpercent=e.percent_001;
 assert(!leo_battery_observation_feed(&o,0,s.ns).valid);
 assert(!leo_battery_observation_view(&o,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;e=leo_battery_observation_feed(&o,&s,s.ns);assert(e.valid);

 assert(!leo_battery_observation_view(&o,s.ns+60*sec+1).valid);
 // Real log observation gap is not bridged with an invented intermediate reading.
 s.ns+=133*sec;s.acr_raw-=34;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 assert(o.epoch>epoch);
 s.ns+=30*sec;s.acr_raw-=8;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;s.voltage_mv=4000;
 e=leo_battery_observation_feed(&o,&s,s.ns);assert(e.valid&&e.percent_001>oldpercent);
 assert(o.model.anchor_acr==s.acr_raw); // New independent KADC estimate, not old absolute ACR/SOC.
 s.ns+=30*sec;s.result=-5;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.result=0;s.acr_raw-=16;assert(leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw=65535;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw=20000;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.acr_raw-=8;assert(leo_battery_observation_feed(&o,&s,s.ns).valid);
 // Failed confirmation and duplicate/reversed time never count as fresh polls.
 leo_battery_observation_reset(&o,LEO_BATTERY_PACK_BB81100_1230,60*sec,120*sec);
 assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.result=-5;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;s.result=0;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 s.ns+=30*sec;assert(leo_battery_observation_feed(&o,&s,s.ns).valid);
 // Never reopen an unselected profile or wrap a session token.
 leo_battery_observation_reset(&o,0,60*sec,120*sec);
 assert(!leo_battery_observation_feed(&o,&s,s.ns).valid);
 leo_battery_observation_reset(&o,1,60*sec,120*sec);o.epoch=~uint64_t(0);
 o.active=1;o.model.latched_reason=LEO_BATTERY_DISCONTINUITY;
 assert(!leo_battery_observation_feed(&o,&s,s.ns).valid&&o.epoch==~uint64_t(0));
 return 0;
}
'''
  with tempfile.TemporaryDirectory()as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
