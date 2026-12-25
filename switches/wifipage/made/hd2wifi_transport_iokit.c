/* Real transport: the IOS6LeoWiFiController kernel service (leo_wifi_runtime.h).
 *
 * Commands  IORegistryEntrySetCFProperties(service, {HD2WiFiCommand = "scan" |
 *           "join" | "disconnect" | "reconnect" | "refresh" | "forget", [SSID data 1..32],
 *           [PMK data 32], [Saved = true]})  - the kernel only queues the request.
 * Results   properties HD2WiFiStatus and HD2WiFiScan (dictionaries published
 *           by the driver's worker). Signed values are 32-bit two's complement.
 * Every call here is one short IOKit call; nothing waits for the radio.
 *
 * The driver has no "radio off": the Wi-Fi switch is the state of a notification, shared with the quick switches
 * (off = disconnect + stop showing networks, on = reconnect, else scan).
 * Only a 32-byte PMK is ever sent, never a passphrase.
 */
#include "hd2wifi_transport.h"
#include <notify.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

/* IOKit has no public iOS headers; these are its real armv7 exports. */
typedef unsigned int hd2_port;
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern hd2_port IOServiceGetMatchingService(hd2_port master, CFDictionaryRef matching);
extern CFTypeRef IORegistryEntryCreateCFProperty(hd2_port entry, CFStringRef key, CFAllocatorRef allocator, unsigned options);
extern int IORegistryEntrySetCFProperties(hd2_port entry, CFTypeRef properties);

enum { K_OFF = 0, K_STARTING = 1, K_IDLE = 2, K_JOINING = 3, K_CONNECTED = 4, K_FAULT = 5 };
enum { K_SEC_OPEN = 1, K_SEC_WPA2 = 2 };

static struct {
	hd2_port service;
	int switched_off;                  /* the switch, when the shared state cannot be had */
	int join_ours, join_failed, join_error;
	unsigned join_attempt0;            /* JoinAttempt when our join was sent */
	uint8_t ssid[HD2WIFI_SSID_MAX], ssid_len;
} t;

/* 1 = switched off, 2 = switched on although the plane is on. The state lives as long as somebody listens: SpringBoard with leo-switches.dylib, or this process */
#define WIFI_OFF_STATE "org.htcleo.wifi.off"
static int off_token(void) {
	static int token = -1, asked;
	if (!asked++ && notify_register_check(WIFI_OFF_STATE, &token)) token = -1;
	return token;
}

/* Airplane mode, from the file that Apple's own switch writes */
extern const void *SCPreferencesCreate(CFAllocatorRef allocator, CFStringRef name, CFStringRef file);
extern CFTypeRef SCPreferencesGetValue(const void *preferences, CFStringRef key);
extern void SCPreferencesSynchronize(const void *preferences);
static int plane(void) {
	static const void *radios;
	if (!radios) radios = SCPreferencesCreate(0, CFSTR("HD2WiFiSettings"), CFSTR("com.apple.radios.plist"));
	else SCPreferencesSynchronize(radios);
	CFTypeRef v = radios ? SCPreferencesGetValue(radios, CFSTR("AirplaneMode")) : 0;
	return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}

static void set_state(int state) {
	int token = off_token();
	t.switched_off = state;
	if (token >= 0) { (void)notify_set_state(token, (uint64_t)state); (void)notify_post(WIFI_OFF_STATE); }
}

static void set_off(int off) { set_state(off ? 1 : plane() ? 2 : 0); }

/* airplane mode leaves the network: that is off too, until somebody joins or switches on by hand (2) */
static CFDictionaryRef copy_dictionary(CFStringRef key);
static int get_number(CFDictionaryRef d, CFStringRef key, int32_t *out);
static int is_off(void) {
	uint64_t state = 0;
	int32_t driver = K_IDLE;
	int token = off_token();
	if (token < 0 || notify_get_state(token, &state)) state = (uint64_t)t.switched_off;
	if (state == 1) return 1;
	if (!plane()) { if (state) set_state(0); return 0; }
	if (state == 2) return 0;
	CFDictionaryRef d = copy_dictionary(CFSTR("HD2WiFiStatus"));
	if (d) { (void)get_number(d, CFSTR("State"), &driver); CFRelease(d); }
	return driver != K_JOINING && driver != K_CONNECTED;
}

