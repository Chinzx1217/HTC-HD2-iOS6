/* leo-wifiloc: gives Apple's locationd the scans of our own Wi-Fi driver.
 *
 * locationd asks MobileWiFi.framework for scans, and that asks wifid, which is off on this port: "no WiFi devices found", so
 * Wi-Fi positioning never starts. This library is loaded into locationd only (the kernel names it at exec, tools/patch_kernel.py) and
 * answers the MobileWiFi calls locationd makes. Everything after that is Apple's own code: the choice between receiver and Wi-Fi,
 * the question to Apple's location service, the answer and the blue circle.
 *
 *   one device, "on" only while Apple's Location Services and the switch "Wi-Fi Location" (page "HTC HD2") are on and our driver
 *   is joined to a network
 *   while one of the two is off, or cannot be read, locationd is also told that there is no network. It has a single place that
 *   watches this, and by its own rules asks and loads nothing then. Both are read live, see GATE_ON
 *   a scan is asked of the driver (HD2WiFiCommand = scan), at most every 15 s; never while not joined, so the radio is
 *   never switched on from here
 *   the networks are made with Apple's own WiFiNetworkCreate, with the values the driver received, nothing invented
 *   everything that would change the Wi-Fi (power, properties, background scans) does nothing
 *
 * Addresses and names of networks go to locationd and nowhere else: only numbers are logged. */
#ifdef LEO_TEST
#include "fake_cf.h"
#else
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <syslog.h>
typedef unsigned int io_object;
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern io_object IOServiceGetMatchingService(io_object, CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_object, CFStringRef, CFAllocatorRef, unsigned);
extern int IORegistryEntrySetCFProperties(io_object, CFTypeRef);
extern CFTypeRef WiFiNetworkCreate(CFAllocatorRef, CFDictionaryRef);
typedef struct { CFIndex version; void *info; const void *retain, *release, *describe; } net_context;
typedef void (*net_call)(CFTypeRef target, unsigned flags, void *info);
extern unsigned char SCNetworkReachabilitySetCallback(CFTypeRef, net_call, net_context *);
extern unsigned char SCNetworkReachabilityScheduleWithRunLoop(CFTypeRef, CFRunLoopRef, CFStringRef);
extern unsigned char SCNetworkReachabilityUnscheduleFromRunLoop(CFTypeRef, CFRunLoopRef, CFStringRef);
extern unsigned char SCNetworkReachabilityGetFlags(CFTypeRef, unsigned *);
#endif
#include "wifiloc_pace.h"

#define JOINED 4                /* HD2WiFiStatus State */
#define NETWORKS 64
#define E_DOWN 50               /* ENETDOWN, EBUSY, EIO */
#define E_BUSY 16
#define E_IO 5
#define GATE_ON 2.0            /* seconds between two looks at the switches while they are on, and while one is off */
#define GATE_OFF 5.0
#ifndef PAGE_FILE
#define PAGE_FILE "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
#endif
#define PAGE_MAX 4096

typedef void (*scan_done)(CFTypeRef device, CFArrayRef networks, int error, void *context);
typedef void (*power_changed)(CFTypeRef device, void *context);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static CFTypeRef device;                /* a plain dictionary: MobileWiFi never sees it */
static CFStringRef interface_name;
static CFRunLoopTimerRef timer;
static wl_pace pace;
static scan_done done;
static void *done_context;
static power_changed changed;
static void *changed_context;
static int last_power, told;

static long long now_ms(void)
{
	static mach_timebase_info_data_t base;
	if (!base.denom)
		mach_timebase_info(&base);
	return (long long)(mach_absolute_time() / 1000000 * base.numer / base.denom);
}

/* ---- the two switches ---- */

/* 1 on, 0 off, -1 not there, -2 something else than on or off */
static int on_off(CFTypeRef v)
{
	long long n = -1;
	if (!v)
		return -1;
	if (CFGetTypeID(v) == CFBooleanGetTypeID())
		return CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0;
	if (CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType((CFNumberRef)v) || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &n))
		return -2;
	return n == 0 || n == 1 ? (int)n : -2;
}

