# Explicit real association and bounded scan

This follows a09e16d7. Ordinary probe/boot-query defaults do not change. The
owner must explicitly open a session with authenticated board/firmware inputs
and a declared persisted MAC, then call the new APIs. No configured SSID means
no join; normal integration should leave the radio off without configuration.

`leo_wifi_session_join(session, ssid_bytes, size, security, pmk32)` takes1..32
SSID bytes. Security1 is explicitly OPEN (PMK must be NULL); security2 is
WPA2-PSK with exactly32 binary PMK bytes. The host derives PBKDF2-SHA1/4096 from
password and SSID; native code receives the PMK, never a password. No other
security or implicit downgrade is supported. Joining returns actual CDC
command acceptance, not association or Internet success.

The real sequence is WLC_DOWN3; read/merge/write event_msgs (16-byte existing
mask preserved); station WLC_SET_AP118=0, SET_INFRA20=1, SET_AUTH22=0;
SET_WPA_AUTH165=0 or0x80, SET_WSEC134=0 orAES4; WPA2 sup_wpa=1; WLC_UP2;
WPA2 WLC_SET_WSEC_PMK268; WLC_SET_SSID26 with exact36-byte wlc_ssid_t. On
switching from enabled firmware supplicant to explicit OPEN, sup_wpa=0 must
also succeed. The32 PMK bytes are converted to64 hexadecimal characters in
68-byte wsec_pmk_t (key_len64, PASSPHRASE flag1), matching pinned wl_iw.c's
PMK path. Transient buffers are explicitly wiped. No country/channel/power or
calibration value is changed. Firmware command errors stop the sequence and
attempt DOWN; transport faults poison the session and require owner close.
At most12 setup commands,2 seconds each, plus2-second failure DOWN cleanup.

The pinned Linux host normally uses an external supplicant; it does not prove
this firmware implements sup_wpa. Its absence among firmware strings is not a
capability verdict. An actual successful SET sup_wpa is required. A firmware
rejection is returned with retained association_result and raw
association_cdc_status. PMK injection alone never qualifies WPA2. If rejected,
use a proven compatible firmware with embedded supplicant or implement a real
host EAPOL supplicant. Never silently fall back to OPEN.

Poll decodes authenticated-format Broadcom network-order event headers:
SET_SSID0, LINK16, PSK_SUP46, DEAUTH5/6, DISASSOC11/12, SCAN_COMPLETE26.
OPEN requires successful SET_SSID plus LINK with the same valid BSSID. WPA2
also requires matching PSK_SUP status WLC_SUP_KEYED6. Before publishing
link_up, poll issues actual WLC_GET_SSID25 and GET_BSSID23 and verifies the
configured SSID and current BSSID. These controls consume only the remaining
original poll budget; insufficient budget defers qualification. This prevents
old event candidates from qualifying a different current network. Join clears
all prior event/key/BSSID caches and queues; each attempt starts with DOWN.
Thirty seconds without qualified link expires the attempt in poll; no autojoin
or automatic retry occurs. Failure/deauth/link-down clears qualification.

Stats expose association_attempt, association (pending or established),
security, association_result, association_status/reason,
association_cdc_status, supplicant_status and link_up/generation. Firmware
status/reason values remain raw. A parent worker maps actual qualified link
to the adapter after unlocking, and separately requests DHCP. This backend
never claims an IP address or Internet access.

`leo_wifi_session_disconnect` clears association/queues then sends bounded
DOWN. `scan` is explicit, refuses an active association, prepares station mode
and sends WLC_SCAN50 with64-byte wl_scan_params: broadcast BSSID, any BSS,
firmware scan defaults (-1 times/probes), zero channel list. SCAN_COMPLETE
updates scan_pending/status/generation;30 seconds expires it. `scan_results`
issues real WLC_SCAN_RESULTS51 with1500-byte capacity, validates version108,
all record/count/SSID/IE bounds, then copies BSSID/SSID/RSSI/chanspec/capability.
Caller entry truncation returns1 explicitly. Firmware buffer-too-small errors
remain real errors; no fabricated or partial unvalidated networks are returned.

Primary definitions: tytung/android_kernel_htcleo-2.6.32 commit
52a4109e13f877d4bf97cbf03d3b640fa9cd98ce, bcm4329/include/wlioctl.h,
include/proto/bcmevent.h, wl_iw.c and dhd_linux.c. Those are source facts; the
actual phone's remaining topology/RAM inventory and firmware compatibility
still need physical evidence. Fifteen ASan/UBSan tests run the actual native C
against synthetic MMIO/F2 endpoints, including command rejection at every
setup step, strict WPA2 events, reconnect reset, wrong current SSID/BSSID,
transport poison and scan result bounds. Host tests prove implementation
behavior, not handset connectivity.