static hd2_port service(void) {
	if (!t.service) {
		CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
		if (match) t.service = IOServiceGetMatchingService(0, match);   /* consumes match */
	}
	return t.service;
}

static CFDictionaryRef copy_dictionary(CFStringRef key) {
	hd2_port s = service();
	if (!s) return 0;
	CFTypeRef value = IORegistryEntryCreateCFProperty(s, key, 0, 0);
	if (value && CFGetTypeID(value) != CFDictionaryGetTypeID()) { CFRelease(value); value = 0; }
	return value;
}

static int get_number(CFDictionaryRef d, CFStringRef key, int32_t *out) {
	CFTypeRef v = CFDictionaryGetValue(d, key);
	int64_t n = 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType(v) ||
	    !CFNumberGetValue(v, kCFNumberSInt64Type, &n)) return 0;
	*out = (int32_t)(uint32_t)n;       /* 32-bit two's complement */
	return 1;
}

static int get_bool(CFDictionaryRef d, CFStringRef key) {
	CFTypeRef v = CFDictionaryGetValue(d, key);
	return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}

/* Copies a data value of min..max bytes; returns its length, or -1. */
static int get_data(CFDictionaryRef d, CFStringRef key, uint8_t *out, int min, int max) {
	CFTypeRef v = CFDictionaryGetValue(d, key);
	if (!v || CFGetTypeID(v) != CFDataGetTypeID()) return -1;
	CFIndex n = CFDataGetLength(v);
	if (n < min || n > max) return -1;
	if (n) memcpy(out, CFDataGetBytePtr(v), (size_t)n);
	return (int)n;
}

static int send(CFStringRef name, const uint8_t *ssid, size_t ssid_len, const uint8_t *pmk, int saved) {
	hd2_port s = service();
	if (!s) return HD2WIFI_ERR_UNAVAILABLE;
	CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 4, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (!d) return HD2WIFI_ERR_FAILED;
	int ok = 1;
	CFDictionarySetValue(d, CFSTR("HD2WiFiCommand"), name);
	if (ssid) {
		CFDataRef data = CFDataCreate(0, ssid, (CFIndex)ssid_len);
		if (data) { CFDictionarySetValue(d, CFSTR("SSID"), data); CFRelease(data); } else ok = 0;
	}
	if (pmk) {
		CFDataRef data = CFDataCreate(0, pmk, 32);
		if (data) { CFDictionarySetValue(d, CFSTR("PMK"), data); CFRelease(data); } else ok = 0;
	}
	if (saved) CFDictionarySetValue(d, CFSTR("Saved"), kCFBooleanTrue);
	int kr = ok ? IORegistryEntrySetCFProperties(s, d) : -1;
	CFRelease(d);
	return kr == 0 ? HD2WIFI_OK : HD2WIFI_ERR_FAILED;
}

static int command(CFStringRef name, const uint8_t *ssid, size_t ssid_len, const uint8_t *pmk) {
	return send(name, ssid, ssid_len, pmk, 0);
}

static int map_security(int32_t kernel) {
	return kernel == K_SEC_OPEN ? HD2WIFI_SEC_OPEN : kernel == K_SEC_WPA2 ? HD2WIFI_SEC_WPA2_PSK : HD2WIFI_SEC_OTHER;
}

