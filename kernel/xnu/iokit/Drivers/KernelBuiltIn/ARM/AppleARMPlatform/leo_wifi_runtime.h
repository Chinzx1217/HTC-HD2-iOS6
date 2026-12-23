#ifndef LEO_WIFI_RUNTIME_H
#define LEO_WIFI_RUNTIME_H
#include <stdint.h>
#include "leo_wifi_security.h"
/* Own runtime interface of the Leo BCM4329 controller: scan, join, status.
 * Not Apple80211/IO80211. Every call is thread context, takes one short lock,
 * performs no SDIO/CDC I/O and never waits for the radio: requests are queued
 * for the controller's worker thread, results are copied from its last
 * publication. Safe before the controller exists (UNAVAILABLE). */
#ifdef __cplusplus
extern "C" {
#endif
#define LEO_WIFI_RUNTIME_SCAN_MAX 32U
enum leo_wifi_runtime_result { LEO_WIFI_RUNTIME_OK=0,
 LEO_WIFI_RUNTIME_ALREADY=1,      /* scan already queued or running */
 LEO_WIFI_RUNTIME_INVALID=-1,     /* bad argument */
 LEO_WIFI_RUNTIME_UNAVAILABLE=-2  /* no worker: payload absent, BSD net not ready, stopped */ };
enum leo_wifi_runtime_state { LEO_WIFI_RUNTIME_OFF=0, /* radio powered off, waiting for a request */
 LEO_WIFI_RUNTIME_STARTING=1,     /* firmware download / interface attach */
 LEO_WIFI_RUNTIME_IDLE=2,         /* radio up, not associated */
 LEO_WIFI_RUNTIME_JOINING=3,      /* SET_SSID sent, link not yet qualified */
 LEO_WIFI_RUNTIME_CONNECTED=4,    /* qualified link (same value the BSD interface gets) */
 LEO_WIFI_RUNTIME_FAULT=5         /* session fault or bring-up failure: radio off until scan/join/reconnect */ };
enum { LEO_WIFI_RUNTIME_PENDING_SCAN=1,LEO_WIFI_RUNTIME_PENDING_JOIN=2,
 LEO_WIFI_RUNTIME_PENDING_DISCONNECT=4,LEO_WIFI_RUNTIME_PENDING_RECONNECT=8 };
struct leo_wifi_runtime_network {
 uint8_t ssid[32],bssid[6],ssid_length,security,channel,reserved;
 int16_t rssi;uint16_t capability;
};
struct leo_wifi_runtime_status {
 uint32_t state;                  /* enum leo_wifi_runtime_state */
 uint32_t pending;                /* LEO_WIFI_RUNTIME_PENDING_*: queued, not yet taken by the worker */
 uint32_t security,ssid_length;uint8_t ssid[32]; /* network being joined/kept; length0 = none */
 int32_t rssi;                    /* dBm while CONNECTED, 0 unknown; refreshed on request only */
 int32_t fault;                   /* last session fault / bring-up error, 0 none */
 int32_t boot_config;             /* enum leo_wifi_config_result of HD2WIFI.CFG */
 uint32_t join_attempt;int32_t join_result; /* session counters: result0 pending/ok, -22 refused, -2 timeout */
 uint32_t association_status,association_reason,supplicant_status;
 uint32_t scanning,scan_generation,scan_count;int32_t scan_result; /* result of the last finished scan */
 char interface_name[16];
};
/* Fills *out even when UNAVAILABLE (state OFF). Also asks the worker for a
 * fresh RSSI, visible in a later call. */
int leo_wifi_runtime_get_status(struct leo_wifi_runtime_status *out);
/* Queue a scan. Powers the radio up when it is off. The association is kept.
 * Completion: status.scanning==0 and scan_generation changed. */
int leo_wifi_runtime_scan(void);
/* Table of the last finished scan, strongest first. *generation matches
 * status.scan_generation of the same publication. */
int leo_wifi_runtime_get_networks(struct leo_wifi_runtime_network *out,uint32_t capacity,
 uint32_t *count,uint32_t *generation);
/* Queue disconnect + join through the boot-time join path. security is
 * LEO_WIFI_SECURITY_OPEN (pmk NULL) or LEO_WIFI_SECURITY_WPA2_PSK (32-byte
 * PMK; the firmware supplicant runs the 4-way handshake). The network replaces
 * the HD2WIFI.CFG one in memory only and is retried like it. */
int leo_wifi_runtime_join(const uint8_t *ssid,uint32_t ssid_length,unsigned security,const uint8_t *pmk);
/* Leave the network and stop the automatic retries. Radio stays as it is. */
int leo_wifi_runtime_disconnect(void);
/* Join the remembered network again (HD2WIFI.CFG or the last runtime join);
 * also the way to restart the radio after a FAULT. */
int leo_wifi_runtime_reconnect(void);
/* WPA passphrase (8..63 bytes) -> PMK, PBKDF2-HMAC-SHA1 4096 rounds. Pure
 * computation on the caller's thread (tens of milliseconds). */
int leo_wifi_runtime_pmk(const char *passphrase,uint32_t length,const uint8_t *ssid,uint32_t ssid_length,uint8_t pmk[32]);
#ifdef __cplusplus
}
#endif
#endif