/* Apple's Location Services, asked the way locationd asks itself, in the same program: so both always see the same */
static int preference(CFStringRef key, CFStringRef domain)
{
	CFTypeRef v = CFPreferencesCopyValue(key, domain, CFSTR("mobile"), kCFPreferencesAnyHost);
	int say = on_off(v);
	if (v)
		CFRelease(v);
	return say;
}

static int location_services(void)
{
	int carrier_says = preference(CFSTR("LocationServicesAvailable"), CFSTR("com.apple.carrier"));
	return (carrier_says == 1 || carrier_says == -1) && preference(CFSTR("LocationServicesEnabled"), CFSTR("com.apple.locationd")) == 1;
}

/* "Wi-Fi Location": WifiLocation in the page's file, 0 or 1. Only 1 is on: with no such file or name the user has not
 * agreed yet that addresses of nearby networks go to Apple.
 * Read from the file, because another program writes it. */
static int wifi_location(void)
{
	static pthread_mutex_t page_lock = PTHREAD_MUTEX_INITIALIZER;
	static unsigned char seen[PAGE_MAX];
	static size_t seen_size;
	static int said;
	unsigned char now[PAGE_MAX + 1];
	int say = 0;
	FILE *f = fopen(PAGE_FILE, "rb");
	if (!f)
		return 0;
	size_t n = fread(now, 1, sizeof now, f);
	int failed = ferror(f);
	fclose(f);
	if (failed || !n || n > PAGE_MAX)
		return 0;
	pthread_mutex_lock(&page_lock);
	if (n == seen_size && !memcmp(now, seen, n)) {
		say = said;
	} else {
		CFDataRef data = CFDataCreate(0, now, (CFIndex)n);
		CFTypeRef list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
		if (list && CFGetTypeID(list) == CFDictionaryGetTypeID()) {
			say = on_off(CFDictionaryGetValue((CFDictionaryRef)list, CFSTR("WifiLocation"))) == 1;
		}
		if (list)
			CFRelease(list);
		if (data)
			CFRelease(data);
		memcpy(seen, now, n);
		seen_size = n;
		said = say;
	}
	pthread_mutex_unlock(&page_lock);
	return say;
}

static int allowed(void) { return location_services() && wifi_location(); }

/* ---- our driver ---- */

static io_object driver(void)
{
	static io_object service;
	if (!service) {
		CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
		if (match)
			service = IOServiceGetMatchingService(0, match);        /* takes match */
	}
	return service;
}

static CFDictionaryRef copy_table(CFStringRef name)
{
	io_object s = driver();
	CFTypeRef v = s ? IORegistryEntryCreateCFProperty(s, name, 0, 0) : 0;
	if (v && CFGetTypeID(v) != CFDictionaryGetTypeID()) {
		CFRelease(v);
		v = 0;
	}
	return (CFDictionaryRef)v;
}

static int number(CFDictionaryRef d, CFStringRef key, int *out)
{
	CFTypeRef v = CFDictionaryGetValue(d, key);
	long long n = 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &n))
		return 0;
	*out = (int)(unsigned)n;        /* the driver writes 32 bit two's complement */
	return 1;
}

/* both switches are on and there is a network */
static int usable(void)
{
	int state = 0;
	CFDictionaryRef d = allowed() ? copy_table(CFSTR("HD2WiFiStatus")) : 0;
	if (!d)
		return 0;
	if (!number(d, CFSTR("State"), &state))
		state = 0;
	CFRelease(d);
	return state == JOINED;
}

static CFDictionaryRef copy_scan(unsigned *generation, int *result)
{
	int g = 0, r = 0;
	CFDictionaryRef d = copy_table(CFSTR("HD2WiFiScan"));
	if (d) {
		(void)number(d, CFSTR("Generation"), &g);
		(void)number(d, CFSTR("Result"), &r);
	}
	*generation = (unsigned)g;
	*result = r;
	return d;
}

