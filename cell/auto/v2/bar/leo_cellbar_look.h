/* What leo_cellbar.h needs from the phone. Included by statusbar.c only. */
typedef struct { int sec, nsec; } CellTime;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; CellTime atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } CellStat;
extern int lstat(const char *, CellStat *);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern leo_u32 notify_register_check(const char *, int *), notify_get_state(int, leo_u64 *), notify_set_state(int, leo_u64);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFTypeID CFArrayGetTypeID(void), CFBooleanGetTypeID(void);
extern leo_bool CFBooleanGetValue(CFTypeRef);
extern CFIndex CFArrayGetCount(CFTypeRef);
extern const void *CFArrayGetValueAtIndex(CFTypeRef, CFIndex);
#define CELL_GLOBAL "/private/var/mobile/Library/Preferences/.GlobalPreferences.plist"
#define CELL_SETTINGS "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
#define CELL_RADIOS "/private/var/preferences/SystemConfiguration/com.apple.radios.plist"

struct cell_file { const char *path; CellTime time; leo_u64 ino; };
/* The dictionary in the file if the file has changed since the last look, else 0. A file that cannot be read for a moment changes nothing. */
static CFTypeRef cell_plist(struct cell_file *f)
{
	static unsigned char bytes[32769];
	CellStat s;
	if (lstat(f->path, &s) || !s.size || s.size >= sizeof bytes || (s.ino == f->ino && s.mtime.sec == f->time.sec && s.mtime.nsec == f->time.nsec)) return 0;
	LeoFILE *h = fopen(f->path, "rb");
	if (!h) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, h);
	(void)fclose(h);
	if (n != s.size) return 0;
	f->ino = s.ino;
	f->time = s.mtime;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) != CFDictionaryGetTypeID()) { CFRelease(list); list = 0; }
	return list;
}

/* the language of the user */
static const char *cell_language(void)
{
	static char language[16];
	static struct cell_file file = { CELL_GLOBAL, { 0, 0 }, 0 };
	CFTypeRef list = cell_plist(&file);
	CFStringRef key = list ? CFStringCreateWithCString(0, "AppleLanguages", LEO_CF_ASCII) : 0;
	if (key) {
		CFTypeRef a = CFDictionaryGetValue(list, key), first = a && CFGetTypeID(a) == CFArrayGetTypeID() && CFArrayGetCount(a) > 0 ? CFArrayGetValueAtIndex(a, 0) : 0;
		if (!first || CFGetTypeID(first) != CFStringGetTypeID() || !CFStringGetCString(first, language, sizeof language, LEO_CF_ASCII)) language[0] = 0;
		CFRelease(key);
	}
	if (list) CFRelease(list);
	return language;
}
/* Apple's switch, read here too: leo-cell is not there in every kernel */
static int cell_plane(void)
{
	static int plane;
	static struct cell_file file = { CELL_RADIOS, { 0, 0 }, 0 };
	CFTypeRef list = cell_plist(&file);
	CFStringRef key = list ? CFStringCreateWithCString(0, "AirplaneMode", LEO_CF_ASCII) : 0;
	if (key) {
		CFTypeRef v = CFDictionaryGetValue(list, key);
		leo_i64 n = 0;
		if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) n = CFBooleanGetValue(v);
		else if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v)) (void)CFNumberGetValue(v, LEO_CF_SINT64, &n);
		plane = n != 0;
		CFRelease(key);
	}
	if (list) CFRelease(list);
	return plane;
}

/* "Maximum Smoothness" of the page HTC HD2 (work\smooth60, kern.leohd2 key 8). The kernel starts with it off, so it is given again after every start
 * of the phone, once the GPU has started; if the kernel says no, again after a minute. wish -1 = nobody has touched the switch: nothing is done. */
