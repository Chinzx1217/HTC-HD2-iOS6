/* Wi-Fi strength icon in the status bar.
 *
 * SpringBoard asks Apple's wifid for the icon, and wifid does not know this
 * driver. SpringBoard's status bar server also takes override data (UIKit
 * +[UIStatusBarServer postStatusBarOverrideData:]) from a process with the
 * entitlement com.apple.UIKit.status-bar-override-allow. This sends the same
 * message without loading UIKit.
 *
 * Layout read from UIKit-2380.17 (iOS 6.1.6),
 * +[UIStatusBar getData:forRequestedData:withOverrides:]:
 *   0x000 u8[24]  item enabled flags; item 5 = DataNetwork
 *   0x018 u32     which values are overridden: 0x200 Wi-Fi bars, 0x400 network type
 *   0x01c         the values (0x7ac bytes): u8[24] item shown; +0x5f8 Wi-Fi bars, +0x5fc type, 5 = Wi-Fi
 */
#include "runtime_abi.h"
extern leo_u32 bootstrap_port, mach_task_self_;
extern int bootstrap_look_up(leo_u32, const char *, leo_u32 *);
extern int mach_msg(void *, int, leo_u32, leo_u32, leo_u32, leo_u32, leo_u32);
extern int mach_port_deallocate(leo_u32, leo_u32);

enum { OVERRIDE_BYTES = 0x7c8, ITEM_DATA_NETWORK = 5, HAS_BARS = 0x200, HAS_TYPE = 0x400, TYPE_WIFI = 5,
       DRIVER_CONNECTED = 4, REPOST_TICKS = 10 /* SpringBoard forgets it when it restarts */ };

static leo_u32 data[OVERRIDE_BYTES / 4];

static leo_bool post(int bars)
{
	leo_u32 port = 0;
	memset(data, 0, sizeof data);
	if (bars) {
		((unsigned char *)data)[ITEM_DATA_NETWORK] = 1; /* override this item ... */
		((unsigned char *)data)[0x1c + ITEM_DATA_NETWORK] = 1; /* ... with: shown */
		data[0x18 / 4] = HAS_BARS | HAS_TYPE;
		data[(0x1c + 0x5f8) / 4] = (leo_u32)bars;
		data[(0x1c + 0x5fc) / 4] = TYPE_WIFI;
	}
	if (bootstrap_look_up(bootstrap_port, "com.apple.UIKit.statusbarserver", &port) || !port) return 0;
	leo_u32 m[13] = { 0x80000013 /* complex, copy send */, sizeof m, port, 0, 0, 0x80f0,
		1, (leo_u32)(unsigned long)data, OVERRIDE_BYTES, 0x01000100 /* out of line, virtual copy */,
		0, 1 /* NDR: little endian */, OVERRIDE_BYTES };
	int error = mach_msg(m, 0x11 /* send, timeout */, sizeof m, 0, 0, 200, 0);
	(void)mach_port_deallocate(mach_task_self_, port);
	return !error;
}

static leo_bool number(CFTypeRef d, CFStringRef key, int *out)
{
	leo_i64 n = 0;
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType(v) || !CFNumberGetValue(v, LEO_CF_SINT64, &n)) return 0;
	*out = (int)(leo_u32)n;
	return 1;
}

/* 0 = not connected, else 1..3 as in the Wi-Fi page */
static int bars_now(void)
{
	static CFStringRef status, state_key, rssi_key;
	if (!status) {
		status = CFStringCreateWithCString(0, "HD2WiFiStatus", LEO_CF_ASCII);
		state_key = CFStringCreateWithCString(0, "State", LEO_CF_ASCII);
		rssi_key = CFStringCreateWithCString(0, "RSSI", LEO_CF_ASCII);
		if (!status) return 0;
	}
	CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
	leo_u32 service = match ? IOServiceGetMatchingService(0, match) : 0;
	if (!service) return 0;
	CFTypeRef d = IORegistryEntryCreateCFProperty(service, status, 0, 0);
	IOObjectRelease(service);
	int state = 0, rssi = -90;
	if (d) {
		if (CFGetTypeID(d) == CFDictionaryGetTypeID()) {
			(void)number(d, state_key, &state);
			(void)number(d, rssi_key, &rssi);
		}
		CFRelease(d);
	}
	return state != DRIVER_CONNECTED ? 0 : rssi >= -60 ? 3 : rssi >= -75 ? 2 : 1;
}

/* Called once a second by the daemon's loop. Returns 0 = Wi-Fi not connected. */
int leo_statusbar_tick(void)
{
	static int shown, age;
	int bars = bars_now();
	if (bars == shown && (!bars || ++age < REPOST_TICKS)) return bars;
	if (post(bars)) { shown = bars; age = 0; }
	return bars;
}