static int start_scan(void)
{
	const void *key = CFSTR("HD2WiFiCommand"), *value = CFSTR("scan");
	io_object s = driver();
	CFDictionaryRef d = s ? CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : 0;
	int bad = d ? IORegistryEntrySetCFProperties(s, d) : -1;
	if (d)
		CFRelease(d);
	return bad == 0;
}

/* ---- the list, in Apple's form ---- */

static void put_number(CFMutableDictionaryRef d, CFStringRef key, int value)
{
	CFNumberRef n = CFNumberCreate(0, kCFNumberIntType, &value);
	if (n) {
		CFDictionarySetValue(d, key, n);
		CFRelease(n);
	}
}

static CFTypeRef copy_network(CFDictionaryRef from, int age)
{
	CFTypeRef name = CFDictionaryGetValue(from, CFSTR("SSID")), address = CFDictionaryGetValue(from, CFSTR("BSSID")), made = 0;
	int channel = 0, rssi = 0;
	char text[18];
	if (!name || CFGetTypeID(name) != CFDataGetTypeID() || !address || CFGetTypeID(address) != CFDataGetTypeID() ||
	    CFDataGetLength((CFDataRef)address) != 6 || !number(from, CFSTR("Channel"), &channel) || !number(from, CFSTR("RSSI"), &rssi))
		return 0;
	CFIndex n = CFDataGetLength((CFDataRef)name);
	if (n < 1 || n > 32 || channel < 1 || channel > 165 || rssi >= 0)       /* hidden names and half records stay out */
		return 0;
	const unsigned char *bytes = CFDataGetBytePtr((CFDataRef)name);
	CFStringRef ssid = CFStringCreateWithBytes(0, bytes, n, kCFStringEncodingUTF8, 0);
	if (!ssid)
		ssid = CFStringCreateWithBytes(0, bytes, n, kCFStringEncodingISOLatin1, 0);
	wl_address(text, CFDataGetBytePtr((CFDataRef)address));
	CFStringRef bssid = CFStringCreateWithCString(0, text, kCFStringEncodingASCII);
	CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (ssid && bssid && d) {
		CFDictionarySetValue(d, CFSTR("SSID"), name);
		CFDictionarySetValue(d, CFSTR("SSID_STR"), ssid);
		CFDictionarySetValue(d, CFSTR("BSSID"), bssid);
		put_number(d, CFSTR("CHANNEL"), channel);
		put_number(d, CFSTR("RSSI"), rssi);
		put_number(d, CFSTR("AGE"), age);
		put_number(d, CFSTR("AP_MODE"), 2);     /* the driver lists access points only */
		made = WiFiNetworkCreate(0, d);
	}
	if (d)
		CFRelease(d);
	if (bssid)
		CFRelease(bssid);
	if (ssid)
		CFRelease(ssid);
	return made;
}

static CFMutableArrayRef copy_networks(CFDictionaryRef scan, int age)
{
	CFTypeRef list = scan ? CFDictionaryGetValue(scan, CFSTR("Networks")) : 0;
	if (!list || CFGetTypeID(list) != CFArrayGetTypeID())
		return 0;
	CFMutableArrayRef out = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
	CFIndex n = CFArrayGetCount((CFArrayRef)list);
	for (CFIndex i = 0; out && i < n && i < NETWORKS; ++i) {
		CFTypeRef item = CFArrayGetValueAtIndex((CFArrayRef)list, i);
		CFTypeRef made = item && CFGetTypeID(item) == CFDictionaryGetTypeID() ? copy_network((CFDictionaryRef)item, age) : 0;
		if (made) {
			CFArrayAppendValue(out, made);
			CFRelease(made);
		}
	}
	return out;
}

/* ---- the timer, on locationd's own run loop ---- */

static void look_again(int ms)
{
	if (timer)
		CFRunLoopTimerSetNextFireDate(timer, CFAbsoluteTimeGetCurrent() + ms / 1000.0);
}