#include "leo_hd2.h"
enum { SMOOTH_KEY = 8, SMOOTH_REST = 60 };
static void smooth_follow(int wish)
{
	static int last = -1, rest;
	struct leo_hd2_state s;
	struct leo_hd2_set to = { LEO_HD2_VERSION, SMOOTH_KEY, wish == 1 };
	leo_size n = sizeof s;
	if (wish != last) rest = 0;
	last = wish;
	if (rest) { --rest; return; }
	if (wish < 0 || sysctlbyname("kern.leohd2", &s, &n, 0, 0) || n != sizeof s || s.version != LEO_HD2_VERSION || !(s.have >> SMOOTH_KEY & 1)) return;
	if ((int)(s.on >> SMOOTH_KEY & 1) == wish || (wish && s.note != LEO_NOTE_STARTED)) return;
	if (sysctlbyname("kern.leohd2", 0, 0, &to, sizeof to)) rest = SMOOTH_REST;
}

/* The library in SpringBoard runs and shows the name of the Wi-Fi (home1228\src\extras_choice.h): version 1 with BarFull, version 2 with BarName,
 * BarFull if that is not there. Low byte of the state = its version, 0x100 = it is off after a crash */
static int cell_full(void)
{
	static int full, name = -1, smooth = -1, token;                  /* -1 = not there */
	static leo_bool registered;
	static struct cell_file file = { CELL_SETTINGS, { 0, 0 }, 0 };
	leo_u64 ready = 0;
	CFTypeRef list = cell_plist(&file);
	for (int i = 0; list && i < 3; ++i) {
		CFStringRef key = CFStringCreateWithCString(0, i == 2 ? "Smooth" : i ? "BarName" : "BarFull", LEO_CF_ASCII);
		if (!key) continue;
		CFTypeRef v = CFDictionaryGetValue(list, key);
		leo_i64 n = -1;
		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v)) (void)CFNumberGetValue(v, LEO_CF_SINT64, &n);
		if (i == 2) smooth = n == 0 || n == 1 ? (int)n : -1;
		else if (i) name = n == 0 || n == 1 ? (int)n : -1;
		else full = n == 1;
		CFRelease(key);
	}
	if (list) CFRelease(list);
	smooth_follow(smooth);
	if (!registered) registered = !notify_register_check("org.htcleo.hd2settings.extrasready", &token);
	if (!registered || notify_get_state(token, &ready) || !(ready & 0xff) || (ready & 0x100)) return 0;
	return (ready & 0xff) >= 2 && name >= 0 ? name : full;
}

/* the page HTC HD2 says "No SIM" only while this state is 1 */
static void cell_tell(int absent)
{
	static int token, told = -1;
	static leo_bool registered;
	if (!registered) registered = !notify_register_check("org.htcleo.cell.nosim", &token);
	if (registered && absent != told && !notify_set_state(token, (leo_u64)absent)) told = absent;
}

static struct leo_cell_state cell;
/* Once a second. Without a mobile part in the kernel `cell` stays empty: No Service. */
static int cell_fill(leo_u32 *data, int wifi)
{
	static int token;
	static leo_bool registered;
	static unsigned searched;
	leo_size n = sizeof cell;
	leo_u64 says = 0;
	if (sysctlbyname("kern.leocell", &cell, &n, 0, 0) || n != sizeof cell || cell.version != LEO_CELL_VERSION || !cell.have) (void)memset(&cell, 0, sizeof cell);
	if (!registered) registered = !notify_register_check("org.htcleo.cell", &token);
	if (!registered || notify_get_state(token, &says)) says = 0;
	int absent = cell_absent(&cell);
	if (!absent && cell.sim == LEO_CELL_SIM_NONE) cell.sim = LEO_CELL_SIM_UNKNOWN;
	cell_tell(absent);
	searched = cell_searches(&cell) ? searched + 1 : 0;
	int full = cell_full(), any = cell_bar(data, &cell, cell_plane() || (cell.have && (says & CELL_SAYS_PLANE)), searched, wifi, cell_language());
	if (any && wifi && full) cell_leave(data);
	return any;
}
