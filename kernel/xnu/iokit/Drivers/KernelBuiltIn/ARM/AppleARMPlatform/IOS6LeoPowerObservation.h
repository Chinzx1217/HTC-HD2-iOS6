#ifndef IOS6_LEO_POWER_OBSERVATION_H
#define IOS6_LEO_POWER_OBSERVATION_H
#include <stdint.h>
/* Version1, sixteen32-bit words. Caller zeroes record and sets version1.
 * available:0=no controller,1=coherent snapshot,2=lock busy (other fields unknown).
 * Counters span the controller boot lifetime and may wrap. hardware success
 * means the I2C command returned success, not physical backlight verification.
 * state_flags:1=requested known,2=applied known,4=display requested on,8=physical short-key blank pending native off.
 * Snapshot is ordinary worker-context only, nonblocking, with no hardware I/O. */
typedef struct LeoPowerObservation {
 uint32_t version,available,power0_requests,power1_requests,power_invalid;
 uint32_t power_success,power_not_ready,brightness_requests;
 uint32_t hardware_attempts,hardware_errors,last_hardware_level;
 int32_t last_hardware_result;
 uint32_t requested_level,applied_level,state_flags,last_power_state;
} LeoPowerObservation;
/* RUN34 (Claude): failed nonzero backlight levels are retried from the
 * ~20 ms button tick, one attempt every ~0.5 s for at most ~10 s. */
#define LEO_LEVEL_RETRIES 20U
#define LEO_LEVEL_RETRY_TICKS 25U
#ifdef __cplusplus
extern "C" {
#endif
void ios6leo_backlight_observe(LeoPowerObservation *out);
#ifdef __cplusplus
}
#endif
#endif
