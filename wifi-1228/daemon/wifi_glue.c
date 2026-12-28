/* leo-wifi-dhcp and the Wi-Fi driver: joins a saved network by itself (wifi_auto.c), and tells iOS what Apple's wifid would tell it:
 *   State:/Network/Interface/en0/AirPort in the dynamic store: the first page of Settings reads the network's name there
 *   org.htcleo.wifi.link: notification, its state is 1 while Wi-Fi is connected; for our library in SpringBoard
 * The saved networks are the page's own file (org.htcleo.wifi.profiles). It is read only when something is to be joined; a key goes from
 * there into one order for the driver, nowhere else and into no log. */
#include "runtime_abi.h"
#include "wifi_auto.h"
typedef const void *CFArrayRef;
extern CFTypeID CFArrayGetTypeID(void), CFDataGetTypeID(void);
extern CFIndex CFArrayGetCount(CFArrayRef), CFDataGetLength(CFTypeRef);
extern const void *CFArrayGetValueAtIndex(CFArrayRef, CFIndex);
extern const unsigned char *CFDataGetBytePtr(CFTypeRef);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef, CFIndex, const void *, const void *);
extern void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern CFStringRef CFStringCreateWithBytes(CFAllocatorRef, const unsigned char *, CFIndex, leo_u32, leo_bool);
extern CFTypeRef CFNumberCreate(CFAllocatorRef, int, const void *);
extern CFArrayRef CFArrayCreate(CFAllocatorRef, const void **, CFIndex, const void *);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[], kCFTypeArrayCallBacks[];
extern const CFBooleanRef kCFBooleanTrue;
extern int IORegistryEntrySetCFProperties(leo_u32, CFTypeRef);
extern CFTypeRef SCDynamicStoreCreate(CFAllocatorRef, CFStringRef, void *, void *);
extern leo_bool SCDynamicStoreSetValue(CFTypeRef, CFStringRef, CFTypeRef);
extern leo_u32 notify_register_check(const char *, int *), notify_get_state(int, leo_u64 *), notify_set_state(int, leo_u64), notify_post(const char *);
enum { UTF8 = 0x08000100, LATIN1 = 0x0201, NUMBER_INT = 9, FILE_MAX = 16384, IDLE_STATE = 2, JOINING_STATE = 3, AGAIN = 600 };
#define PROFILES "/private/var/mobile/Library/Preferences/org.htcleo.wifi.profiles.plist"
#define RADIOS "/private/var/preferences/SystemConfiguration/com.apple.radios.plist"

static struct leo_auto_name driver_saved;       /* the driver has its key */

/* ---- small tools */
static CFTypeRef get(CFTypeRef d, const char *name)
{
	CFStringRef key = CFStringCreateWithCString(0, name, LEO_CF_ASCII);
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (key) CFRelease(key);
	return v;
}
static void put(CFMutableDictionaryRef d, const char *name, CFTypeRef v)        /* takes v over */
{
	CFStringRef key = CFStringCreateWithCString(0, name, LEO_CF_ASCII);
	if (key && v) CFDictionarySetValue(d, key, v);
	if (key) CFRelease(key);
	if (v) CFRelease(v);
}
static CFMutableDictionaryRef dictionary(void) { return CFDictionaryCreateMutable(0, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks); }
static int number(CFTypeRef d, const char *name, int otherwise)
{
	leo_i64 n = 0;
	CFTypeRef v = get(d, name);
	return v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v) && CFNumberGetValue(v, LEO_CF_SINT64, &n) ? (int)(leo_u32)n : otherwise;
}
static int yes(CFTypeRef d, const char *name)
{
	CFTypeRef v = get(d, name);
	return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}
static int name_of(CFTypeRef d, const char *key, struct leo_auto_name *out)
{
	CFTypeRef v = get(d, key);
	out->len = 0;
	if (!v || CFGetTypeID(v) != CFDataGetTypeID()) return 0;
	CFIndex n = CFDataGetLength(v);
	if (n < 1 || n > 32) return 0;
	(void)memcpy(out->ssid, CFDataGetBytePtr(v), (leo_size)n);
	out->len = (unsigned char)n;
	return 1;
}
static leo_u32 service(const char *name)
{
	CFMutableDictionaryRef match = IOServiceMatching(name);
	return match ? IOServiceGetMatchingService(0, match) : 0;
}
/* a property, for CFRelease */
static CFTypeRef property(const char *owner, const char *name)
{
	leo_u32 s = service(owner);
	if (!s) return 0;
	CFStringRef key = CFStringCreateWithCString(0, name, LEO_CF_ASCII);
	CFTypeRef v = key ? IORegistryEntryCreateCFProperty(s, key, 0, 0) : 0;
	if (key) CFRelease(key);
	(void)IOObjectRelease(s);
	return v;
}
static CFTypeRef driver(const char *name)
{
	CFTypeRef d = property("IOS6LeoWiFiController", name);
	if (d && CFGetTypeID(d) != CFDictionaryGetTypeID()) { CFRelease(d); d = 0; }
	return d;
}
static CFTypeRef file(const char *path)
{
	static unsigned char bytes[FILE_MAX + 1];
	LeoFILE *f = fopen(path, "rb");
	if (!f) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	CFTypeRef data = n && n <= FILE_MAX ? CFDataCreate(0, bytes, (CFIndex)n) : 0, list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	(void)memset(bytes, 0, n);
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) != CFDictionaryGetTypeID()) { CFRelease(list); list = 0; }
	return list;
}

