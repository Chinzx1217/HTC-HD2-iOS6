#ifndef IOS7_LEO_TOUCH_OBSERVATION_H
#define IOS7_LEO_TOUCH_OBSERVATION_H
#include <stdint.h>
#define IOS7_LEO_TOUCH_OBSERVATION_VERSION 3U
typedef struct LeoTouchObservation {
 uint32_t version,known,init_valid,init_ready;
 int32_t init_result;
 uint32_t init_stage,id_word,published,client_pid,opened,map_calls,notification_calls;
 uint32_t real_reports,enqueued,down_events,move_events,up_events,queue_failures;
 uint32_t reader_progress,reader_head,writer_tail,pending,last_sequence,last_x,last_y,last_down;
 uint32_t transport_errors,loss;
 uint32_t polls,skips,reads,irq_high,irq_reads,fallback_reads,timeouts,recoveries;
 /* Last touch poll/init result; diagnostic/status belong to the shared bus
  * and may describe the later auxiliary operation recorded separately. */
 int32_t transport_result;uint32_t transport_diagnostic,transport_status;
 uint32_t aux_calls,aux_target;int32_t aux_result;
} LeoTouchObservation;
typedef char LeoTouchObservation168[(sizeof(LeoTouchObservation)==168)?1:-1];
/* Call in the existing ordinary logger worker. Zero and set version=3 first.
 * Returns1 for a bounded RAM snapshot,0 for unavailable/busy/bad version.
 * No object pointer, MMIO, allocation, formatting, wait or new worker is used.
 * loss is a lower bound on missed observation copies; UINT32_MAX is unknown.
 * init_valid means a real init call returned, including a negative result.
 * published/open/map/notification are instantaneous protocol observations;
 * enqueue/head progression never establishes application gesture handling. */
#ifdef __cplusplus
extern "C" {
#endif
uint32_t ios7leo_touch_observe(LeoTouchObservation *out);
#ifdef __cplusplus
}
#endif
#endif
