#ifndef IOS6_LEO_POWER_BUTTON_H
#define IOS6_LEO_POWER_BUTTON_H
#include <stdint.h>
/* Only short releases get immediate hardware blanking. Long presses remain
 * entirely native iOS actions. No forced wake or synthetic lock acknowledgement. */
#define LEO_POWER_SHORT_NS 1000000000ULL
#ifdef __cplusplus
extern "C" {
#endif
void ios6leo_physical_power_key(uint32_t down,uint64_t now_ns);
void ios6leo_physical_power_tick(void);
#ifdef __cplusplus
}
#endif
#endif
