#ifndef IOS6_LEO_BATTERY_OBSERVATION_H
#define IOS6_LEO_BATTERY_OBSERVATION_H
#include "IOS6LeoBatteryEstimate.h"
/* An observation epoch, NOT an authenticated pack identity. User explicitly
 * selected BB81100. Loss of continuity discards the entire relative-ACR anchor.
 * Three fresh, ordered, mutually consistent completed polls permit a NEW
 * voltage/load KADC estimate. No old SOC, absolute ACR or temperature safety
 * calibration is carried across that boundary; no hardware is written.
 * Confirmation count and age/gap are observation policy, not hardware limits. */
enum { LEO_OBSERVATION_CONFIRMING=7,LEO_OBSERVATION_CONFIRMATIONS=3 };
struct LeoBatteryObservation {
 LeoBatteryRuntime model;
 uint64_t epoch;
 uint32_t selected,candidates,active,exhausted,reason;
 uint64_t max_age_ns,max_gap_ns;
};
static void leo_battery_observation_reset(LeoBatteryObservation *o,uint32_t selected,
 uint64_t max_age_ns,uint64_t max_gap_ns) {
 LeoBatteryObservation empty={};*o=empty;o->selected=selected;o->epoch=1;
 o->max_age_ns=max_age_ns;o->max_gap_ns=max_gap_ns;o->reason=LEO_OBSERVATION_CONFIRMING;
 leo_battery_reset(&o->model,selected,max_age_ns,max_gap_ns);
}
static LeoBatteryEstimate leo_battery_observation_feed(LeoBatteryObservation *o,
 const LeoBatterySample *sample,uint64_t now) {
 if(o->exhausted)return leo_battery_unknown(LEO_BATTERY_DISCONTINUITY);
 if(!sample){LeoBatteryEstimate e=leo_battery_feed(&o->model,0,now);o->reason=e.reason;if(!o->active)o->candidates=0;return e;}
 LeoBatterySample s=*sample;s.identity_epoch=o->epoch;
 if(o->active){
  LeoBatteryEstimate e=leo_battery_feed(&o->model,&s,now);o->reason=e.reason;
  if(e.valid||!o->model.latched_reason)return e;
  o->active=o->candidates=0;
  if(o->epoch==UINT64_MAX){o->exhausted=1;return leo_battery_unknown(LEO_BATTERY_DISCONTINUITY);}
  ++o->epoch;s.identity_epoch=o->epoch;
  leo_battery_reset(&o->model,o->selected,o->max_age_ns,o->max_gap_ns);
 }
 if(!o->candidates)leo_battery_reset(&o->model,o->selected,o->max_age_ns,o->max_gap_ns);
 LeoBatteryEstimate e=leo_battery_feed(&o->model,&s,now);
 if(!e.valid){o->candidates=0;o->reason=e.reason;return e;}
 if(++o->candidates<LEO_OBSERVATION_CONFIRMATIONS){
  o->reason=LEO_OBSERVATION_CONFIRMING;return leo_battery_unknown(o->reason);
 }
 /* Anchor only at the newly confirmed current measurement, not at the old
  * session's ACR or at an invented intermediate reading across a log gap. */
 leo_battery_reset(&o->model,o->selected,o->max_age_ns,o->max_gap_ns);
 e=leo_battery_feed(&o->model,&s,now);o->active=e.valid;o->candidates=0;o->reason=e.reason;
 return e;
}
static LeoBatteryEstimate leo_battery_observation_view(const LeoBatteryObservation *o,uint64_t now) {
 return o->active?leo_battery_view(&o->model,now):leo_battery_unknown(o->reason);
}
#endif
