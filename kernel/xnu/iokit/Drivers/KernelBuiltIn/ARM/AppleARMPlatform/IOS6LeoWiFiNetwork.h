#ifndef IOS6_LEO_WIFI_NETWORK_H
#define IOS6_LEO_WIFI_NETWORK_H
#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif
/* This is a native BSD Ethernet ifnet over the real WLAN transport, not IO80211.
 * All callbacks are thread-context calls. transmit MUST be a bounded,
 * nonblocking copy into a real backend queue: no SDIO/CDC waits here. */
#define LEO_WIFI_NETWORK_BACKEND_VERSION 1U
#define LEO_WIFI_NETWORK_MAX_FRAME 1514U /* Ethernet header + MTU1500, no FCS */
#define LEO_WIFI_NETWORK_MIN_FRAME 14U
enum LeoWiFiNetworkTx { LEO_WIFI_TX_ACCEPTED=0,LEO_WIFI_TX_RETRY=1 };
struct LeoWiFiNetworkBackend {
 uint32_t version;
 bool (*ready)(void *context,uint8_t actual_mac[6]); /* cached real readiness */
 int (*enable)(void *context);
 void (*disable)(void *context); /* stop data + discard pending TX */
 int (*transmit)(void *context,const uint8_t *frame,uint32_t bytes);
 /* Optional real filter controls. Unsupported until implemented by backend. */
 int (*multicast)(void *context,bool active);
 int (*promiscuous)(void *context,bool active);
};
struct LeoWiFiNetworkHandle;
static inline bool leo_wifi_network_mac_valid(const uint8_t *mac) {
 if(!mac||(mac[0]&1U))return false;
 uint8_t any=0;for(unsigned i=0;i<6;++i)any|=mac[i];return any!=0;
}
static inline bool leo_wifi_network_frame_valid(const void *p,uint32_t n) {
 return p&&n>=LEO_WIFI_NETWORK_MIN_FRAME&&n<=LEO_WIFI_NETWORK_MAX_FRAME;
}
#ifdef __cplusplus
extern "C" {
#endif
/* provider is an IOService*. Backend/context must outlive this handle.
 * Call start only after BSD networking initialization. provider is reserved.
 * start never opens firmware or invents a MAC; ready must already prove both.
 * RX/link/credit callouts must happen AFTER releasing every backend lock used
 * by enable/disable/transmit, and never from IRQ context.
 *
 * enable reports no link itself. A later real association/link event must call
 * physical_link. Disable may not wait for a callout that is waiting on this
 * data gate. The owner serializes callback drain/lifetime with stop:
 * suppress and drain callouts before stop; do not use the handle afterwards. */
struct LeoWiFiNetworkHandle *leo_wifi_network_start(void *provider,
 const struct LeoWiFiNetworkBackend *backend,void *context);
void leo_wifi_network_stop(struct LeoWiFiNetworkHandle *);
bool leo_wifi_network_receive_ethernet(struct LeoWiFiNetworkHandle *,
 const uint8_t *frame,uint32_t bytes);
void leo_wifi_network_physical_link(struct LeoWiFiNetworkHandle *,bool active);
void leo_wifi_network_tx_ready(struct LeoWiFiNetworkHandle *);
bool leo_wifi_network_copy_name(struct LeoWiFiNetworkHandle *,char *,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
