#ifndef LEO_WIFI_DOWNLOAD_H
#define LEO_WIFI_DOWNLOAD_H
#include "leo_wifi_sdio.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Pure offline planning; no I/O, core reset, CPU release or authorization to
 * execute. The caller must independently authenticate firmware/calibration/MAC.
 * Firmware length and segment offsets must be4-byte aligned. F1 memory
 * commands retain the0x8000 four-byte-access flag, with aligned spans capped by the observed F1 maximum and508bytes.
 * Packed vars have canonical NUL-separated assignments and a final extra NUL. */
struct leo_wifi_download_layout {
 uint32_t ram_size,f1_max_block,firmware_size,nvram_size,nvram_padded,nvram_address,token_address,length_token;
};
struct leo_wifi_download_span {uint32_t address,length,window,cmd53_argument;};
enum {LEO_WIFI_DOWNLOAD_FIRMWARE=1,LEO_WIFI_DOWNLOAD_NVRAM=2,LEO_WIFI_DOWNLOAD_TOKEN=3};
int leo_wifi_download_plan(const struct leo_wifi_report *,uint32_t,const uint8_t *,uint32_t,const uint8_t[6],struct leo_wifi_download_layout *);
/* Returns1 for one bounded span,0 at region end, negative on invalid input. */
int leo_wifi_download_segment(const struct leo_wifi_download_layout *,unsigned,uint32_t,struct leo_wifi_download_span *);
#ifdef __cplusplus
}
#endif
#endif