static void tick(CFRunLoopTimerRef t, void *info)
{
	unsigned generation = 0;
	int result = 0, power = usable();
	CFDictionaryRef scan = power ? copy_scan(&generation, &result) : 0;
	CFMutableArrayRef list = 0;
	long long now = now_ms();
	(void)t;
	(void)info;

	pthread_mutex_lock(&lock);
	int say = wl_poll(&pace, now, power, generation, result), age = wl_age(&pace, now);
	scan_done tell = say == WL_LIST || say == WL_FAIL ? done : 0;
	void *context = done_context;
	power_changed tell_power = power != last_power ? changed : 0;
	void *power_context = changed_context;
	last_power = power;
	look_again(say == WL_WAIT ? WL_LOOK_BUSY : WL_LOOK);
	pthread_mutex_unlock(&lock);

	if (say == WL_LIST && !(list = copy_networks(scan, age)))
		say = WL_FAIL;
	if (scan)
		CFRelease(scan);
	if (tell_power)
		tell_power(device, power_context);
	if (tell) {
		if (told < 5) {
			++told;
			syslog(LOG_NOTICE, "leo-wifiloc: %s, %d networks, %d s old", say == WL_LIST ? "scan" : "scan failed",
			       list ? (int)CFArrayGetCount(list) : 0, say == WL_LIST ? age / 1000 : 0);
		}
		tell(device, list, say == WL_LIST ? 0 : E_IO, context);
	}
	if (list)
		CFRelease(list);
}

/* ---- what locationd calls ---- */

static CFTypeRef ManagerCreate(CFAllocatorRef a, int type)
{
	(void)a;
	(void)type;
	pthread_mutex_lock(&lock);
	if (!device)
		device = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	pthread_mutex_unlock(&lock);
	return CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void ManagerSchedule(CFTypeRef manager, CFRunLoopRef loop, CFStringRef mode)
{
	(void)manager;
	if (!loop || !mode)
		return;
	pthread_mutex_lock(&lock);
	if (!timer) {
		timer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + WL_LOOK / 1000.0, 3600.0, 0, 0, tick, 0);
		if (timer)
			CFRunLoopAddTimer(loop, timer, mode);
	}
	pthread_mutex_unlock(&lock);
}

static void ManagerUnschedule(CFTypeRef manager, CFRunLoopRef loop, CFStringRef mode)
{
	(void)manager;
	(void)loop;
	(void)mode;
	pthread_mutex_lock(&lock);
	if (timer) {
		CFRunLoopTimerInvalidate(timer);
		CFRelease(timer);
		timer = 0;
	}
	pace.waiting = 0;
	done = 0;
	changed = 0;
	pthread_mutex_unlock(&lock);
}

static CFArrayRef ManagerCopyDevices(CFTypeRef manager)
{
	const void *one = device;
	(void)manager;
	return one ? CFArrayCreate(0, &one, 1, &kCFTypeArrayCallBacks) : 0;
}

static unsigned long DeviceType(void) { return CFDictionaryGetTypeID(); }

static CFStringRef DeviceInterface(CFTypeRef d)
{
	CFTypeRef name = 0;
	CFDictionaryRef s = copy_table(CFSTR("HD2WiFiStatus"));
	(void)d;
	pthread_mutex_lock(&lock);
	if (s && !interface_name && (name = CFDictionaryGetValue(s, CFSTR("InterfaceName"))) &&
	    CFGetTypeID(name) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)name))
		interface_name = (CFStringRef)CFRetain(name);
	pthread_mutex_unlock(&lock);
	if (s)
		CFRelease(s);
	return interface_name ? interface_name : CFSTR("en0");
}

static int DevicePower(CFTypeRef d)
{
	(void)d;
	return usable();
}

static void DeviceOnPower(CFTypeRef d, power_changed call, void *context)
{
	(void)d;
	int power = usable();
	pthread_mutex_lock(&lock);
	changed = call;
	changed_context = context;
	last_power = power;
	pthread_mutex_unlock(&lock);
}

