/* hgl_align.c: in place of hgl_watched_submit(), which it calls. Same answers: 0 = drawn, HGL_NOT_THIS_ONE = nothing of it was drawn */
#ifndef HGL_ALIGN_H
#define HGL_ALIGN_H
#include "hgl.h"
int hgl_aligned_submit(const struct hgl_backend *b, const void *list, uint32_t bytes, struct hgl_image *const *images);
void hgl_align_reset(void);             /* gives the waiting buffers back; before the backend goes away */
struct hgl_align_stats { unsigned lists, copies, made; uint64_t bytes; };
extern struct hgl_align_stats hgl_align_stats;
#endif
