/* Pure row work isolated from board startup, DMA ownership and fatal handling.
 * Caller validates geometry/alignment and masks IRQs for each bounded row.
 * The shared helpers retain volatile device-memory accesses and exact pixels. */
#include "leo_scanout.h"
void leo_scanout_fast_expand_row(volatile uint32_t *out,const uint8_t *pixels,
                                  uint32_t width,uint32_t format)
{leo_scanout_expand_row(out,pixels,width,format);}
void leo_scanout_fast_copy_row(volatile uint32_t *out,const volatile uint32_t *source)
{leo_scanout_copy_bgra_row(out,source);}
