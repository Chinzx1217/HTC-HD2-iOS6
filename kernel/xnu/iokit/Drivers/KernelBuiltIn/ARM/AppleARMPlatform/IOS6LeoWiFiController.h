#ifndef IOS6_LEO_WIFI_CONTROLLER_H
#define IOS6_LEO_WIFI_CONTROLLER_H
#include <stdint.h>
struct LeoWiFiControllerState {
 uint32_t sequence,stage,chipid,ram_size,inventory_attempted,boot_attempted;
 int32_t result,inventory_result,prepare_result,boot_result;
 uint32_t active,link,attempt,association,cdc,supplicant,tx,rx,command,address;
 int32_t association_result,fault;
 uint32_t candidate_flags,qualification_phase,last_cdc_command;
};
/* Numeric bounded evidence only; no SSID, MAC, key or PMK. */
int ios6leo_wifi_controller_snapshot(LeoWiFiControllerState *);
/* Register before publishing SD media. No radio is touched without valid
 * explicit HD2WIFI.CFG on the actual whole SD card, or an explicit runtime
 * scan/join request (leo_wifi_runtime.h). */
void ios6leo_prepare_wifi_controller();
#endif
