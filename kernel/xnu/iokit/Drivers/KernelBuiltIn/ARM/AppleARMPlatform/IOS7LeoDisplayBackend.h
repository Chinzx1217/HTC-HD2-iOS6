#ifndef IOS7_LEO_DISPLAY_BACKEND_H
#define IOS7_LEO_DISPLAY_BACKEND_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Genuine mapped PE backend, no arbitrary physical address argument. */
int ios7leo_display_ready(void);
int ios7leo_display_present(const uint8_t *pixels,uint32_t bytes,uint32_t row,
                           uint32_t format,uint32_t width,uint32_t height,uint64_t *completed_sequence);
/* Synchronous source-consumption notification, at most once, after the last
 * source read and a successful DMA kick, before waiting for actual DONE.
 * This releases no fence and never retains the callback/cookie after return. */
int ios7leo_display_present_with_source_release(const uint8_t *pixels,uint32_t bytes,uint32_t row,
                           uint32_t format,uint32_t width,uint32_t height,uint64_t *completed_sequence,
                           void (*source_consumed)(void *),void *cookie);
int ios7leo_display_completed(uint64_t sequence);
#ifdef __cplusplus
}
#endif
#endif
