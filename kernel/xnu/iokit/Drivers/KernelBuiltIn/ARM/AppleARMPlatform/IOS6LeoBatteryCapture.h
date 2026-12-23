#ifndef LEO_BATTERY_CAPTURE_H
#define LEO_BATTERY_CAPTURE_H
#include <stdint.h>
/* Finite raw observation FIFO. Every operation requires caller serialization.
 * No locks, allocation, formatting, clocks, hardware reads or SD IO here.
 * A producer call is one already-completed actual poll, including failures.
 * The total16-record session budget is never reused after acknowledgements. */
enum {LEO_BATTERY_CAPTURE_CAPACITY=16,LEO_BATTERY_CAPTURE_VERSION=1};
enum LeoBatteryCaptureReason {
 LEO_CAPTURE_FIRST=1U,LEO_CAPTURE_CABLE_KNOWN=2U,LEO_CAPTURE_CABLE_RAW=4U,
 LEO_CAPTURE_DIRECTION=8U,LEO_CAPTURE_VALIDITY=16U,LEO_CAPTURE_TRANSPORT=32U,
 LEO_CAPTURE_STATUS=64U,LEO_CAPTURE_MILESTONE_5=128U,
 LEO_CAPTURE_MILESTONE_30=256U,LEO_CAPTURE_MILESTONE_120=512U,
 LEO_CAPTURE_MILESTONE_600=1024U,LEO_CAPTURE_MILESTONE_1200=2048U,
 LEO_CAPTURE_MILESTONE_2400=4096U,LEO_CAPTURE_CLOCK_BACKWARDS=8192U
};
struct LeoBatteryCaptureSample {
 uint64_t ns;int32_t result;uint32_t valid,status,voltage_mv;
 int32_t current_ma;uint32_t temp_adc,id_adc,acr_raw,cable_known,cable_raw;
};
struct LeoBatteryCaptureRecord {
 uint32_t version,sequence,reasons,dropped_total,dropped_saturated;
 LeoBatteryCaptureSample sample;
};
struct LeoBatteryCaptureQueue {
 LeoBatteryCaptureRecord records[LEO_BATTERY_CAPTURE_CAPACITY];
 LeoBatteryCaptureSample last;
 uint64_t first_ns;
 uint32_t produced,committed,dropped_total,dropped_saturated,have_last,milestone_mask;
};
static inline void leo_battery_capture_reset(LeoBatteryCaptureQueue *q) {
 q->produced=q->committed=q->dropped_total=q->dropped_saturated=q->have_last=q->milestone_mask=0;q->first_ns=0;
}
static inline bool leo_battery_capture_valid(const LeoBatteryCaptureSample &r) {
 return !r.result&&r.valid==1U&&r.status<=255U&&r.status!=255U&&(r.status&3U)==3U;
}
static inline int32_t leo_battery_capture_direction(const LeoBatteryCaptureSample &r) {
 /* Unknown is distinct from a valid zero, so failed zero-filled ADC fields
  * cannot invent a zero-current or charge-direction observation. */
 return leo_battery_capture_valid(r)?(r.current_ma>0?1:r.current_ma<0?-1:0):2;
}
/* Return1=queued,0=no trigger,-1=trigger dropped after finite lifetime budget.
 * All crossed milestones coalesce into this actual sample; no fake samples.
 * Compare transitions to the most recent actual poll, even if it was dropped. */
static inline int leo_battery_capture_publish(LeoBatteryCaptureQueue *q,const LeoBatteryCaptureSample *r) {
 if(!r)return 0;
 uint32_t reasons=0;
 if(!q->have_last) {
  reasons=LEO_CAPTURE_FIRST;q->first_ns=r->ns;
 } else {
  bool known=r->cable_known==1U,lastKnown=q->last.cable_known==1U;
  if(known!=lastKnown)reasons|=LEO_CAPTURE_CABLE_KNOWN;
  if(known&&lastKnown&&r->cable_raw!=q->last.cable_raw)reasons|=LEO_CAPTURE_CABLE_RAW;
  if(leo_battery_capture_direction(*r)!=leo_battery_capture_direction(q->last))
   reasons|=LEO_CAPTURE_DIRECTION;
  if(leo_battery_capture_valid(*r)!=leo_battery_capture_valid(q->last))
   reasons|=LEO_CAPTURE_VALIDITY;
  if(r->result!=q->last.result)reasons|=LEO_CAPTURE_TRANSPORT;
  if(r->status!=q->last.status)reasons|=LEO_CAPTURE_STATUS;
  if(r->ns<q->last.ns)reasons|=LEO_CAPTURE_CLOCK_BACKWARDS;
 }
 /* Guard subtraction before computing elapsed. A uint64 clock wrap or a
  * backwards sample is recorded explicitly and cannot wrap into milestones.
  * first_ns never moves, including on invalid readings or backwards time. */
 if(r->ns>=q->first_ns&&(!q->have_last||r->ns>=q->last.ns)) {
  static const uint32_t seconds[6]={5,30,120,600,1200,2400};
  uint64_t elapsed=r->ns-q->first_ns;
  for(unsigned i=0;i<6U;++i) {
   uint32_t bit=1U<<i;
   if(!(q->milestone_mask&bit)&&elapsed>=(uint64_t)seconds[i]*1000000000ULL) {
    q->milestone_mask|=bit;reasons|=LEO_CAPTURE_MILESTONE_5<<i;
   }
  }
 }
 q->last=*r;q->have_last=1;
 if(!reasons)return 0;
 if(q->produced==LEO_BATTERY_CAPTURE_CAPACITY) {
  if(q->dropped_total==UINT32_MAX)q->dropped_saturated=1;
  else ++q->dropped_total;
  return -1;
 }
 LeoBatteryCaptureRecord &record=q->records[q->produced];
 record.version=LEO_BATTERY_CAPTURE_VERSION;record.sequence=q->produced+1U;
 record.reasons=reasons;record.dropped_total=q->dropped_total;
 record.dropped_saturated=q->dropped_saturated;record.sample=*r;
 ++q->produced;return 1;
}
/* Peek never consumes. sequence/sample/reasons remain stable on retries.
 * Drop metadata is a current snapshot and may advance between peeks.
 * Even when false, out.version/drop fields report the queue counters; other
 * fields are zero and MUST NOT be interpreted as a captured sample. */
static inline bool leo_battery_capture_peek(const LeoBatteryCaptureQueue *q,LeoBatteryCaptureRecord *out) {
 if(!out)return false;
 bool have=q->committed<q->produced;
 if(have)*out=q->records[q->committed];
 else {LeoBatteryCaptureRecord zero={};*out=zero;out->version=LEO_BATTERY_CAPTURE_VERSION;}
 out->dropped_total=q->dropped_total;out->dropped_saturated=q->dropped_saturated;
 return have;
}
/* Invoke only after the existing append succeeded. Stale, repeated, zero or
 * future acknowledgements cannot consume a pending record. */
static inline bool leo_battery_capture_commit(LeoBatteryCaptureQueue *q,uint32_t sequence) {
 if(q->committed>=q->produced||sequence!=q->committed+1U)return false;
 ++q->committed;return true;
}
#endif
