/* What leo_cellbar.h needs from the phone. Included by statusbar.c only. */
typedef struct { int sec, nsec; } CellTime;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; CellTime atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } CellStat;
extern int lstat(const char *, CellStat *);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern leo_u32 notify_register_check(const char *, int *), notify_get_state(int, leo_u64 *);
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

/* "Full Status Bar" is on and the library in SpringBoard runs (home1228\src\extras_choice.h): low byte = its version, 0x100 = it is off after a crash */
static int cell_full(void)
{
	static int full, token;
	static leo_bool registered;
	static struct cell_file file = { CELL_SETTINGS, { 0, 0 }, 0 };
	leo_u64 ready = 0;
	CFTypeRef list = cell_plist(&file);
	CFStringRef key = list ? CFStringCreateWithCString(0, "BarFull", LEO_CF_ASCII) : 0;
	if (key) {
		CFTypeRef v = CFDictionaryGetValue(list, key);
		leo_i64 n = 0;
		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v)) (void)CFNumberGetValue(v, LEO_CF_SINT64, &n);
		full = n == 1;
		CFRelease(key);
	}
	if (list) CFRelease(list);
	if (!registered) registered = !notify_register_check("org.htcleo.hd2settings.extrasready", &token);
	return full && registered && !notify_get_state(token, &ready) && (ready & 0xff) && !(ready & 0x100);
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
	searched = cell_searches(&cell) ? searched + 1 : 0;
	int full = cell_full(), any = cell_bar(data, &cell, cell_plane() || (cell.have && (says & CELL_SAYS_PLANE)), searched, wifi, cell_language());
	if (any && wifi && full) cell_leave(data);
	return any;
}