int hd2wifi_transport_status(hd2wifi_status_t *out) {
	CFDictionaryRef d = copy_dictionary(CFSTR("HD2WiFiStatus"));
	if (!d) return HD2WIFI_ERR_UNAVAILABLE;
	int32_t state = 0, rssi = 0, generation = 0, attempt = 0, result = 0, fault = 0;
	uint8_t ssid[HD2WIFI_SSID_MAX];
	int valid = get_number(d, CFSTR("State"), &state) && state >= K_OFF && state <= K_FAULT;
	int ssid_len = valid ? get_data(d, CFSTR("SSID"), ssid, 0, HD2WIFI_SSID_MAX) : -1;
	(void)get_number(d, CFSTR("RSSI"), &rssi);
	(void)get_number(d, CFSTR("ScanGeneration"), &generation);
	(void)get_number(d, CFSTR("JoinAttempt"), &attempt);
	(void)get_number(d, CFSTR("JoinResult"), &result);
	(void)get_number(d, CFSTR("Fault"), &fault);
	int scanning = get_bool(d, CFSTR("Scanning")), saved_len = -1;
	int32_t can_forget = 0;
	(void)get_number(d, CFSTR("CanForget"), &can_forget);
	if (can_forget > 0) saved_len = get_data(d, CFSTR("Saved"), out->saved, 0, HD2WIFI_SSID_MAX);
	CFTypeRef name = CFDictionaryGetValue(d, CFSTR("InterfaceName"));
	if (!name || CFGetTypeID(name) != CFStringGetTypeID() ||
	    !CFStringGetCString(name, out->interface_name, sizeof out->interface_name, kCFStringEncodingASCII)) out->interface_name[0] = 0;
	CFRelease(d);
	if (!valid) return HD2WIFI_ERR_UNAVAILABLE;
	if (ssid_len < 0) ssid_len = 0;

	out->available = 1;
	out->can_forget = can_forget > 0;
	out->saved_len = (uint8_t)(saved_len > 0 ? saved_len : 0);
	out->power = !is_off();
	out->scanning = (uint8_t)(scanning || state == K_STARTING);
	out->scan_generation = (uint32_t)generation;
	out->rssi = (int16_t)rssi;
	int same = t.ssid_len && ssid_len == t.ssid_len && !memcmp(ssid, t.ssid, t.ssid_len);
	if (t.join_ours) {
		/* our join is queued or running: the driver's status may still be the old one */
		if (state == K_CONNECTED && same) t.join_ours = 0;
		else if ((uint32_t)attempt != t.join_attempt0 && state != K_JOINING && (result || state == K_FAULT)) {
			t.join_ours = 0; t.join_failed = 1; t.join_error = result ? result : fault;
			(void)command(CFSTR("disconnect"), 0, 0, 0);   /* stop the driver's automatic retries */
		}
	}
	if (t.join_ours) {
		out->state = HD2WIFI_STATE_JOINING;
		memcpy(out->ssid, t.ssid, t.ssid_len); out->ssid_len = t.ssid_len;
	} else if (t.join_failed) {
		out->state = HD2WIFI_STATE_FAILED;
		out->last_error = HD2WIFI_ERR_FAILED;
	} else if (state == K_CONNECTED || state == K_JOINING) {
		out->state = state == K_CONNECTED ? HD2WIFI_STATE_JOINED : HD2WIFI_STATE_JOINING;
		memcpy(out->ssid, ssid, (size_t)ssid_len); out->ssid_len = (uint8_t)ssid_len;
	} else {
		out->state = HD2WIFI_STATE_IDLE;
	}
	return HD2WIFI_OK;
}

