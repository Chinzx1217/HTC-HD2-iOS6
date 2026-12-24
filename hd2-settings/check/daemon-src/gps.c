/* The switch "GPS (Test)" of the settings page (kern.leogps), and Apple's settings for the location daemon.
 *
 * The page writes "Gps" = number * 2 + on. What the file says when this program starts is only noted: a start never switches the
 * receiver on. The kernel ends it by itself after a quarter of an hour.
 *
 * leo_location_keys: Apple's locationd reads a serial receiver when its own settings file names one. The file is one of those that
 * leo-save puts back, so a copy on the root volume would be replaced by the saved one: the names are added after that, before
 * SpringBoard starts, and only when this kernel made the device (leo_gps=1). Everything else in the file stays; it is written only when
 * something is missing.
 *
 * The switch Location Services is off after every start, to save the battery. While the phone runs
 * it stays as it was set. The save holds what it was, and locationd may start before or after the files are back: so it is off in them. */
#include "runtime_abi.h"
#include "leo_gps.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int lstat(const char *, Stat *), chmod(const char *, unsigned short), chown(const char *, leo_u32, leo_u32);
extern int rename(const char *, const char *), unlink(const char *);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern const unsigned char *CFDataGetBytePtr(CFTypeRef);
extern CFIndex CFDataGetLength(CFTypeRef);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFTypeRef CFPropertyListCreateData(CFAllocatorRef, CFTypeRef, CFIndex, unsigned long, CFTypeRef *);
extern CFMutableDictionaryRef CFDictionaryCreateMutableCopy(CFAllocatorRef, CFIndex, CFDictionaryRef);
extern void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern leo_bool CFEqual(CFTypeRef, CFTypeRef);
#define FOLDER "/private/var/mobile/Library/Preferences/"
#define PAGE FOLDER "org.htcleo.hd2settings.plist"
#define LOCATION FOLDER "com.apple.locationd.plist"
#define LOCATION2 FOLDER "com.apple.locationd.notbackedup.plist"
enum { FILE_MAX = 32768, BINARY = 200, MOBILE = 501 };
static unsigned char bytes[FILE_MAX + 1];

static int look(struct leo_gps_state *now)
{
	leo_size n = sizeof *now;
	return sysctlbyname("kern.leogps", now, &n, 0, 0) || n != sizeof *now || now->version != LEO_GPS_VERSION || !(now->have & LEO_GPS_RECEIVER);
}
static CFTypeRef parse(const unsigned char *from, leo_size n)
{
	CFTypeRef data = CFDataCreate(0, from, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) != CFDictionaryGetTypeID()) { CFRelease(list); list = 0; }
	return list;
}
/* 0 = not there or not a property list with names */
static CFTypeRef load(const char *path)
{
	LeoFILE *f = fopen(path, "rb");
	if (!f) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	return n && n <= FILE_MAX ? parse(bytes, n) : 0;
}

/* ---- the switch ---- */
/* the number in the page's file; -1 = the file did not change, or it says nothing */
static int asked(void)
{
	static Time seen_time;
	static leo_u64 seen_ino;
	static int seen;
	Stat s;
	leo_i64 number = -1;
	if (lstat(PAGE, &s) || (s.mode & 0170000) != 0100000) return -1;
	if (seen && s.ino == seen_ino && s.mtime.sec == seen_time.sec && s.mtime.nsec == seen_time.nsec) return -1;
	seen = 1;
	seen_ino = s.ino;
	seen_time = s.mtime;
	CFTypeRef list = load(PAGE);
	CFStringRef name = list ? CFStringCreateWithCString(0, "Gps", LEO_CF_ASCII) : 0;
	CFTypeRef v = name ? CFDictionaryGetValue(list, name) : 0;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType(v) || !CFNumberGetValue(v, LEO_CF_SINT64, &number)
	    || number < 0 || number > LEO_GPS_SEEN_MAX) number = -1;
	if (name) CFRelease(name);
	if (list) CFRelease(list);
	return (int)number;
}

