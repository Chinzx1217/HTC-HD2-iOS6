#ifndef IOS7LEO_GRAPHICS_REJECTION_H
#define IOS7LEO_GRAPHICS_REJECTION_H
#include "IOS7LeoGraphicsState.h"
#define LEO_GRAPHICS_REJECTION_CAPACITY 8U

/* Independent lifetime first-eight actual rejected watched methods. The event
 * is copied as supplied, including the original error bits and reason. No
 * pointers, user reads, allocation, formatting or I/O. Caller serializes. */
typedef struct LeoGraphicsRejection {
 uint64_t timestamp_ns;
 LeoGraphicsEvent event;
} LeoGraphicsRejection;
typedef struct LeoGraphicsRejectionStore {
 uint32_t count,committed,lost;
 LeoGraphicsRejection events[LEO_GRAPHICS_REJECTION_CAPACITY];
} LeoGraphicsRejectionStore;

static inline int leo_graphics_rejection_candidate(const LeoGraphicsEvent *event)
{
 return event && event->kind==LEO_GRAPHICS_EVENT_METHOD && event->result &&
  (event->selector==4U || event->selector==5U ||
   event->selector==6U || event->selector==9U);
}
static inline int leo_graphics_rejection_record(LeoGraphicsRejectionStore *store,
 const LeoGraphicsEvent *event,uint64_t timestamp_ns)
{
 if(!store || !leo_graphics_rejection_candidate(event))return 0;
 if(store->count>=LEO_GRAPHICS_REJECTION_CAPACITY){
  if(store->lost<UINT32_MAX)++store->lost;
  return 0;
 }
 LeoGraphicsRejection *out=&store->events[store->count];
 out->timestamp_ns=timestamp_ns;out->event=*event;
 out->event.sequence=++store->count;
 return 1;
}
static inline int leo_graphics_rejection_peek(const LeoGraphicsRejectionStore *store,
 LeoGraphicsRejection *out,uint32_t *lost)
{
 if(!store || !out || !lost)return 0;
 *lost=store->lost;
 if(store->committed>=store->count)return 0;
 *out=store->events[store->committed];return 1;
}
static inline int leo_graphics_rejection_commit(LeoGraphicsRejectionStore *store,
 uint32_t sequence)
{
 if(!store || store->committed>=store->count ||
    sequence!=store->events[store->committed].event.sequence)return 0;
 ++store->committed;return 1;
}
/* Ordinary single logger worker only. Peek does not consume. Commit ONLY after
 * the existing append succeeded, with that exact peeked event.sequence. Failed
 * or busy commit leaves the record pending. Capacity never refills, so no new
 * logging volume after eight records. lost is overflow, while the existing
 * graphics loss/unknown counters still qualify try-guard contention. */
#ifdef __cplusplus
extern "C" {
#endif
uint32_t ios7leo_graphics_rejection_peek(LeoGraphicsRejection *out,uint32_t *lost);
uint32_t ios7leo_graphics_rejection_commit(uint32_t sequence);
#ifdef __cplusplus
}
#endif
#endif
