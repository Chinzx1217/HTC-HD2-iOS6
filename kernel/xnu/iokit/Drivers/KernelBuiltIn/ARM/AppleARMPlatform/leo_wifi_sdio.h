#ifndef LEO_WIFI_SDIO_H
#define LEO_WIFI_SDIO_H
#include <stdint.h>
#include "leo_wifi_security.h"
#ifdef __cplusplus
extern "C" {
#endif
struct leo_wifi_io {
 void *cookie;
 uint32_t (*read)(void *,unsigned); /* SDCC1 only */
 void (*write)(void *,unsigned,uint32_t);
 uint64_t (*now_ns)(void *);
 int (*delay_us)(void *,uint32_t);
 int (*rpc)(void *,uint32_t,uint32_t *,uint32_t *,uint32_t *);
 void (*shutdown)(void *,int); /* atomic GPIO129 latch RMW, preserve other pins */
 uint32_t (*gate)(void *,int); /* atomic CSR bit7 RMW; returns prior bit only */
 uint32_t (*irq)(void *); /* GPIO152, diagnostic only; no IRQ registration */
 uint32_t poll_bound;
};
#define LEO_WIFI_CORE_MAX 9U
#define LEO_WIFI_REPORT_PARTS 11U
/* valid bits: 0 IDHIGH, 1 TMSTATELOW. bridge_valid: 0 ADMATCH1, 1 TMHIGH. */
struct leo_wifi_core {uint32_t base,id_high,tm_state_low,id,revision,valid,bridge_admatch1,bridge_tmhigh,bridge_valid;};
/* Runtime result is independent of identity/inventory and cleanup. A zero
 * result is meaningful only when attempted and the requested stage completed.
 * -17 is a byte-for-byte RAM readback mismatch; -16 is the finite phase budget. */
struct leo_wifi_runtime_report {
 uint32_t attempted,stage,operations,writes,arm_state,ram_state,ram_size,ram_coreinfo,ram_coreinfo_valid;
 uint32_t firmware_verified,nvram_verified,token_verified,token_invalidated;
 uint32_t command,status,address;
 int cleanup_result;
 int result;
};
struct leo_wifi_boot_report {
 uint32_t attempted,stage,arm_release_attempted,arm_released,ht_clock,f2_ready,f2_cis,f2_maxblock;
 uint32_t protocol,mailbox,tx_frames,rx_frames,cdc_request,cdc_status,version_valid,mac_valid,mac_policy;
 uint32_t command,status,address;
 uint8_t mac[6],configured_mac[6];char version[128];
 int result,cleanup_result;
};
struct leo_wifi_report {
 uint32_t stage,command,status,rpc_status,ocr,rca,cccr,caps,cis,f1cis,f1maxblock,vendor,device,chipid;
 uint32_t alp,irq_level,power_steps,cleanup_steps,cleanup_rpc_status;
 /* Requested profile, not measured electrical clock; valid only after readback. */
 uint32_t cis_max_dtr,bus_requested_hz,bus_width,bus_profile_valid;
 /* Optional B0 result is independent of stage-A identity and cleanup. */
 uint32_t inventory_attempted,chip_revision,chip_package,advertised_cores,soc_type;
 uint32_t core_count,inventory_reads,inventory_command,inventory_status;
 uint32_t ram_known,ram_size,ram_coreinfo,ram_coreinfo_valid;
 /* -14 unsupported, -15 invalid/missing, -16 budget; transport errors retained. */
 int inventory_result;
 struct leo_wifi_core cores[LEO_WIFI_CORE_MAX];
 struct leo_wifi_runtime_report runtime;
 struct leo_wifi_boot_report boot;
 int result,cleanup_result;
 uint64_t elapsed_ns;
};
int leo_wifi_diag_requested(int,int);
int leo_wifi_format_report(char *,uint32_t,unsigned,unsigned,const struct leo_wifi_report *);
int leo_wifi_probe(const struct leo_wifi_io *,struct leo_wifi_report *);
/* Explicit destructive preparation: hold ARM reset, reset SOCRAM, measure RAM.
 * No ARM release, function2, firmware execution or RF command. Always attempts
 * full bounded power-off cleanup. Return value/result retain stage-A identity;
 * inspect runtime.attempted/result/stage and cleanup_result separately. */
int leo_wifi_prepare_probe(const struct leo_wifi_io *,struct leo_wifi_report *);
/* External caller must authenticate compatible firmware and unmodified board
 * calibration/MAC provenance. Structural equality alone is not authentication.
 * Writes and verifies all payload bytes while ARM remains reset, then powers
 * off. This API never releases ARM, enables F2, or claims firmware execution. */
struct leo_wifi_firmware {
 const uint8_t *image,*nvram;uint32_t image_size,nvram_size;uint8_t mac[6];
};
int leo_wifi_download_probe(const struct leo_wifi_io *,const struct leo_wifi_firmware *,struct leo_wifi_report *);
enum {LEO_WIFI_MAC_FACTORY_SOURCE=1,LEO_WIFI_MAC_LOCAL_CONFIG=2};
/* Explicit firmware execution, followed by bounded GET_VAR ver/cur_etheraddr
 * and full shutdown. LOCAL_CONFIG is declared port configuration, never factory
 * evidence. Caller authenticates firmware/board calibration and persists MAC. */
int leo_wifi_boot_probe(const struct leo_wifi_io *,const struct leo_wifi_firmware *,unsigned,struct leo_wifi_report *);
/* Live session storage must be zeroed, 8-byte aligned and owned by the caller
 * until close. All methods are externally serialized by one backend lock.
 * Enqueue/receive/ready/enable/snapshot never perform I/O or call the adapter.
 * Poll/ioctl/close run on the owning worker, never outputPacket's call stack. */
struct leo_wifi_session;
#define LEO_WIFI_ETHERNET_MAX 1514U
#define LEO_WIFI_SESSION_QUEUE 4U
struct leo_wifi_session_stats {
 uint32_t active,enabled,tx_queued,rx_queued,tx_accepted,tx_completed,rx_received,dropped;
 uint32_t raw_link,link_up,link_generation,security,association,association_status,association_reason,supplicant_status,scan_pending,scan_generation,scan_status;
 uint32_t association_attempt,association_cdc_status;int association_result;
 uint32_t cdc_request,cdc_status,command,status,address;int fault,last_result,cleanup_result;
 uint32_t candidate_flags,qualification_phase,last_cdc_command;
};
uint32_t leo_wifi_session_size(void);
int leo_wifi_session_open(void *,uint32_t,const struct leo_wifi_io *,const struct leo_wifi_firmware *,unsigned,struct leo_wifi_session **,struct leo_wifi_report *);
int leo_wifi_session_ready(struct leo_wifi_session *,uint8_t[6]);
int leo_wifi_session_enable(struct leo_wifi_session *,int);
/* 0 copied/accepted, 1 full/retry, negative invalid/inactive/faulted. */
int leo_wifi_session_enqueue(struct leo_wifi_session *,const uint8_t *,uint32_t);
/* 1 copied packet, 0 empty, negative invalid/capacity; preserves queued packet
 * on too-small capacity. Caller invokes adapter callbacks only after unlock. */
int leo_wifi_session_receive(struct leo_wifi_session *,uint8_t *,uint32_t,uint32_t *);
int leo_wifi_session_poll(struct leo_wifi_session *,uint32_t,uint32_t);
/* Owning worker only, serialized with poll/ioctl. One GET_SSID or GET_BSSID
 * per invocation, with its own <=2s CDC deadline. Qualifies only a real
 * post-SET_SSID candidate. Query errors remain errors; no DHCP or fake link. */
int leo_wifi_session_qualify(struct leo_wifi_session *,uint32_t);
/* Bounded DHD-style in/out buffer, <=1500 bytes; CDC SET/GET are real wire
 * requests. No automatic association, key, regulatory or RF values chosen. */
int leo_wifi_session_ioctl(struct leo_wifi_session *,uint32_t,int,uint8_t *,uint32_t,uint32_t *,uint32_t);
/* Explicit SSID bytes1..32 only. PMK is exactly32 bytes for WPA2, NULL for OPEN.
 * Returns CDC command acceptance, never association success. Observe qualified
 * link_up via poll/snapshot. Unsupported embedded supplicant is a real error. */
int leo_wifi_session_join(struct leo_wifi_session *,const uint8_t *,uint32_t,unsigned,const uint8_t *);
int leo_wifi_session_disconnect(struct leo_wifi_session *);
/* Radio power save while associated: on=1 stores the firmware's own mode in *saved and selects
 * PM_FAST, on=0 puts *saved back. A refusal by the firmware is not a session fault. */
int leo_wifi_session_power_save(struct leo_wifi_session *,int on,uint32_t *saved);
int leo_wifi_session_scan(struct leo_wifi_session *);
/* security: enum leo_wifi_security derived from capability privacy + RSN/WPA
 * IEs (WPA2_PSK only for RSN with PSK AKM and CCMP pairwise, what join sets).
 * channel: control channel for 11n records, else the chanspec channel. */
struct leo_wifi_scan_entry {uint8_t bssid[6],ssid[32],ssid_size;int16_t rssi;uint16_t chanspec,capability;uint8_t security,channel;};
/* Up to1500 bytes of actual firmware results; validates every record. Returns1
 * when caller entry capacity truncates valid results,0 complete,<0 error. */
int leo_wifi_session_scan_results(struct leo_wifi_session *,struct leo_wifi_scan_entry *,uint32_t,uint32_t *);
/* Runtime scan that keeps an existing association. mode0 "iscan" START,
 * mode1 "iscan" CONTINUE (after a PARTIAL result), mode2 plain WLC_SCAN.
 * Layout/order from pinned wl_iw.c (WL_IW_USE_ISCAN). Not associated: same
 * DOWN/AP0/INFRA1/UP preparation as leo_wifi_session_scan. Completion is the
 * SCAN_COMPLETE event (scan_generation) or the caller's own deadline. */
int leo_wifi_session_scan_request(struct leo_wifi_session *,unsigned);
/* One "iscanresults" GET (<=1500 bytes). status: 0 complete, 1 partial (send
 * CONTINUE and fetch again), 2 pending, 3 aborted, 4 no memory. Entries of one
 * reply may repeat earlier ones; the caller merges by BSSID. Returns as
 * leo_wifi_session_scan_results; -18 malformed reply (not a session fault). */
int leo_wifi_session_iscan_results(struct leo_wifi_session *,struct leo_wifi_scan_entry *,uint32_t,uint32_t *,uint32_t *);
int leo_wifi_session_snapshot(struct leo_wifi_session *,struct leo_wifi_session_stats *,struct leo_wifi_report *);
int leo_wifi_session_close(struct leo_wifi_session *,struct leo_wifi_report *);
#ifdef __cplusplus
}
#endif
#endif
