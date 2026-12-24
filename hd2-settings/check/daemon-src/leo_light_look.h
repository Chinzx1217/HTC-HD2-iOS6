#ifndef LEO_LIGHT_LOOK_H
#define LEO_LIGHT_LOOK_H
/* What the light (0) and proximity (1) sensor say, for other parts of the kernel. */
#include <stdint.h>
struct leo_check_sensor {
 int32_t have;       /* 1 = the sensor service runs in this start */
 int32_t raw;        /* light 0..1023; proximity 1 near, 0 far; -1 = no value */
 int32_t lux;        /* light only, from raw, not calibrated; -1 = no value */
 int32_t age_ms;     /* age of raw; -1 = no value */
 uint32_t samples,errors; /* good readings, failed readings (after all retries) */
 int32_t last_error; /* last reading: 0 good or none yet, -3 timeout, -4 not acknowledged, -5 impossible value */
 int32_t reading;    /* 1 = somebody wants values now */
};
#ifdef __cplusplus
extern "C" {
#endif
/* No lock, no bus traffic. */
void ios6leo_light_look(unsigned which,struct leo_check_sensor *out);
/* Values for so many seconds (30 at most) also when iOS wants none; 0 = end.
 * 0 = done, -1 = not possible. Takes the sensor's own lock: normal threads only. */
int ios6leo_light_probe(unsigned which,unsigned seconds);
#ifdef __cplusplus
}
#endif
#endif
