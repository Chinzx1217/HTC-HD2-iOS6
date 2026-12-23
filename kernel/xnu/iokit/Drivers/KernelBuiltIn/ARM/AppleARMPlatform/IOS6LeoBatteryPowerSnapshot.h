#ifndef IOS6_LEO_BATTERY_POWER_SNAPSHOT_H
#define IOS6_LEO_BATTERY_POWER_SNAPSHOT_H
#include "IOS6LeoBatteryEstimate.h"
/* Native power-source preparation only: no IOKit publication, gauge writes or
 * charger policy. Caller supplies the estimate from this exact completed poll.
 * MaxCapacity is nominal mAh, never percent. Unknown fields are not numeric
 * zero measurements: the entire snapshot must pass valid and live age checks.
 * In particular cable+net-discharge cannot establish the external-supply
 * semantics required by UIKit, which ignores IsCharging in its state choice. */
enum LeoBatteryPowerReason { LEO_POWER_OK=0,LEO_POWER_ESTIMATE=1,
 LEO_POWER_READING=2,LEO_POWER_STALE=3,LEO_POWER_SUPPLY=4 };
struct LeoBatteryPowerSnapshot {
 uint32_t valid,reason,capacity_mah,max_capacity_mah,voltage_mv;
 int32_t current_ma;
 uint32_t external_connected,charging,estimated,fully_charged_known;
 uint64_t sample_ns,max_age_ns;
};
static LeoBatteryPowerSnapshot leo_battery_power_unknown(uint32_t reason) {
 LeoBatteryPowerSnapshot p={};p.reason=reason;return p;
}
static bool leo_battery_power_available(const LeoBatteryPowerSnapshot *p,uint64_t now) {
 return p&&p->valid==1U&&now>=p->sample_ns&&now-p->sample_ns<=p->max_age_ns;
}
static LeoBatteryPowerSnapshot leo_battery_power_snapshot(const LeoBatteryEstimate *e,
 const LeoBatterySample *s,uint64_t now,uint64_t max_age_ns) {
 if(!e||!e->valid||!e->estimated||e->calibrated||e->fully_charged_known||
    e->percent_001>9900U||e->capacity_mah!=e->percent_001*LEO_STOCK_CAPACITY_MAH/10000U)
  return leo_battery_power_unknown(LEO_POWER_ESTIMATE);
 if(!s||s->result||s->valid!=1U||s->status>255U||s->status==255U||
    (s->status&3U)!=3U||s->voltage_mv<2000U||s->voltage_mv>20000U||
    s->current_ma < -3000||s->current_ma>3000||!s->identity_epoch)
  return leo_battery_power_unknown(LEO_POWER_READING);
 if(!max_age_ns||now<s->ns||now-s->ns>max_age_ns)
  return leo_battery_power_unknown(LEO_POWER_STALE);
 if(s->cable_known!=1U)
  return leo_battery_power_unknown(LEO_POWER_SUPPLY);
 uint32_t connected=0,charging=0;
 if(s->cable_raw){
  /* Preserve ExternalConnected semantics; do not set it false just to make
   * UIKit say unplugged, or true solely from an unclassified VBUS word.
   * Current into the cell AND rising relative ACR prove a usable supply. */
  if(s->current_ma<=0||!e->charging_known||!e->charging_observed)
   return leo_battery_power_unknown(LEO_POWER_SUPPLY);
  connected=charging=1;
 }else if(s->current_ma>0){
  return leo_battery_power_unknown(LEO_POWER_SUPPLY);
 }
 LeoBatteryPowerSnapshot p={};p.valid=1;p.capacity_mah=e->capacity_mah;
 p.max_capacity_mah=LEO_STOCK_CAPACITY_MAH;p.voltage_mv=s->voltage_mv;
 p.current_ma=s->current_ma;p.external_connected=connected;p.charging=charging;
 p.estimated=1;p.sample_ns=s->ns;p.max_age_ns=max_age_ns;
 /* Full is deliberately unknown; no 100%, termination or thermal claim. */
 return p;
}
#endif
