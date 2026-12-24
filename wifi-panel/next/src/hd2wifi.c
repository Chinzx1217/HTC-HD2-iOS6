/* Panel-facing Wi-Fi API: argument checks + key derivation, then the transport. */
#include "hd2wifi.h"
#include "hd2wifi_transport.h"
#include <string.h>
#include <CommonCrypto/CommonKeyDerivation.h>

static int hex_value(char c) {
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

/* n hex digits -> n/2 bytes; 0 unless every character is a hex digit. */
static int hex_bytes(const char *text, size_t n, uint8_t *out) {
	for (size_t i = 0; i < n; i += 2) {
		int hi = hex_value(text[i]), lo = hex_value(text[i + 1]);
		if (hi < 0 || lo < 0) return 0;
		out[i / 2] = (uint8_t)(hi << 4 | lo);
	}
	return 1;
}

int hd2wifi_derive_key(const uint8_t *ssid, size_t ssid_len, int security,
                       const char *passphrase, uint8_t key[HD2WIFI_KEY_MAX]) {
	if (!key || !ssid || !ssid_len || ssid_len > HD2WIFI_SSID_MAX) return HD2WIFI_ERR_ARGUMENT;
	memset(key, 0, HD2WIFI_KEY_MAX);
	if (security == HD2WIFI_SEC_OPEN) return 0;
	if (!passphrase) return HD2WIFI_ERR_PASSPHRASE;
	size_t n = strlen(passphrase);
	if (security == HD2WIFI_SEC_WEP) {
		if (n == 5 || n == 13) { memcpy(key, passphrase, n); return (int)n; }
		if ((n == 10 || n == 26) && hex_bytes(passphrase, n, key)) return (int)(n / 2);
		return HD2WIFI_ERR_PASSPHRASE;
	}
	if (security != HD2WIFI_SEC_WPA_PSK && security != HD2WIFI_SEC_WPA2_PSK) return HD2WIFI_ERR_ARGUMENT;
	if (n == 64) return hex_bytes(passphrase, 64, key) ? 32 : HD2WIFI_ERR_PASSPHRASE;
	if (n < 8 || n > 63) return HD2WIFI_ERR_PASSPHRASE;
	/* IEEE 802.11i H.4: PMK = PBKDF2(HMAC-SHA1, passphrase, ssid, 4096, 256 bits) */
	if (CCKeyDerivationPBKDF(kCCPBKDF2, passphrase, n, ssid, ssid_len,
	                         kCCPRFHmacAlgSHA1, 4096, key, 32) != 0) {
		memset(key, 0, HD2WIFI_KEY_MAX);
		return HD2WIFI_ERR_FAILED;
	}
	return 32;
}

int hd2wifi_join_with_key(const uint8_t *ssid, size_t ssid_len, int security,
                          const uint8_t *key, size_t key_len) {
	if (!ssid || !ssid_len || ssid_len > HD2WIFI_SSID_MAX || key_len > HD2WIFI_KEY_MAX) return HD2WIFI_ERR_ARGUMENT;
	if (security < HD2WIFI_SEC_OPEN || security > HD2WIFI_SEC_WPA2_PSK) return HD2WIFI_ERR_ARGUMENT;
	if (security == HD2WIFI_SEC_OPEN ? key_len != 0 : !key) return HD2WIFI_ERR_ARGUMENT;
	if ((security == HD2WIFI_SEC_WPA_PSK || security == HD2WIFI_SEC_WPA2_PSK) && key_len != 32) return HD2WIFI_ERR_ARGUMENT;
	if (security == HD2WIFI_SEC_WEP && key_len != 5 && key_len != 13) return HD2WIFI_ERR_ARGUMENT;
	return hd2wifi_transport_join(ssid, ssid_len, security, key, key_len);
}

int hd2wifi_join(const uint8_t *ssid, size_t ssid_len, int security, const char *passphrase) {
	uint8_t key[HD2WIFI_KEY_MAX];
	int n = hd2wifi_derive_key(ssid, ssid_len, security, passphrase, key);
	if (n < 0) return n;
	int result = hd2wifi_join_with_key(ssid, ssid_len, security, key, (size_t)n);
	memset(key, 0, sizeof key);
	return result;
}

int hd2wifi_set_power(int on) { return hd2wifi_transport_set_power(on ? 1 : 0); }
int hd2wifi_scan_start(void) { return hd2wifi_transport_scan_start(); }
int hd2wifi_disconnect(void) { return hd2wifi_transport_disconnect(); }
void hd2wifi_join_over(void) { hd2wifi_transport_join_over(); }

int hd2wifi_forget(const uint8_t *ssid, size_t ssid_len) {
	return !ssid || !ssid_len || ssid_len > HD2WIFI_SSID_MAX ? HD2WIFI_ERR_ARGUMENT : hd2wifi_transport_forget(ssid, ssid_len);
}
int hd2wifi_join_saved(const uint8_t *ssid, size_t ssid_len) {
	return !ssid || !ssid_len || ssid_len > HD2WIFI_SSID_MAX ? HD2WIFI_ERR_ARGUMENT : hd2wifi_transport_join_saved(ssid, ssid_len);
}
int hd2wifi_is_saved(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len) {
	return now->can_forget && ssid_len && now->saved_len == ssid_len && !memcmp(now->saved, ssid, ssid_len);
}
int hd2wifi_is_current(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len) {
	return (now->state == HD2WIFI_STATE_JOINED || now->state == HD2WIFI_STATE_JOINING) &&
	       ssid_len && now->ssid_len == ssid_len && !memcmp(now->ssid, ssid, ssid_len);
}
/* an unreadable status says nothing about the card */
int hd2wifi_forgotten(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len) {
	return now->available && now->can_forget && !hd2wifi_is_saved(now, ssid, ssid_len) && !hd2wifi_is_current(now, ssid, ssid_len);
}
/* As Apple's -[APNetworksController tableView:didSelectRowAtIndexPath:]: the network we are on is left alone. */
int hd2wifi_tap(const hd2wifi_status_t *now, const hd2wifi_network *net, int join_pending, int ask) {
	if (join_pending || !net->ssid_len || hd2wifi_is_current(now, net->ssid, net->ssid_len)) return HD2WIFI_TAP_NOTHING;
	if (net->security == HD2WIFI_SEC_OTHER) return HD2WIFI_TAP_UNSUPPORTED;
	if (net->security == HD2WIFI_SEC_OPEN) return HD2WIFI_TAP_JOIN;
	return hd2wifi_is_saved(now, net->ssid, net->ssid_len) && !ask ? HD2WIFI_TAP_JOIN_SAVED : HD2WIFI_TAP_PASSWORD;
}

int hd2wifi_scan_results(hd2wifi_network *out, int max) {
	if (!out || max <= 0) return HD2WIFI_ERR_ARGUMENT;
	int n = hd2wifi_transport_scan_results(out, max);
	return n > max ? max : n;
}

int hd2wifi_status(hd2wifi_status_t *out) {
	if (!out) return HD2WIFI_ERR_ARGUMENT;
	memset(out, 0, sizeof *out);
	int result = hd2wifi_transport_status(out);
	if (result < 0) memset(out, 0, sizeof *out);      /* unknown never looks connected */
	if (out->ssid_len > HD2WIFI_SSID_MAX) out->ssid_len = 0;
	if (!out->available || !out->power) { out->state = HD2WIFI_STATE_OFF; out->scanning = 0; }
	return result;
}