int hd2wifi_transport_scan_results(hd2wifi_network *out, int max) {
	if (is_off()) return 0;
	CFDictionaryRef d = copy_dictionary(CFSTR("HD2WiFiScan"));
	if (!d) return 0;
	int count = 0;
	CFTypeRef list = CFDictionaryGetValue(d, CFSTR("Networks"));
	if (list && CFGetTypeID(list) == CFArrayGetTypeID()) {
		CFIndex n = CFArrayGetCount(list);
		for (CFIndex i = 0; i < n && count < max; i++) {
			CFTypeRef item = CFArrayGetValueAtIndex(list, i);
			if (!item || CFGetTypeID(item) != CFDictionaryGetTypeID()) continue;
			hd2wifi_network net;
			int32_t channel = 0, rssi = 0, security = 0;
			memset(&net, 0, sizeof net);
			int ssid_len = get_data(item, CFSTR("SSID"), net.ssid, 0, HD2WIFI_SSID_MAX);
			if (ssid_len < 0 || get_data(item, CFSTR("BSSID"), net.bssid, 6, 6) != 6 ||
			    !get_number(item, CFSTR("RSSI"), &rssi) || !get_number(item, CFSTR("Security"), &security)) continue;
			(void)get_number(item, CFSTR("Channel"), &channel);
			net.ssid_len = (uint8_t)ssid_len;
			net.channel = (uint8_t)channel;
			net.rssi = (int16_t)(rssi < -32768 ? -32768 : rssi > 0 ? 0 : rssi);
			net.security = (uint8_t)map_security(security);
			out[count++] = net;
		}
	}
	CFRelease(d);
	return count;
}

int hd2wifi_transport_scan_start(void) {
	if (is_off()) return HD2WIFI_ERR_UNAVAILABLE;
	return command(CFSTR("scan"), 0, 0, 0);
}

static int join(const uint8_t *ssid, size_t ssid_len, const uint8_t *key, int saved) {
	int32_t attempt = 0;
	CFDictionaryRef d = copy_dictionary(CFSTR("HD2WiFiStatus"));
	if (d) { (void)get_number(d, CFSTR("JoinAttempt"), &attempt); CFRelease(d); }
	int result = send(CFSTR("join"), ssid, ssid_len, key, saved);
	if (result != HD2WIFI_OK) return result;
	memcpy(t.ssid, ssid, ssid_len); t.ssid_len = (uint8_t)ssid_len;
	t.join_ours = 1; t.join_failed = 0; t.join_attempt0 = (uint32_t)attempt; set_off(0);
	return HD2WIFI_OK;
}

int hd2wifi_transport_join(const uint8_t *ssid, size_t ssid_len, int security,
                           const uint8_t *key, size_t key_len) {
	if (security != HD2WIFI_SEC_OPEN && !(security == HD2WIFI_SEC_WPA2_PSK && key && key_len == 32))
		return HD2WIFI_ERR_ARGUMENT;       /* the driver joins open and WPA2-PSK only */
	return join(ssid, ssid_len, security == HD2WIFI_SEC_OPEN ? 0 : key, 0);
}

int hd2wifi_transport_join_saved(const uint8_t *ssid, size_t ssid_len) { return join(ssid, ssid_len, 0, 1); }

/* no join_ours: whether the way back works is not something the user asked for */
void hd2wifi_transport_join_over(void) {
	hd2wifi_status_t now;
	int back = 0;
	t.join_ours = t.join_failed = 0;
	memset(&now, 0, sizeof now);
	if (!is_off() && hd2wifi_transport_status(&now) == HD2WIFI_OK && now.can_forget && now.saved_len)
		back = now.saved_len != t.ssid_len || memcmp(now.saved, t.ssid, t.ssid_len);
	if (back) (void)send(CFSTR("join"), now.saved, now.saved_len, 0, 1);
}

int hd2wifi_transport_forget(const uint8_t *ssid, size_t ssid_len) {
	if (t.ssid_len == ssid_len && !memcmp(t.ssid, ssid, ssid_len)) { t.join_ours = t.join_failed = 0; t.ssid_len = 0; }
	return command(CFSTR("forget"), ssid, ssid_len, 0);
}

int hd2wifi_transport_disconnect(void) {
	t.join_ours = 0; t.join_failed = 0;
	return command(CFSTR("disconnect"), 0, 0, 0);
}

int hd2wifi_transport_set_power(int on) {
	t.join_ours = 0; t.join_failed = 0;
	if (!on) { set_off(1); return command(CFSTR("disconnect"), 0, 0, 0); }
	set_off(0);
	/* back on: rejoin the remembered network; if the driver cannot, at least scan */
	int result = command(CFSTR("reconnect"), 0, 0, 0);
	return result == HD2WIFI_OK ? result : command(CFSTR("scan"), 0, 0, 0);
}
