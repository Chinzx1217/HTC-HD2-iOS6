/* Fake transport: no kernel. Lets the panel be built and exercised on its own.
 *
 *  - a scan takes 2 s and then shows six made-up networks
 *  - a join takes 2 s; it succeeds, except on "HD2 Fail Test" (always fails)
 *    and on "HD2 WPA2 Test", which only accepts the passphrase "password"
 *    (compared as the real PMK, so the PBKDF2 path is checked on the device)
 *  - radio state lives only in this process
 * Replace by hd2wifi_transport_<real>.c; nothing else depends on this file.
 */
#include "hd2wifi_transport.h"
#include <string.h>
#include <time.h>

struct fake { const char *ssid; uint8_t security; int16_t rssi; uint8_t channel; };
static const struct fake table[] = {
	{"HD2 Open Test", HD2WIFI_SEC_OPEN, -48, 1},
	{"HD2 WPA2 Test", HD2WIFI_SEC_WPA2_PSK, -55, 6},
	{"HD2 WPA Test", HD2WIFI_SEC_WPA_PSK, -70, 11},
	{"HD2 WEP Test", HD2WIFI_SEC_WEP, -82, 3},
	{"HD2 Fail Test", HD2WIFI_SEC_WPA2_PSK, -64, 9},
	{"Caf\xC3\xA9 r\xC3\xA9seau", HD2WIFI_SEC_OPEN, -88, 13},
};
#define COUNT ((int)(sizeof table / sizeof table[0]))

/* PBKDF2-HMAC-SHA1("password", "HD2 WPA2 Test", 4096, 32), computed with Python hashlib */
static const uint8_t wpa2_test_pmk[32] = {
	0x17,0xe8,0x4c,0x65,0x97,0xfb,0x8f,0x67,0xdf,0x25,0x5e,0xb4,0x86,0xa1,0x06,0xa8,
	0x52,0xfa,0x46,0x47,0x6b,0xf8,0x48,0xed,0x71,0x2a,0x0b,0x54,0x56,0xd5,0xaf,0xd8
};

static struct {
	int power, have_results, state, last_error, join_ok;
	time_t scan_until, join_until;
	uint8_t ssid[HD2WIFI_SSID_MAX], ssid_len;
	uint32_t generation;
	uint8_t saved[HD2WIFI_SSID_MAX], saved_len;
} s = {.power = 1};

static void advance(void) {
	time_t now = time(0);
	if (s.scan_until && now >= s.scan_until) { s.scan_until = 0; s.have_results = 1; s.generation++; }
	if (s.state == HD2WIFI_STATE_JOINING && now >= s.join_until) {
		s.state = s.join_ok ? HD2WIFI_STATE_JOINED : HD2WIFI_STATE_FAILED;
		s.last_error = s.join_ok ? HD2WIFI_OK : HD2WIFI_ERR_FAILED;
		if (s.join_ok) { memcpy(s.saved, s.ssid, s.ssid_len); s.saved_len = s.ssid_len; }
	}
}

int hd2wifi_transport_set_power(int on) {
	s.power = on;
	if (!on) { s.state = HD2WIFI_STATE_OFF; s.have_results = 0; s.scan_until = 0; s.ssid_len = 0; s.generation++; }
	else if (s.state == HD2WIFI_STATE_OFF) s.state = HD2WIFI_STATE_IDLE;
	return HD2WIFI_OK;
}

int hd2wifi_transport_scan_start(void) {
	if (!s.power) return HD2WIFI_ERR_UNAVAILABLE;
	if (!s.scan_until) s.scan_until = time(0) + 2;
	return HD2WIFI_OK;
}

int hd2wifi_transport_scan_results(hd2wifi_network *out, int max) {
	advance();
	if (!s.power || !s.have_results) return 0;
	int n = 0;
	for (; n < COUNT && n < max; n++) {
		memset(&out[n], 0, sizeof out[n]);
		out[n].ssid_len = (uint8_t)strlen(table[n].ssid);
		memcpy(out[n].ssid, table[n].ssid, out[n].ssid_len);
		out[n].bssid[0] = 2; out[n].bssid[5] = (uint8_t)n;
		out[n].security = table[n].security;
		out[n].channel = table[n].channel;
		out[n].rssi = table[n].rssi;
	}
	return n;
}

int hd2wifi_transport_status(hd2wifi_status_t *out) {
	advance();
	out->available = 1;
	out->power = (uint8_t)s.power;
	out->scanning = s.scan_until != 0;
	out->state = (uint8_t)(s.power ? (s.state ? s.state : HD2WIFI_STATE_IDLE) : HD2WIFI_STATE_OFF);
	if (out->state == HD2WIFI_STATE_JOINING || out->state == HD2WIFI_STATE_JOINED) {
		memcpy(out->ssid, s.ssid, s.ssid_len); out->ssid_len = s.ssid_len; out->rssi = -55;
	}
	out->last_error = s.last_error;
	out->scan_generation = s.generation;
	out->can_forget = 1;
	memcpy(out->saved, s.saved, s.saved_len); out->saved_len = s.saved_len;
	return HD2WIFI_OK;
}

int hd2wifi_transport_join(const uint8_t *ssid, size_t ssid_len, int security,
                           const uint8_t *key, size_t key_len) {
	(void)security;
	if (!s.power) return HD2WIFI_ERR_UNAVAILABLE;
	memcpy(s.ssid, ssid, ssid_len); s.ssid_len = (uint8_t)ssid_len;
	s.join_ok = !(ssid_len == 13 && !memcmp(ssid, "HD2 Fail Test", 13));
	if (ssid_len == 13 && !memcmp(ssid, "HD2 WPA2 Test", 13))
		s.join_ok = key_len == 32 && !memcmp(key, wpa2_test_pmk, 32);
	s.state = HD2WIFI_STATE_JOINING; s.last_error = HD2WIFI_OK; s.join_until = time(0) + 2;
	return HD2WIFI_OK;
}

int hd2wifi_transport_join_saved(const uint8_t *ssid, size_t ssid_len) {
	memcpy(s.ssid, ssid, ssid_len); s.ssid_len = (uint8_t)ssid_len;
	s.join_ok = 1; s.state = HD2WIFI_STATE_JOINING; s.join_until = time(0) + 2;
	return HD2WIFI_OK;
}
void hd2wifi_transport_join_over(void) {}
int hd2wifi_transport_forget(const uint8_t *ssid, size_t ssid_len) {
	if (s.ssid_len == ssid_len && !memcmp(s.ssid, ssid, ssid_len)) (void)hd2wifi_transport_disconnect();
	if (s.saved_len == ssid_len && !memcmp(s.saved, ssid, ssid_len)) s.saved_len = 0;
	return HD2WIFI_OK;
}

int hd2wifi_transport_disconnect(void) {
	if (s.power) s.state = HD2WIFI_STATE_IDLE;
	s.ssid_len = 0;
	return HD2WIFI_OK;
}
