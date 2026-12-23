#include <stdio.h>
#include <inttypes.h>
#include "leo_battery_capture.h"
int main() {
 LeoBatteryCaptureQueue q;leo_battery_capture_reset(&q);char op;
 while(scanf(" %c",&op)==1) {
  if(op=='R') {leo_battery_capture_reset(&q);continue;}
  if(op=='P') {
   LeoBatteryCaptureSample s={};
   if(scanf("%" SCNu64 " %d %u %u %u %d %u %u %u %u %u",
    &s.ns,&s.result,&s.valid,&s.status,&s.voltage_mv,&s.current_ma,
    &s.temp_adc,&s.id_adc,&s.acr_raw,&s.cable_known,&s.cable_raw)!=11)return 2;
   printf("P %d\n",leo_battery_capture_publish(&q,&s));
  } else if(op=='V') {
   LeoBatteryCaptureRecord r={};bool have=leo_battery_capture_peek(&q,&r);
   printf("V %u %u %u %u %u %u %" PRIu64 " %d %u %u %u %d %u %u %u %u %u\n",
    (unsigned)have,r.version,r.sequence,r.reasons,r.dropped_total,r.dropped_saturated,
    r.sample.ns,r.sample.result,r.sample.valid,r.sample.status,r.sample.voltage_mv,
    r.sample.current_ma,r.sample.temp_adc,r.sample.id_adc,r.sample.acr_raw,
    r.sample.cable_known,r.sample.cable_raw);
  } else if(op=='A') {unsigned sequence;if(scanf("%u",&sequence)!=1)return 2;
   printf("A %u\n",(unsigned)leo_battery_capture_commit(&q,sequence));
  } else if(op=='D') { /* Test-only overflow setup; no production setter. */
   if(scanf("%u %u",&q.dropped_total,&q.dropped_saturated)!=2)return 2;
  } else return 2;
 }
 return 0;
}
