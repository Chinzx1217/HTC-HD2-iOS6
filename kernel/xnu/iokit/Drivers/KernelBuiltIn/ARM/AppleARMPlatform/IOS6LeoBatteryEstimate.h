#ifndef LEO_BATTERY_RUNTIME_H
#define LEO_BATTERY_RUNTIME_H
#include <stdint.h>
#include "IOS6LeoBatteryStockTables.h"
/* Portable read-only ESTIMATOR, not a calibrated gauge or charger controller.
 * Caller must select BB81100-1230 explicitly (selected=1); no ADC pack inference.
 * No heap, hardware, IOKit, clock reads, GPIO, gauge writes or hidden globals.
 * ns/now/max_age/max_gap use one monotonic caller-owned nanosecond clock.
 * Age/gap are caller observation policy, not invented hardware safety limits.
 * Temperature is the Linux table hypothesis; it is NOT calibrated for safety. */
enum LeoBatteryPack { LEO_BATTERY_PACK_UNSELECTED=0, LEO_BATTERY_PACK_BB81100_1230=1 };
enum LeoBatteryReason { LEO_BATTERY_OK=0, LEO_BATTERY_PACK=1,
 LEO_BATTERY_SAMPLE=2, LEO_BATTERY_THERMISTOR=3, LEO_BATTERY_STALE=4,
 LEO_BATTERY_DISCONTINUITY=5, LEO_BATTERY_SATURATION=6 };
