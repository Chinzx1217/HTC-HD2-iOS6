#ifndef IOS7LEO_SURFACE_MEMORY_H
#define IOS7LEO_SURFACE_MEMORY_H
#include <stdint.h>
/* VM owns reclaim/pressure policy. Retain its actual free-page reserves;
 * do not reject small IOSurfaces merely because file cache uses 3/4 RAM.
 * Admission separately limits graphics heap and uses at most half surplus. */
static inline uint64_t ios7leo_surface_guard_pages(uint32_t reserved, uint32_t target)
{
    return (uint64_t)reserved + target;
}
#endif