static int DeviceScan(CFTypeRef d, CFDictionaryRef options, scan_done call, void *context)
{
	unsigned generation = 0;
	int result, power = usable(), error = 0;
	CFDictionaryRef scan = power ? copy_scan(&generation, &result) : 0;
	(void)d;
	(void)options;
	if (scan)
		CFRelease(scan);
	if (!call)
		return E_IO;
	pthread_mutex_lock(&lock);
	int say = timer ? wl_ask(&pace, now_ms(), power, generation) : WL_FAIL;
	if (say == WL_SCAN && !start_scan()) {
		wl_refused(&pace);
		error = E_IO;
	} else if (say == WL_BUSY) {
		error = E_BUSY;
	} else if (say == WL_FAIL) {
		error = E_DOWN;
	} else {
		done = call;
		done_context = context;
		look_again(say == WL_LIST ? 10 : WL_LOOK_BUSY);
	}
	pthread_mutex_unlock(&lock);
	return error;
}

/* ---- is there a network? locationd's only question about that, one target, always on one run loop ----
 *
 * The swaps below hold for every library in the process, and PersistentConnection, GeoServices, AppSupport and CFNetwork watch
 * the network too, each with its own target. Their calls go straight on to Apple's functions. Until 25 Dec they shared
 * net_tell with locationd: PersistentConnection's function was then called with locationd's object, and locationd crashed at the
 * first change of the network. locationd itself calls these four functions directly (blx), never as a tail call, so the return
 * address tells who asks. */
#ifdef LEO_TEST
#define LOCATIOND_ASKS 1
#else
static int in_locationd(const void *code)
{
	Dl_info d;
	return dladdr(code, &d) && d.dli_fbase == (const void *)_dyld_get_image_header(0);
}
#define LOCATIOND_ASKS in_locationd(__builtin_return_address(0))
#endif
#ifdef GPS_SAY
static void gps_say(const char *text, int a, int b);
#define NET_SAY(text, a, b) gps_say(text, a, b)
#else
#define NET_SAY(text, a, b) (void)0
#endif

static net_call net_tell;
static void *net_info;
static CFTypeRef net_target;
static CFRunLoopTimerRef gate;
static unsigned net_flags;
static int net_known, net_open;

static void net_changed(CFTypeRef target, unsigned flags, void *info)
{
	net_flags = flags;
	net_known = 1;
	net_open = allowed();
	NET_SAY("network changed, open", (int)flags, net_open);
	if (net_tell)
		net_tell(target, net_open ? flags : 0, info);
}

static void gate_tick(CFRunLoopTimerRef t, void *info)
{
	int open = allowed();
	(void)info;
	if (net_known && open != net_open) {
		net_open = open;
		if (net_tell)
			net_tell(net_target, open ? net_flags : 0, net_info);
	}
	CFRunLoopTimerSetNextFireDate(t, CFAbsoluteTimeGetCurrent() + (open ? GATE_ON : GATE_OFF));
}

static unsigned char NetSetCallback(CFTypeRef target, net_call call, net_context *context)
{
	if (!LOCATIOND_ASKS) {
		NET_SAY("another library watches the network", (int)target, (int)call);
		return SCNetworkReachabilitySetCallback(target, call, context);
	}
	NET_SAY("locationd watches the network", (int)target, (int)call);
	net_target = target;
	net_tell = call;
	net_info = call && context ? context->info : 0;
	return SCNetworkReachabilitySetCallback(target, call ? net_changed : 0, context);
}

static unsigned char NetSchedule(CFTypeRef target, CFRunLoopRef loop, CFStringRef mode)
{
	if (!LOCATIOND_ASKS)
		return SCNetworkReachabilityScheduleWithRunLoop(target, loop, mode);
	if (!gate && loop && mode && (gate = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + GATE_ON, 3600.0, 0, 0, gate_tick, 0)))
		CFRunLoopAddTimer(loop, gate, mode);
	return gate ? SCNetworkReachabilityScheduleWithRunLoop(target, loop, mode) : 0;
}

