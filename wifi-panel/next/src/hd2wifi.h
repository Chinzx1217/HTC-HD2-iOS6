/* HD2 Wi-Fi panel <-> driver interface (user-space side).
 *
 * The Settings panel only ever calls the functions in this header.
 * hd2wifi.c implements them: it turns a passphrase into key material
 * (WPA/WPA2: PMK = PBKDF2-HMAC-SHA1(passphrase, ssid, 4096, 32)) and hands
 * everything else to the transport (hd2wifi_transport.h), which is the one
 * file that knows how to talk to the kernel driver.
 *
 * Threading contract: every function except hd2wifi_derive_key() is called
 * on the Settings main thread and must return quickly (the kernel side does
 * the real work asynchronously; progress is observed through hd2wifi_status
 * and hd2wifi_scan_results, polled about once a second).
 * hd2wifi_derive_key() is pure computation and is called on a worker thread.
 */
#ifndef HD2WIFI_H
#define HD2WIFI_H
#include <stddef.h>
#include <stdint.h>

#define HD2WIFI_SSID_MAX 32
#define HD2WIFI_MAX_NETWORKS 48
#define HD2WIFI_KEY_MAX 32

enum hd2wifi_security {
	HD2WIFI_SEC_OPEN = 0,
	HD2WIFI_SEC_WEP = 1,
	HD2WIFI_SEC_WPA_PSK = 2,
	HD2WIFI_SEC_WPA2_PSK = 3,
	HD2WIFI_SEC_OTHER = 4       /* protected in a way the driver cannot join: listed with a lock, never joined */
};

enum hd2wifi_state {
	HD2WIFI_STATE_OFF = 0,      /* radio off */
	HD2WIFI_STATE_IDLE = 1,     /* on, not associated */
	HD2WIFI_STATE_JOINING = 2,  /* association / 4-way handshake running */
	HD2WIFI_STATE_JOINED = 3,   /* associated and keys installed */
	HD2WIFI_STATE_FAILED = 4    /* last join failed; see last_error */
};

enum hd2wifi_error {
	HD2WIFI_OK = 0,
	HD2WIFI_ERR_UNAVAILABLE = -1,   /* driver / service not there */
	HD2WIFI_ERR_ARGUMENT = -2,
	HD2WIFI_ERR_PASSPHRASE = -3,    /* passphrase has a length/format the security type cannot use */
	HD2WIFI_ERR_BUSY = -4,
	HD2WIFI_ERR_FAILED = -5         /* join refused, wrong key, timeout, ... */
};

typedef struct {
	uint8_t ssid[HD2WIFI_SSID_MAX];  /* raw bytes, not NUL terminated */
	uint8_t ssid_len;                /* 0 = hidden */
	uint8_t bssid[6];
	uint8_t security;                /* enum hd2wifi_security */
	uint8_t channel;
	int16_t rssi;                    /* dBm */
} hd2wifi_network;

typedef struct {
	uint8_t available;               /* driver present and usable */
	uint8_t power;                   /* radio on */
	uint8_t scanning;                /* a scan is running */
	uint8_t state;                   /* enum hd2wifi_state */
	uint8_t ssid[HD2WIFI_SSID_MAX];  /* network being joined / joined */
	uint8_t ssid_len;
	int16_t rssi;
	int32_t last_error;              /* enum hd2wifi_error of the last join */
	uint32_t scan_generation;        /* bumps whenever the scan table changed */
	uint8_t can_forget;              /* the driver has the commands behind hd2wifi_forget() and hd2wifi_join_saved() */
	uint8_t saved_len;               /* the one network the driver keeps over a restart; 0 = none */
	uint8_t saved[HD2WIFI_SSID_MAX];
	char interface_name[16];         /* "en0"; "" = not there yet */
} hd2wifi_status_t;

int hd2wifi_set_power(int on);
int hd2wifi_scan_start(void);
/* Copies up to max entries; returns the number copied (>= 0) or an error. */
int hd2wifi_scan_results(hd2wifi_network *out, int max);
int hd2wifi_status(hd2wifi_status_t *out);
int hd2wifi_disconnect(void);
/* Leaves the network and takes its name and key off the memory card. Only asked here: it is done when
 * hd2wifi_forgotten() says so with a new status. */
int hd2wifi_forget(const uint8_t *ssid, size_t ssid_len);
int hd2wifi_forgotten(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len);
/* Joins the saved network with its saved key. */
int hd2wifi_join_saved(const uint8_t *ssid, size_t ssid_len);
/* The user was told that the join failed: go back to the saved network, if that is another one. */
void hd2wifi_join_over(void);

/* What a tap on a network's row does. ask: the saved key did not work the last time. */
enum hd2wifi_tap { HD2WIFI_TAP_NOTHING, HD2WIFI_TAP_JOIN, HD2WIFI_TAP_JOIN_SAVED, HD2WIFI_TAP_PASSWORD, HD2WIFI_TAP_UNSUPPORTED };
int hd2wifi_tap(const hd2wifi_status_t *now, const hd2wifi_network *net, int join_pending, int ask);
int hd2wifi_is_saved(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len);
int hd2wifi_is_current(const hd2wifi_status_t *now, const uint8_t *ssid, size_t ssid_len);   /* joined or being joined */

/* passphrase -> key material for the given security type.
 * WPA/WPA2: 8..63 characters -> 32-byte PMK (PBKDF2-HMAC-SHA1, 4096 rounds,
 *           salt = SSID), or 64 hex digits -> those 32 bytes.
 * WEP:      5 or 13 characters -> those bytes, 10 or 26 hex digits -> 5/13 bytes.
 * OPEN:     no key (returns 0 bytes).
 * Returns the key length or a negative hd2wifi_error. Worker-thread safe. */
int hd2wifi_derive_key(const uint8_t *ssid, size_t ssid_len, int security,
                       const char *passphrase, uint8_t key[HD2WIFI_KEY_MAX]);
/* Starts a join with ready key material (main thread). */
int hd2wifi_join_with_key(const uint8_t *ssid, size_t ssid_len, int security,
                          const uint8_t *key, size_t key_len);
/* Convenience: derive + join in one call (blocks for the PBKDF2 time). */
int hd2wifi_join(const uint8_t *ssid, size_t ssid_len, int security, const char *passphrase);
#endif