struct LeoBatterySample {
 uint64_t ns; int32_t result; uint32_t valid,status,voltage_mv;
 int32_t current_ma; uint32_t temp_adc,id_adc,acr_raw,cable_known,cable_raw;
 /* An externally verified identity/session token. ADC ID drifts normally;
  * caller must reset this epoch on removal/uncertain identity, not infer it
  * from the known-broken Linux id_ohm=temp_adc assignment. */
 uint64_t identity_epoch;
};
struct LeoBatteryEstimate {
 uint32_t valid,reason,percent_001,capacity_mah;
 int32_t direction,temperature_model_01c;
 uint32_t charging_known,charging_observed,cable_known,cable_raw;
 uint32_t calibrated,fully_charged_known; /* Both remain false. */
 uint32_t estimated; /* True exactly when a live estimate is available. */
};
struct LeoBatteryRuntime {
 uint64_t max_age_ns,max_gap_ns;
 uint32_t selected,anchored,latched_reason,anchor_acr;
 int32_t anchor_percent_001;
 LeoBatterySample last;
 LeoBatteryEstimate estimate;
};
static LeoBatteryEstimate leo_battery_unknown(uint32_t reason) {
 LeoBatteryEstimate e={};e.reason=reason;return e;
}
static int32_t leo_battery_temperature(uint32_t adc) {
 if(!adc||adc>=2047U)return -10000;
 for(unsigned i=0;i+1<sizeof(leo_stock_temp_600k)/sizeof(leo_stock_temp_600k[0]);++i)
  if(adc>=(uint32_t)leo_stock_temp_600k[i]&&adc<(uint32_t)leo_stock_temp_600k[i+1])
   return i?(70-(int32_t)i)*10:-10000; /* Reject special 70C/extended branch. */
 return -10000;
}
static int32_t leo_battery_kadc(uint32_t mv,int32_t ma,uint32_t adc) {
 int32_t temp=leo_battery_temperature(adc);
 /* Pinned ds2746_param.c V sanity bounds and KADC current model domain.
  * Out-of-domain inputs are rejected, not clamped into plausible data. */
 if(mv<2000U||mv>20000U||ma < -3000||ma>3000||temp==-10000)return -1;
 int32_t magnitude=ma<0?-ma:ma;
 int32_t pd_m=ma<0?magnitude*LEO_STOCK_PD_M/LEO_STOCK_PD_M_RESL:0;
 int32_t pd_temp=temp<250?(int32_t)((int64_t)(250-temp)*magnitude*LEO_STOCK_PD_T/100000):0;
 int32_t voltage=(int32_t)mv+pd_m;
 const unsigned count=sizeof(leo_stock_curve)/sizeof(leo_stock_curve[0]);
 int32_t top=leo_stock_curve[1],bottom=leo_stock_curve[count-1]-pd_temp;
 if(voltage>top)voltage=top;if(voltage<bottom)voltage=bottom;
 for(unsigned i=0;i+3<count;i+=2) {
  int32_t p0=leo_stock_curve[i],p1=leo_stock_curve[i+2];
  int32_t v0=leo_stock_curve[i+1]-(p0==10000?0:pd_temp);
  int32_t v1=leo_stock_curve[i+3]-pd_temp;
  if(voltage>=v1)return (int32_t)((int64_t)(voltage-v1)*(p0-p1)/(v0-v1))+p1;
 }
 return 0;
}
static void leo_battery_reset(LeoBatteryRuntime *s,uint32_t selected,
 uint64_t max_age_ns,uint64_t max_gap_ns) {
 LeoBatteryRuntime empty={};*s=empty;s->selected=selected;
 s->max_age_ns=max_age_ns;s->max_gap_ns=max_gap_ns;
 s->estimate=leo_battery_unknown(LEO_BATTERY_PACK);
}
static LeoBatteryEstimate leo_battery_reject(LeoBatteryRuntime *s,uint32_t reason,bool latch) {
 if(latch)s->latched_reason=reason;
 s->estimate=leo_battery_unknown(reason);return s->estimate;
}
static LeoBatteryEstimate leo_battery_feed(LeoBatteryRuntime *s,
 const LeoBatterySample *sample,uint64_t now) {
 if(s->selected!=LEO_BATTERY_PACK_BB81100_1230)return leo_battery_reject(s,LEO_BATTERY_PACK,false);
 if(s->latched_reason)return leo_battery_reject(s,s->latched_reason,true);
 if(!sample)return leo_battery_reject(s,LEO_BATTERY_SAMPLE,false);
 const LeoBatterySample &r=*sample;
 if(now<r.ns||now-r.ns>s->max_age_ns)
  return leo_battery_reject(s,LEO_BATTERY_STALE,false);
 if(r.result||r.valid!=1U||r.status==255U||(r.status&3U)!=3U||
    r.status>255U||r.voltage_mv<2000U||r.voltage_mv>20000U||
    r.current_ma < -3000||r.current_ma>3000||r.id_adc==0U||r.id_adc>=2047U||
    r.acr_raw>65535U||r.cable_known>1U)
  return leo_battery_reject(s,LEO_BATTERY_SAMPLE,false);
 int32_t temperature=leo_battery_temperature(r.temp_adc);
 if(temperature==-10000)return leo_battery_reject(s,LEO_BATTERY_THERMISTOR,false);
 if(r.acr_raw==0U||r.acr_raw==65535U)
  return leo_battery_reject(s,LEO_BATTERY_SATURATION,true);
 int32_t delta=0;
 if(s->anchored) {
  if(r.ns<=s->last.ns||r.ns-s->last.ns>s->max_gap_ns||
     r.identity_epoch!=s->last.identity_epoch||((r.status^s->last.status)&0x40U))
   return leo_battery_reject(s,LEO_BATTERY_DISCONTINUITY,true);
  delta=(int32_t)r.acr_raw-(int32_t)s->last.acr_raw;
  /* Unsigned saturating ACR is NOT a wrapping counter. A magnitude greater
   * than what +/-3000mA can transfer in this interval (+one ACR quantum for
   * quantization) invalidates the software anchor. Products fit uint64_t,
   * including the largest uint64 nanosecond interval. */
  uint64_t elapsed_ms=(r.ns-s->last.ns)/1000000ULL;
  uint64_t magnitude=(uint64_t)(delta<0?-delta:delta);
  uint64_t required_ms=magnitude>0U?
   ((magnitude-1U)*625ULL*3600000ULL+3000ULL*1580ULL-1ULL)/(3000ULL*1580ULL):0;
  if(elapsed_ms<required_ms)
   return leo_battery_reject(s,LEO_BATTERY_DISCONTINUITY,true);
 } else {
  s->anchor_acr=r.acr_raw;s->anchor_percent_001=leo_battery_kadc(r.voltage_mv,r.current_ma,r.temp_adc);
  if(s->anchor_percent_001>9900)s->anchor_percent_001=9900;
  s->anchored=1;
 }
 int64_t relative=(int64_t)(int32_t)r.acr_raw-(int32_t)s->anchor_acr;
 int64_t percent=s->anchor_percent_001+relative*625LL*10000LL/(1580LL*LEO_STOCK_CAPACITY_MAH);
 if(percent<0)percent=0;if(percent>9900)percent=9900; /* Full detection absent. */
 LeoBatteryEstimate e={};e.valid=1;e.estimated=1;e.reason=LEO_BATTERY_OK;e.percent_001=(uint32_t)percent;
 e.capacity_mah=(uint32_t)(percent*LEO_STOCK_CAPACITY_MAH/10000);
 e.direction=r.current_ma>0?1:r.current_ma<0?-1:0;e.temperature_model_01c=temperature;
 e.cable_known=r.cable_known;e.cable_raw=r.cable_known?r.cable_raw:0;
 /* Positive instantaneous current alone does not establish sustained charge.
  * Cable alone never does. Negative current is unambiguous net discharge. */
 e.charging_observed=r.current_ma>0&&delta>0&&r.cable_known&&r.cable_raw;
 e.charging_known=r.current_ma<0||e.charging_observed;
 s->last=r;s->estimate=e;return e;
}
static LeoBatteryEstimate leo_battery_view(const LeoBatteryRuntime *s,uint64_t now) {
 if(!s->estimate.valid)return s->estimate;
 if(now<s->last.ns||now-s->last.ns>s->max_age_ns)
  return leo_battery_unknown(LEO_BATTERY_STALE);
 return s->estimate;
}
#endif
