/* The thin layer between hd2wifi.c and the kernel driver.
 *
 * Exactly one hd2wifi_transport_<name>.c is linked into the bundle
 * (build.py --backend <name>). Today that is "stub" (fake networks, no
 * kernel). The real one is expected to use the IORegistry of the Wi-Fi
 * controller service (IORegistryEntryCreateCFProperty for the scan table and
 * status, IORegistryEntrySetCFProperties for commands) or a sysctl; nothing
 * outside that one file needs to change.
 *
 * Same threading contract as hd2wifi.h: main thread, never block.
 * Keys arrive already derived: WPA/WPA2 = 32-byte PMK, WEP = 5/13 raw bytes,
 * OPEN = key_len 0. The passphrase itself never reaches the transport.
 */
#ifndef HD2WIFI_TRANSPORT_H
#define HD2WIFI_TRANSPORT_H
#include "hd2wifi.h"

int hd2wifi_transport_set_power(int on);
int hd2wifi_transport_scan_start(void);
int hd2wifi_transport_scan_results(hd2wifi_network *out, int max);
int hd2wifi_transport_status(hd2wifi_status_t *out);
int hd2wifi_transport_join(const uint8_t *ssid, size_t ssid_len, int security,
                           const uint8_t *key, size_t key_len);
int hd2wifi_transport_disconnect(void);
int hd2wifi_transport_forget(const uint8_t *ssid, size_t ssid_len);
int hd2wifi_transport_join_saved(const uint8_t *ssid, size_t ssid_len);
void hd2wifi_transport_join_over(void);
#endif
