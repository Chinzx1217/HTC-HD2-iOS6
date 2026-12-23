#ifndef LEO_WIFI_CONFIG_H
#define LEO_WIFI_CONFIG_H
#include <stdint.h>
#include "fat_locator.h"
#include "leo_wifi_security.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LEO_WIFI_CONFIG_MAX_BYTES 1024U
enum leo_wifi_config_result { LEO_WIFI_CONFIG_OK=0,LEO_WIFI_CONFIG_NONE=1,
 LEO_WIFI_CONFIG_INVALID=-1,LEO_WIFI_CONFIG_STORAGE=-2 };
struct leo_wifi_config {
 uint8_t ssid[32],pmk[32];
 uint32_t ssid_length,security;
};
/* Caller heap-owned scratch, never a large kernel-stack local. All scratch
 * including raw PMK hex is erased before load returns. No allocation or IO
 * except the supplied readonly512B callback. Never use on a live mutable
 * volume without an independently stable readonly media/session contract. */
struct leo_wifi_config_work {
 struct fl32_work fat;
 uint8_t bytes[LEO_WIFI_CONFIG_MAX_BYTES];
};
/* Strict ASCII lines: SSID_HEX=1..32 bytes, SECURITY=OPEN or WPA2_PSK,
 * PMK_HEX=32 bytes required only for WPA2_PSK and forbidden for OPEN.
 * LF/CRLF and blank lines allowed; final newline optional. No comments,
 * whitespace, duplicate/unknown keys, passwords, automatic network discovery,
 * SSID text conversion, credential logging or property publication.
 * Empty input means NONE. On every other failure out is completely erased.
 * Caller must separately erase its input and config after last use. */
int leo_wifi_config_parse(const uint8_t *bytes,uint32_t length,struct leo_wifi_config *out);
void leo_wifi_config_clear(struct leo_wifi_config *);
/* Reads ONLY FAT-root SFN HD2WIFI.CFG using the whole-media fl32_io callback.
 * Missing/empty file -> NONE, invalid content -> INVALID, invalid filesystem
 * or failed read -> STORAGE. storage_error receives exact FL32 result (OK
 * for an empty/content-invalid file). No join should occur unless result OK.
 * limits read_budget/directory_clusters apply; expected_file_bytes is ignored.
 * out, work, and backend storage must not alias. */
int leo_wifi_config_load(const struct fl32_io *,const struct fl32_limits *,
 struct leo_wifi_config_work *,struct leo_wifi_config *out,int *storage_error);
#ifdef __cplusplus
}
#endif
#endif