static unsigned char NetUnschedule(CFTypeRef target, CFRunLoopRef loop, CFStringRef mode)
{
	if (!LOCATIOND_ASKS)
		return SCNetworkReachabilityUnscheduleFromRunLoop(target, loop, mode);
	net_tell = 0;
	if (gate) {
		CFRunLoopTimerInvalidate(gate);
		CFRelease(gate);
		gate = 0;
	}
	return SCNetworkReachabilityUnscheduleFromRunLoop(target, loop, mode);
}

static unsigned char NetFlags(CFTypeRef target, unsigned *flags)
{
	if (!LOCATIOND_ASKS)
		return SCNetworkReachabilityGetFlags(target, flags);
	unsigned real = 0;
	unsigned char good = SCNetworkReachabilityGetFlags(target, &real);
	int open = allowed();
	if (good) {
		net_flags = real;
		net_known = 1;
		net_open = open;
	}
	*flags = good && open ? real : 0;
	return good;
}

static CFTypeRef Nothing(void) { return 0; }    /* no value, no change, 0 = no error */

#ifndef LEO_TEST
#include "gps_gate.h"           /* the receiver is on only while locationd wants a place from it */
#define SWAP(ours, name) extern void name(void); \
	__attribute__((used, section("__DATA,__interpose"))) static const struct { const void *to, *from; } swap_##name = { (const void *)ours, (const void *)name };
#define SWAP_KNOWN(ours, name) \
	__attribute__((used, section("__DATA,__interpose"))) static const struct { const void *to, *from; } swap_##name = { (const void *)ours, (const void *)name };
SWAP_KNOWN(Open, open)
SWAP_KNOWN(NetSetCallback, SCNetworkReachabilitySetCallback)
SWAP_KNOWN(NetSchedule, SCNetworkReachabilityScheduleWithRunLoop)
SWAP_KNOWN(NetUnschedule, SCNetworkReachabilityUnscheduleFromRunLoop)
SWAP_KNOWN(NetFlags, SCNetworkReachabilityGetFlags)
SWAP(ManagerCreate, WiFiManagerClientCreate)
SWAP(ManagerSchedule, WiFiManagerClientScheduleWithRunLoop)
SWAP(ManagerUnschedule, WiFiManagerClientUnscheduleFromRunLoop)
SWAP(ManagerCopyDevices, WiFiManagerClientCopyDevices)
SWAP(Nothing, WiFiManagerClientGetWoWState)
SWAP(Nothing, WiFiManagerClientQuiesceWiFi)
SWAP(Nothing, WiFiManagerClientSetBackgroundScanNetworks)
SWAP(Nothing, WiFiManagerClientRegisterBackgroundScanCallback)
SWAP(Nothing, WiFiManagerClientRegisterDeviceAttachmentCallback)
SWAP(Nothing, WiFiManagerClientRegisterServerRestartCallback)
SWAP(Nothing, WiFiManagerClientRegisterWowStateChangedCallback)
SWAP(DeviceType, WiFiDeviceClientGetTypeID)
SWAP(DeviceInterface, WiFiDeviceClientGetInterfaceName)
SWAP(DevicePower, WiFiDeviceClientGetPower)
SWAP(DeviceOnPower, WiFiDeviceClientRegisterPowerCallback)
SWAP(DeviceScan, WiFiDeviceClientScanAsync)
SWAP(Nothing, WiFiDeviceClientCopyCurrentNetwork)
SWAP(Nothing, WiFiDeviceClientCopyHostedNetworks)
SWAP(Nothing, WiFiDeviceClientCopyProperty)
SWAP(Nothing, WiFiDeviceClientSetPower)
SWAP(Nothing, WiFiDeviceClientSetProperty)
SWAP(Nothing, WiFiDeviceClientRegisterBgScanSuspendResumeCallback)
SWAP(Nothing, WiFiDeviceClientRegisterBssidChangeCallback)
SWAP(Nothing, WiFiDeviceClientRegisterExtendedLinkCallback)
SWAP(Nothing, WiFiDeviceClientRegisterResumeScanCallback)
SWAP(Nothing, WiFiDeviceClientRegisterScanCacheUpdateCallback)
SWAP(Nothing, WiFiDeviceClientRegisterScanCacheUpdateCallback2)
#endif
