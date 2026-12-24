#include "hd2wifi.h"
#include "hd2wifi_transport.h"
#include <stdio.h>
#include <string.h>
static int asked;
int hd2wifi_transport_status(hd2wifi_status_t *o) { (void)o; return HD2WIFI_ERR_UNAVAILABLE; }
int hd2wifi_transport_scan_results(hd2wifi_network *o, int m) { (void)o; (void)m; return 0; }
int hd2wifi_transport_scan_start(void) { return 0; }
int hd2wifi_transport_join(const uint8_t *s, size_t n, int c, const uint8_t *k, size_t l) { (void)s; (void)n; (void)c; (void)k; (void)l; return 0; }
int hd2wifi_transport_disconnect(void) { return 0; }
int hd2wifi_transport_set_power(int on) { return on * 0; }
int hd2wifi_transport_forget(const uint8_t *s, size_t n) { (void)s; (void)n; asked++; return 0; }
int hd2wifi_transport_join_saved(const uint8_t *s, size_t n) { (void)s; (void)n; asked++; return 0; }
void hd2wifi_transport_join_over(void) {}

static hd2wifi_status_t now;
static hd2wifi_network net(const char *name, int security) {
	hd2wifi_network n; memset(&n, 0, sizeof n);
	n.ssid_len = (uint8_t)strlen(name); memcpy(n.ssid, name, n.ssid_len); n.security = (uint8_t)security; return n;
}
static void on(const char *name, int state) { now.state = (uint8_t)state; now.ssid_len = (uint8_t)strlen(name); memcpy(now.ssid, name, now.ssid_len); }
static void saved(const char *name) { now.saved_len = (uint8_t)strlen(name); memcpy(now.saved, name, now.saved_len); }
static int bad;
#define IS(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
#define U(s) (const uint8_t *)s, strlen(s)
int main(void) {
	hd2wifi_network a = net("made-up A", HD2WIFI_SEC_WPA2_PSK), b = net("made-up B", HD2WIFI_SEC_WPA2_PSK),
	                o = net("made-up open", HD2WIFI_SEC_OPEN), x = net("made-up X", HD2WIFI_SEC_OTHER), none = net("", HD2WIFI_SEC_OPEN);
	now.available = now.power = now.can_forget = 1;
	on("made-up A", HD2WIFI_STATE_JOINED); saved("made-up A");
	IS(hd2wifi_tap(&now, &a, 0, 0) == HD2WIFI_TAP_NOTHING);          /* the connected row: never dropped, never joined again */
	IS(hd2wifi_tap(&now, &a, 0, 1) == HD2WIFI_TAP_NOTHING);
	IS(hd2wifi_tap(&now, &b, 0, 0) == HD2WIFI_TAP_PASSWORD);
	IS(hd2wifi_tap(&now, &o, 0, 0) == HD2WIFI_TAP_JOIN);
	IS(hd2wifi_tap(&now, &x, 0, 0) == HD2WIFI_TAP_UNSUPPORTED);
	IS(hd2wifi_tap(&now, &b, 1, 0) == HD2WIFI_TAP_NOTHING);          /* while one is being joined */
	IS(hd2wifi_tap(&now, &none, 0, 0) == HD2WIFI_TAP_NOTHING);
	IS(!hd2wifi_forgotten(&now, U("made-up A")));
	on("made-up A", HD2WIFI_STATE_JOINING);
	IS(hd2wifi_tap(&now, &a, 0, 0) == HD2WIFI_TAP_NOTHING);
	on("", HD2WIFI_STATE_IDLE);
	IS(hd2wifi_tap(&now, &a, 0, 0) == HD2WIFI_TAP_JOIN_SAVED);       /* no password again */
	IS(hd2wifi_tap(&now, &a, 0, 1) == HD2WIFI_TAP_PASSWORD);         /* it did not work */
	IS(!hd2wifi_forgotten(&now, U("made-up A")));                    /* left, but still on the card */
	now.can_forget = 0;                                              /* today's kernel */
	IS(hd2wifi_tap(&now, &a, 0, 0) == HD2WIFI_TAP_PASSWORD);
	IS(!hd2wifi_is_saved(&now, U("made-up A")) && !hd2wifi_forgotten(&now, U("made-up A")));
	now.can_forget = 1; now.saved_len = 0;
	IS(hd2wifi_forgotten(&now, U("made-up A")) && hd2wifi_tap(&now, &a, 0, 0) == HD2WIFI_TAP_PASSWORD);
	on("made-up A", HD2WIFI_STATE_JOINED);
	IS(!hd2wifi_forgotten(&now, U("made-up A")));
	now.available = 0; on("", 0);
	IS(!hd2wifi_forgotten(&now, U("made-up A")));                    /* unreadable is not gone */
	saved("made-up A2"); now.available = 1;
	IS(!hd2wifi_is_saved(&now, U("made-up A")));
	IS(hd2wifi_forget(U("")) == HD2WIFI_ERR_ARGUMENT && hd2wifi_join_saved(a.ssid, 33) == HD2WIFI_ERR_ARGUMENT && !asked);
	IS(!hd2wifi_forget(U("made-up A")) && !hd2wifi_join_saved(U("made-up A")) && asked == 2);
	puts(bad ? "page: FAILED" : "page: OK");
	return bad;
}