/* once a second, after leo-save has put the file back */
void leo_gps_tick(void)
{
	static int begun, there, done, want;
	struct leo_gps_state now;
	if (begun && !there) return;
	int n = asked();
	if (!begun) {
		begun = 1;
		there = !look(&now);
		if (!there) return;
		done = -1;
		want = n < 0 ? 0 : n;
		struct leo_gps_set s = { LEO_GPS_VERSION, now.on, (leo_u32)want };      /* as it is: only this program was started again, or off */
		if (!sysctlbyname("kern.leogps", 0, 0, &s, sizeof s)) done = want;
		return;
	}
	if (n >= 0) want = n;
	if (want == done) return;
	struct leo_gps_set s = { LEO_GPS_VERSION, done < 0 ? 0 : (leo_u32)want & 1, (leo_u32)want };
	if (!sysctlbyname("kern.leogps", 0, 0, &s, sizeof s)) done = want;
}

/* ---- Apple's settings ---- */
/* missing: also what is not in the file yet, and the file itself. Else only values that are there are changed */
static void change(const char *path, const char *other, const char *add, leo_size size, const char *const *names, int count, int missing)
{
	Stat s;
	int changed = 0;
	int there = !lstat(path, &s);
	if (there && ((s.mode & 0170000) != 0100000 || s.size > FILE_MAX)) return;
	if (!there && !missing) return;
	CFTypeRef ours = parse((const unsigned char *)add, size), old = there ? load(path) : ours;
	CFMutableDictionaryRef list = ours && old ? CFDictionaryCreateMutableCopy(0, 0, old) : 0;    /* a file that cannot be read stays as it is */
	for (int i = 0; list && i < count; ++i) {
		CFStringRef name = CFStringCreateWithCString(0, names[i], LEO_CF_ASCII);
		CFTypeRef v = name ? CFDictionaryGetValue(ours, name) : 0, is = name ? CFDictionaryGetValue(list, name) : 0;
		if (v && (is || missing) && !(is && CFEqual(is, v))) { CFDictionarySetValue(list, name, v); changed = 1; }
		if (name) CFRelease(name);
	}
	CFTypeRef data = list && (changed || !there) ? CFPropertyListCreateData(0, list, BINARY, 0, 0) : 0;
	LeoFILE *f = data ? fopen(other, "wb") : 0;
	if (f) {
		leo_size n = (leo_size)CFDataGetLength(data);
		int bad = fwrite(CFDataGetBytePtr(data), 1, n, f) != n;
		bad |= fclose(f) != 0;
		bad |= chown(other, there ? s.uid : MOBILE, there ? s.gid : MOBILE) != 0;
		bad |= chmod(other, there ? (unsigned short)(s.mode & 07777) : 0644) != 0;
		if (bad || rename(other, path)) (void)unlink(other);
	}
	if (data) CFRelease(data);
	if (list) CFRelease(list);
	if (old && old != ours) CFRelease(old);
	if (ours) CFRelease(ours);
}
void leo_location_keys(void)
{
	static const char add[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>NmeaDeviceName</key><string>/dev/cu.leogps</string>"
		"<key>NmeaHorizontalAccuracy</key><integer>30</integer><key>AutoShutdownDelay</key><integer>3</integer></dict></plist>";
	static const char *const names[] = { "NmeaDeviceName", "NmeaHorizontalAccuracy", "AutoShutdownDelay" };
	static const char off[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>LocationServicesEnabled</key><integer>0</integer></dict></plist>";
	static const char *const enabled[] = { "LocationServicesEnabled" };
	struct leo_gps_state now;
	change(LOCATION, LOCATION ".leo", off, sizeof off - 1, enabled, 1, 0);
	change(LOCATION2, LOCATION2 ".leo", off, sizeof off - 1, enabled, 1, 0);
	if (!look(&now) && now.have & LEO_GPS_FOR_IOS) change(LOCATION, LOCATION ".leo", add, sizeof add - 1, names, 3, 1);
}