/* ---- orders for the driver */
static int send(const char *command, const struct leo_auto_name *name, CFTypeRef key, int saved)
{
	leo_u32 s = service("IOS6LeoWiFiController");
	CFMutableDictionaryRef d = s ? dictionary() : 0;
	int error = -1;
	if (d) {
		put(d, "HD2WiFiCommand", CFStringCreateWithCString(0, command, LEO_CF_ASCII));
		if (name) put(d, "SSID", CFDataCreate(0, name->ssid, name->len));
		CFStringRef word = CFStringCreateWithCString(0, saved ? "Saved" : "PMK", LEO_CF_ASCII);
		if (word && (saved || key)) CFDictionarySetValue(d, word, saved ? kCFBooleanTrue : key);
		if (word) CFRelease(word);
		error = IORegistryEntrySetCFProperties(s, d);
		CFRelease(d);
	}
	if (s) (void)IOObjectRelease(s);
	return error;
}
static int scan(void) { return send("scan", 0, 0, 0); }

/* entry i of the page's file: 1 = usable; *key only for a protected one */
static int entry(CFTypeRef list, CFIndex i, struct leo_auto_net *out, CFTypeRef *key)
{
	CFTypeRef e = CFArrayGetValueAtIndex(list, i);
	if (!e || CFGetTypeID(e) != CFDictionaryGetTypeID() || !name_of(e, "SSID", &out->name)) return 0;
	int security = number(e, "Security", -1);
	CFTypeRef k = get(e, "PMK");
	*key = 0;
	out->rssi = 0;
	out->secure = security == 3;                    /* the page's numbers: 0 open, 3 WPA2 */
	if (!security) return 1;
	if (security != 3 || !k || CFGetTypeID(k) != CFDataGetTypeID() || CFDataGetLength(k) != 32) return 0;
	*key = k;
	return 1;
}
static CFTypeRef networks(CFTypeRef all)
{
	CFTypeRef list = all ? get(all, "Networks") : 0;
	return list && CFGetTypeID(list) == CFArrayGetTypeID() ? list : 0;
}
static int saved(struct leo_auto_net *out, int most)
{
	CFTypeRef all = file(PROFILES), list = networks(all), key;
	int n = 0;
	for (CFIndex i = 0; list && i < CFArrayGetCount(list) && n < most; ++i) n += entry(list, i, &out[n], &key);
	if (all) CFRelease(all);
	return n;
}
static int join(const struct leo_auto_name *name)
{
	CFTypeRef all = file(PROFILES), list = networks(all), key;
	struct leo_auto_net net;
	int error = -1;
	for (CFIndex i = 0; list && error && i < CFArrayGetCount(list); ++i)
		if (entry(list, i, &net, &key) && leo_auto_same(&net.name, name)) error = send("join", name, key, 0);
	if (all) CFRelease(all);
	if (!error) syslog(5, "leo-wifi: the network is gone, another saved one is joined");
	return error;
}
static int back(const struct leo_auto_name *name)
{
	return leo_auto_same(name, &driver_saved) ? send("join", name, 0, 1) : join(name);
}
static int seen(struct leo_auto_net *out, int most)
{
	CFTypeRef d = driver("HD2WiFiScan"), list = networks(d);
	int n = 0;
	for (CFIndex i = 0; list && i < CFArrayGetCount(list) && n < most; ++i) {
		CFTypeRef e = CFArrayGetValueAtIndex(list, i);
		if (!e || CFGetTypeID(e) != CFDictionaryGetTypeID() || !name_of(e, "SSID", &out[n].name)) continue;
		int security = number(e, "Security", 0);        /* the driver's numbers: 1 open, 2 WPA2 */
		out[n].secure = security == 1 ? 0 : security == 2 ? 1 : 2;
		out[n++].rssi = number(e, "RSSI", -100);
	}
	if (d) CFRelease(d);
	return n;
}

