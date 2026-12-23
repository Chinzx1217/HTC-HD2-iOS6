#include <stdio.h>
#include <inttypes.h>
#include "../../xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoBatteryEstimate.h"
int main() {
 LeoBatteryRuntime state={};char op;
 while(scanf(" %c",&op)==1) {
  if(op=='R') { unsigned pack;uint64_t age,gap;
   if(scanf("%u %" SCNu64 " %" SCNu64,&pack,&age,&gap)!=3)return 2;
   leo_battery_reset(&state,pack,age,gap);continue;
  }
  if(op=='K') {unsigned mv,adc;int ma;
   if(scanf("%u %d %u",&mv,&ma,&adc)!=3)return 2;
   printf("%d\n",leo_battery_kadc(mv,ma,adc));continue;
  }
  uint64_t now;LeoBatteryEstimate e={};
  if(op=='V') {if(scanf("%" SCNu64,&now)!=1)return 2;e=leo_battery_view(&state,now);}
  else if(op=='S') {
   LeoBatterySample s={};
   if(scanf("%" SCNu64 " %" SCNu64 " %d %u %u %u %d %u %u %u %u %u %" SCNu64,
    &now,&s.ns,&s.result,&s.valid,&s.status,&s.voltage_mv,&s.current_ma,
    &s.temp_adc,&s.id_adc,&s.acr_raw,&s.cable_known,&s.cable_raw,&s.identity_epoch)!=13)return 2;
   e=leo_battery_feed(&state,&s,now);
  } else return 2;
  printf("%u %u %u %u %d %d %u %u %u %u %u %u %u\n",
   e.valid,e.reason,e.percent_001,e.capacity_mah,e.direction,e.temperature_model_01c,
   e.charging_known,e.charging_observed,e.cable_known,e.cable_raw,
   e.calibrated,e.fully_charged_known,e.estimated);
 }
 return 0;
}
