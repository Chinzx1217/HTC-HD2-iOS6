/* What leo_cellbar.h needs from the phone. Included by statusbar.c only. */
typedef struct { int sec, nsec; } CellTime;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; CellTime atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } CellStat;
extern int lstat(const char *, CellStat *);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern leo_u32 notify_register_check(const char *, int *), notify_get_state(int, leo_u64 *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFTypeID CFArrayGetTypeID(void);
extern CFIndex CFArrayGetCount(CFTypeRef);
extern const void *CFArrayGetValueAtIndex(CFTypeRef, CFIndex);
#define CELL_GLOBAL "/private/var/mobile/Library/Preferences/.GlobalPreferences.plist"

/* the language of the user; looked at again when the file has changed */
static const char *cell_language(void)
{
	static char language[16];
	static unsigned char bytes[32769];
	static CellTime time;
	static leo_u64 ino;
	CellStat s;
	if (lstat(CELL_GLOBAL, &s) || !s.size || s.size >= sizeof bytes || (s.ino == ino && s.mtime.sec == time.sec && s.mtime.nsec == time.nsec)) return language;
	LeoFILE *f = fopen(CELL_GLOBAL, "rb");
	if (!f) return language;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	if (n != s.size) return language;
	ino = s.ino;
	time = s.mtime;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	CFStringRef key = CFStringCreateWithCString(0, "AppleLanguages", LEO_CF_ASCII);
	if (data) CFRelease(data);
	if (list && key && CFGetTypeID(list) == CFDictionaryGetTypeID()) {
		CFTypeRef a = CFDictionaryGetValue(list, key), first = a && CFGetTypeID(a) == CFArrayGetTypeID() && CFArrayGetCount(a) > 0 ? CFArrayGetValueAtIndex(a, 0) : 0;
		if (!first || CFGetTypeID(first) != CFStringGetTypeID() || !CFStringGetCString(first, language, sizeof language, LEO_CF_ASCII)) language[0] = 0;
	}
	if (key) CFRelease(key);
	if (list) CFRelease(list);
	return language;
}

static struct leo_cell_state cell;
static leo_u32 cell_says;
/* 0 = this kernel has no mobile part */
static int cell_look(void)
{
	static int token;
	static leo_bool registered;
	leo_size n = sizeof cell;
	leo_u64 state = 0;
	if (sysctlbyname("kern.leocell", &cell, &n, 0, 0) || n != sizeof cell || cell.version != LEO_CELL_VERSION || !cell.have) { cell.have = 0; return 0; }
	if (!registered) registered = !notify_register_check("org.htcleo.cell", &token);
	cell_says = registered && !notify_get_state(token, &state) ? (leo_u32)state : 0;
	return 1;
}
