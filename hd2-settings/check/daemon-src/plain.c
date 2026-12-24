/* The ordinary settings that came with B7: Wi-Fi stays on while locked, the axis map of the compass (kern.leotest) and the
 * light of the five keys (kern.leokeys); then the vibration of the keyboard (kern.leokeyvib). No guard, no record: the page's preferences file holds the values, and leo-save keeps it.
 *
 * A value that is not in the file is the kernel's own default. Each value is handed over once, and again only when it changes
 * in the file or when the kernel can do it later than we asked; so a value from the serial console is left alone. */
#include "runtime_abi.h"
#include "leo_test.h"
#include "leo_keys.h"
#include "leo_keyvib.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int lstat(const char *, Stat *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
#define FILE_NAME "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
enum { FILE_MAX = 4096, LOOK = 300, SETTLED = 30, WIFI = 0, PREVIEW = LEO_KEYS_PREVIEW, MAP, VIB, NAMES };
/* [0] Wi-Fi, [1..7] keys of leo_keys.h, [8] counts the taps on "preview", [9] map, 0 = the built-in one, [10] 0..3 */
static const char *const names[NAMES] = { "WiFiAlways", "Key1", "Key2", "Key3", "Key4", "Key5", "Key6", "Key7", "KeyPreview", "CompassMap", "KeyVib" };
static int value[NAMES], done[NAMES], known, previewed, left = LOOK, age;
static Time seen_time;
static leo_u64 seen_ino;

/* 1 = the file says something new */
static int read_file(void)
{
	static unsigned char bytes[FILE_MAX + 1];
	Stat s;
	LeoFILE *f;
	if (lstat(FILE_NAME, &s) || (s.mode & 0170000) != 0100000 || s.size > FILE_MAX) return 0;
	if (known && s.ino == seen_ino && s.mtime.sec == seen_time.sec && s.mtime.nsec == seen_time.nsec) return 0;
	if (!(f = fopen(FILE_NAME, "rb"))) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	known = 1;
	seen_ino = s.ino;
	seen_time = s.mtime;
	if (!n || n > FILE_MAX) return 0;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	int ok = list && CFGetTypeID(list) == CFDictionaryGetTypeID();
	for (int i = 0; ok && i < NAMES; ++i) {
		CFStringRef name = CFStringCreateWithCString(0, names[i], LEO_CF_ASCII);
		CFTypeRef v = name ? CFDictionaryGetValue(list, name) : 0;
		leo_i64 number = -1;
		if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType(v) || !CFNumberGetValue(v, LEO_CF_SINT64, &number)
		    || number < 0 || number > 0x3fffffff) number = -1;
		value[i] = (int)number;
		if (name) CFRelease(name);
	}
	if (data) CFRelease(data);
	if (list) CFRelease(list);
	return ok;
}

/* once a second, after leo-save has put the file back */
void leo_plain_tick(void)
{
	static int begun;
	struct leo_test_state t;
	struct leo_keys_state k;
	leo_size n = sizeof t;
	if (!begun) {
		begun = 1;
		for (int i = 0; i < NAMES; ++i) value[i] = done[i] = -1;
	}
	if (age < SETTLED) ++age;
	int first = !known, tap = value[PREVIEW];
	if (read_file()) {
		left = LOOK;
		/* the first look and what leo-save puts back at the start are no taps */
		if (first || age < SETTLED) tap = value[PREVIEW];
		previewed = value[PREVIEW] > tap;
	}
	if (!left) return;
	--left;
	if (!sysctlbyname("kern.leotest", &t, &n, 0, 0) && n == sizeof t && t.version == LEO_TEST_VERSION)
		for (int i = WIFI; i <= MAP; i += MAP - WIFI) {
			leo_u32 key = i == WIFI ? LEO_T_WIFI_ALWAYS : LEO_T_MAP;
			int want = value[i] < 0 ? 0 : i == WIFI ? value[i] > 0 : value[i];
			if (!(t.can >> key & 1) || done[i] == want) continue;
			struct leo_test_set s = { LEO_TEST_VERSION, key, (leo_u32)want, { 0, 0, 0 }, { 0, 0, 0 } };
			/* nothing in the file and nothing asked yet: a boot argument stays */
			if (value[i] >= 0 || done[i] >= 0) (void)sysctlbyname("kern.leotest", 0, 0, &s, sizeof s);
			done[i] = want;
		}
	struct leo_keyvib_state v;
	n = sizeof v;
	if (value[VIB] >= 0 && done[VIB] != value[VIB] && !sysctlbyname("kern.leokeyvib", &v, &n, 0, 0) && n == sizeof v
	    && v.version == LEO_KEYVIB_VERSION && v.have) {
		struct leo_keyvib_set s = { LEO_KEYVIB_VERSION, LEO_KEYVIB_LEVEL, (leo_u32)value[VIB] };
		done[VIB] = value[VIB];
		(void)sysctlbyname("kern.leokeyvib", 0, 0, &s, sizeof s);
	}
	n = sizeof k;
	if (sysctlbyname("kern.leokeys", &k, &n, 0, 0) || n != sizeof k || k.version != LEO_KEYS_VERSION) return;
	const leo_u32 is[8] = { 0, k.light, k.timeout, k.anim, k.fade_in, k.fade_out, k.breath, k.missed };
	for (int i = LEO_KEYS_LIGHT; i <= LEO_KEYS_MISSED; ++i) {
		int want = value[i] < 0 ? (int)k.defaults[i] : value[i];
		if (!(k.have >> i & 1) || done[i] == want) continue;
		done[i] = want;
		struct leo_keys_set s = { LEO_KEYS_VERSION, (leo_u32)i, (leo_u32)want };
		if (is[i] != (leo_u32)want) (void)sysctlbyname("kern.leokeys", 0, 0, &s, sizeof s);  /* out of range: the kernel refuses it */
	}
	if (previewed) {
		struct leo_keys_set s = { LEO_KEYS_VERSION, LEO_KEYS_PREVIEW, 1 };
		previewed = 0;
		if (k.have >> LEO_KEYS_PREVIEW & 1) (void)sysctlbyname("kern.leokeys", 0, 0, &s, sizeof s);
	}
}