/* ---- what is so now */
static int lit(void)
{
	leo_i64 n = 1;
	CFTypeRef v = property("IOS7LeoBacklight", "DisplayPowerState");
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) (void)CFNumberGetValue(v, LEO_CF_SINT64, &n);
	if (v) CFRelease(v);
	return n != 0;
}
/* the Wi-Fi switch as the page and the quick switches keep it: 1 = off, 2 = on although the plane is on */
static int switched_off(int state)
{
	static int token, ready;
	leo_u64 value = 0;
	if (!ready && !notify_register_check("org.htcleo.wifi.off", &token)) ready = 1;
	if (ready && notify_get_state(token, &value)) value = 0;
	if (value == 1) return 1;
	if (value == 2 || state == LEO_AUTO_CONNECTED || state == JOINING_STATE) return 0;
	CFTypeRef d = file(RADIOS);
	int plane = d && yes(d, "AirplaneMode");
	if (d) CFRelease(d);
	return plane;
}

static void link_state(int on)
{
	static int token, ready;
	if (!ready && !notify_register_check("org.htcleo.wifi.link", &token)) ready = 1;
	if (!ready || notify_set_state(token, (leo_u64)on)) return;
	(void)notify_post("org.htcleo.wifi.link");
}

/* 1 = told */
static int tell(const char *interface, const struct leo_auto_name *name, int on)
{
	char path[] = "State:/Network/Interface/en0\0/AirPort";
	unsigned at = 25, i;
	for (i = 0; interface[i] && i < 4; ++i) path[at + i] = interface[i];
	at += i;
	for (i = 0; "/AirPort"[i]; ++i) path[at + i] = "/AirPort"[i];
	path[at + i] = 0;
	CFStringRef key = CFStringCreateWithCString(0, path, LEO_CF_ASCII), who = CFStringCreateWithCString(0, "leo-wifi-dhcp", LEO_CF_ASCII);
	CFTypeRef store = who ? SCDynamicStoreCreate(0, who, 0, 0) : 0, power = CFNumberCreate(0, NUMBER_INT, &on);
	CFMutableDictionaryRef d = dictionary();
	int done = 0;
	if (key && store && power && d) {
		put(d, "POWER", CFArrayCreate(0, &power, 1, kCFTypeArrayCallBacks));
		if (name->len) {
			CFStringRef text = CFStringCreateWithBytes(0, name->ssid, name->len, UTF8, 0);
			put(d, "SSID_STR", text ? text : CFStringCreateWithBytes(0, name->ssid, name->len, LATIN1, 0));
			put(d, "SSID", CFDataCreate(0, name->ssid, name->len));
		}
		done = SCDynamicStoreSetValue(store, key, d) != 0;
	}
	if (d) CFRelease(d);
	if (power) CFRelease(power);
	if (store) CFRelease(store);
	if (who) CFRelease(who);
	if (key) CFRelease(key);
	return done;
}

/* once a second */
void leo_wifi_tick(leo_u64 now)
{
	static const struct leo_auto_ops ops = { scan, join, back, saved, seen };
	static struct leo_auto a;
	static struct leo_auto_name told;
	static int told_on = -1, told_link = -1, again, dark;
	struct leo_auto_in in;
	(void)memset(&in, 0, sizeof in);
	in.now = now;
	in.lit = lit();
	if (!in.lit && dark++ % 5) return;              /* nobody looks */
	if (in.lit) dark = 0;
	CFTypeRef d = driver("HD2WiFiStatus");
	if (!d) return;                                 /* a kernel without our driver */
	in.state = number(d, "State", 0);
	in.scanning = yes(d, "Scanning");
	in.generation = (unsigned)number(d, "ScanGeneration", 0);
	(void)name_of(d, "SSID", &in.name);
	(void)name_of(d, "Saved", &driver_saved);
	in.own = driver_saved;
	char interface[5] = "";
	CFTypeRef v = get(d, "InterfaceName");
	if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString(v, interface, sizeof interface, LEO_CF_ASCII) || interface[0] != 'e' || interface[1] != 'n')
		(void)memcpy(interface, "en0", 4);
	CFRelease(d);
	in.off = switched_off(in.state);

	struct leo_auto_name connected;
	(void)memset(&connected, 0, sizeof connected);
	if (in.state == LEO_AUTO_CONNECTED) connected = in.name;
	int link = in.state == LEO_AUTO_CONNECTED, on = !in.off;
	if (link != told_link) { link_state(link); told_link = link; }
	if (on != told_on || connected.len != told.len || (told.len && !leo_auto_same(&told, &connected)) || ++again >= AGAIN)
		if (tell(interface, &connected, on)) { told = connected; told_on = on; again = 0; }
	leo_auto_step(&a, &in, &ops);
}
