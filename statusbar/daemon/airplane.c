/* leo-airplane: airplane mode switches Wi-Fi off, and on again. A program of its own; leo-wifi-dhcp stays as it is.
 *
 * Apple's switch in Settings writes AirplaneMode into com.apple.radios.plist (through Apple's SCHelper) and SpringBoard
 * then shows the plane. Apple's wifid would switch Wi-Fi off, but it does not know our driver. So this looks at the file
 * once a second: on = the driver's "disconnect", off = "reconnect" if Wi-Fi was in use before. If the driver does not
 * leave the network, it is asked again. Nobody else on the phone asks the driver to join: it stays off until the user
 * joins a network by hand (that is allowed with the plane on, like on an iPhone, and is left alone) or the plane goes off.
 *
 * If this program is missing or ends, Wi-Fi works as without it.
 * SpringBoard shows the plane by itself, up to about two seconds before Wi-Fi is really off.
 * Bluetooth: Apple's BTServer has its own code for airplane mode; nothing is done here.
 */
#include "airplane.h"

enum { OFF, ASK, LOOK, DONE, BACK };
enum { LOOK_AT_LEAST = 2, LOOK_AT_MOST = 6, BACK_TRIES = 60, YOUNG = 120 };

static int quiet(int state) { return state != LEO_AIR_STARTING && state != LEO_AIR_JOINING && state != LEO_AIR_CONNECTED; }

/* Once a second. on = the switch; state = of the driver, LEO_AIR_NO_DRIVER without one; busy = it scans.
 * order(1) = Wi-Fi off, order(0) = on again; it returns 0 when the driver took the order. 1 = on, and Wi-Fi is off. */
int leo_airplane_step(struct leo_airplane *a, int on, int state, int busy, int (*order)(int off))
{
	if (a->age < YOUNG) ++a->age;
	if (on && (a->phase == OFF || a->phase == BACK)) {
		/* soon after the start of the phone the driver may not have begun to join yet; or still on the way back: on again later */
		a->again = a->age < YOUNG || a->phase == BACK || !quiet(state) || state == LEO_AIR_FAULT;
		a->phase = ASK;
	} else if (!on && a->phase != OFF && a->phase != BACK) {
		a->phase = a->again ? BACK : OFF;
		a->count = 0;
	}
	if (a->phase == ASK) {
		if (state == LEO_AIR_NO_DRIVER) return 0;              /* not there yet, or no Wi-Fi in this kernel */
		if (!order(1)) {
			a->phase = LOOK;
			a->count = 0;
			return 0;                                          /* state is from before the order */
		}
	}
	if (a->phase == LOOK) {
		++a->count;
		if (a->count >= LOOK_AT_LEAST && quiet(state) && !busy) a->phase = DONE;
		else if (a->count >= LOOK_AT_MOST) a->phase = ASK;
	}
	if (a->phase == BACK && (!quiet(state) || !order(0) || ++a->count >= BACK_TRIES)) a->phase = OFF;
	return a->phase == DONE;
}

#ifndef LEO_AIR_TEST
#include "runtime_abi.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int lstat(const char *, Stat *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef, CFIndex, const void *, const void *);
extern void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];
extern int IORegistryEntrySetCFProperties(leo_u32, CFTypeRef);
#define FILE_NAME "/private/var/preferences/SystemConfiguration/com.apple.radios.plist"
enum { FILE_MAX = 4096 };

static CFTypeRef get(CFTypeRef d, const char *name)
{
	CFStringRef key = CFStringCreateWithCString(0, name, LEO_CF_ASCII);
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (key) CFRelease(key);
	return v;
}

/* the switch; never used = off; a file that cannot be read for a moment changes nothing */
static int wanted(void)
{
	static unsigned char bytes[FILE_MAX + 1];
	static int on, seen;
	static Time time;
	static leo_u64 ino;
	Stat s;
	if (lstat(FILE_NAME, &s) || (s.mode & 0170000) != 0100000 || !s.size || s.size > FILE_MAX) return on;
	if (seen && s.ino == ino && s.mtime.sec == time.sec && s.mtime.nsec == time.nsec) return on;
	LeoFILE *f = fopen(FILE_NAME, "rb");
	if (!f) return on;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	if (n != s.size) return on;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) == CFDictionaryGetTypeID()) {
		CFTypeRef v = get(list, "AirplaneMode");
		on = v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
		seen = 1;
		ino = s.ino;
		time = s.mtime;
	}
	if (list) CFRelease(list);
	return on;
}

static leo_u32 driver(void)
{
	CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
	return match ? IOServiceGetMatchingService(0, match) : 0;
}

static int look(int *busy)
{
	leo_u32 service = driver();
	int state = LEO_AIR_NO_DRIVER;
	*busy = 0;
	if (!service) return state;
	CFStringRef key = CFStringCreateWithCString(0, "HD2WiFiStatus", LEO_CF_ASCII);
	CFTypeRef d = key ? IORegistryEntryCreateCFProperty(service, key, 0, 0) : 0;
	if (key) CFRelease(key);
	(void)IOObjectRelease(service);
	state = LEO_AIR_STARTING;                                   /* not known: does not count as off */
	if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
		CFTypeRef v = get(d, "State"), b = get(d, "Scanning");
		leo_i64 n = 0;
		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v) && CFNumberGetValue(v, LEO_CF_SINT64, &n) && n >= 0 && n <= LEO_AIR_FAULT) state = (int)n;
		*busy = b && CFGetTypeID(b) == CFBooleanGetTypeID() && CFBooleanGetValue(b);
	}
	if (d) CFRelease(d);
	return state;
}

static int order(int off)
{
	leo_u32 service = driver();
	int error = -1;
	if (!service) return error;
	CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 1, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks);
	CFStringRef key = CFStringCreateWithCString(0, "HD2WiFiCommand", LEO_CF_ASCII);
	CFStringRef word = CFStringCreateWithCString(0, off ? "disconnect" : "reconnect", LEO_CF_ASCII);
	if (d && key && word) {
		CFDictionarySetValue(d, key, word);
		error = IORegistryEntrySetCFProperties(service, d);
	}
	if (word) CFRelease(word);
	if (key) CFRelease(key);
	if (d) CFRelease(d);
	(void)IOObjectRelease(service);
	if (!error) syslog(5, "leo-airplane: airplane mode is %s", off ? "on, the driver was told to leave Wi-Fi" : "off, the driver was told to join again");
	return error;
}

/* The driver is asked for its state only while there is something to do: with the switch off this is one lstat a second. */
int main(void)
{
	static struct leo_airplane a;
	for (;;) {
		int on = wanted(), busy = 0, idle = a.phase == (on ? DONE : OFF);
		(void)leo_airplane_step(&a, on, idle ? LEO_AIR_IDLE : look(&busy), busy, order);
		(void)sleep(1);
	}
}
#endif
