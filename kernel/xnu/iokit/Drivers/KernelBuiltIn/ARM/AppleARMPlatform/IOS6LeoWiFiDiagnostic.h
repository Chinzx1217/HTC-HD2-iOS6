#ifndef IOS6_LEO_WIFI_DIAGNOSTIC_H
#define IOS6_LEO_WIFI_DIAGNOSTIC_H
#include "leo_wifi_sdio.h"
#include "leo_bootargs_evidence.h"
#ifdef __cplusplus
extern "C" {
#endif
/* state0 disabled,1 scheduled,2 running,3 completed,4 setup failed.
 * Snapshot try-only; caller retries later if a publisher owns the guard. */
int ios6leo_wifi_snapshot(uint32_t *,struct leo_wifi_report *);
/* Immutable registration evidence; 0 until publication completes. */
int ios6leo_bootargs_snapshot(struct leo_bootargs_evidence *);
#ifdef __cplusplus
}
class IOService;
void ios6leo_register_wifi_diagnostic(IOService *);
#endif
#endif
