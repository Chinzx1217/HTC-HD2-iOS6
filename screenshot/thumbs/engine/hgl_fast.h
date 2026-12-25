/* hgl_fast.c: hgl_soft_special() in whole numbers for the usual cases. Ask it first; HGL_NOT_FAST = nothing was touched, take the plain one.
   Otherwise the number of pixels drawn, which may be 0 */
#ifndef HGL_FAST_H
#define HGL_FAST_H
#include "hgl.h"
#define HGL_NOT_FAST (~0u)
unsigned hgl_fast_special(const struct hd2gl_command *c, struct hgl_image *target, struct hgl_image *const *texture, const struct hd2gl_unit *how, unsigned opaque,
                          const struct hgl_special_vertex *v, const struct hgl_special *sp);
#endif
