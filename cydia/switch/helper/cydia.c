/* /usr/libexec/leo-cydia   show | hide | restart
 *
 * Shows or hides the icon of Cydia, for the page "HTC HD2" in Settings, which runs as the normal user: this small program is setuid root and
 * takes nothing but one of the three fixed words. No path, no environment and no preferences file has a say in what it does.
 * show, hide: the tag "hidden" in Cydia's own Info.plist, as Apple's hidden apps have it, and in the stored list of apps, which SpringBoard reads.
 *             Both files are written beside the old one and take its place in one move; nothing else of Cydia is touched.
 * restart:    SpringBoard gets signal 15, which the kernel counts as planned, but never before it has run 65 seconds: the kernel leaves our own
 *             libraries out when SpringBoard ends twice within a minute.
 * Ends with 0 = done, else one of the numbers below. */
#include "runtime_abi.h"
typedef const void *CFDataRef;
typedef void *CFMutableArrayRef;
extern unsigned geteuid(void), getuid(void);
extern int setuid(unsigned), setsid(void), open(const char *, int, ...), close(int), fsync(int), unlink(const char *);
extern int fchown(int, unsigned, unsigned), fchmod(int, unsigned short), rename(const char *, const char *), strcmp(const char *, const char *);
extern long read(int, void *, leo_size), write(int, const void *, leo_size), time(long *);
extern int sysctl(int *, unsigned, void *, leo_size *, void *, leo_size);
extern void *malloc(leo_size);
extern void free(void *);
extern CFDataRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex), CFPropertyListCreateData(CFAllocatorRef, CFTypeRef, int, leo_u32, void *);
extern const unsigned char *CFDataGetBytePtr(CFDataRef);
extern CFIndex CFDataGetLength(CFDataRef), CFArrayGetCount(CFTypeRef);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFDataRef, leo_u32, int *, void *);
extern CFTypeID CFArrayGetTypeID(void);
extern const void *CFArrayGetValueAtIndex(CFTypeRef, CFIndex);
extern leo_bool CFEqual(CFTypeRef, CFTypeRef);
extern CFMutableArrayRef CFArrayCreateMutable(CFAllocatorRef, CFIndex, const void *);
extern void CFArrayAppendValue(CFMutableArrayRef, const void *), CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern void CFDictionaryRemoveValue(CFMutableDictionaryRef, const void *);
extern const int kCFTypeArrayCallBacks;                      /* only its address is used */

enum { Done, BadWord, NoRoot, NoCydia, NotWritten, NoList, NoBoard, NotEnded };
#ifndef ROOT
#define ROOT ""
#endif
#define INFO ROOT "/Applications/Cydia.app/Info.plist"
#define INFO_NEW ROOT "/Applications/Cydia.app/.leo-info"
#define CACHES ROOT "/private/var/mobile/Library/Caches"
#define LIST CACHES "/com.apple.mobile.installation.plist"
#define LIST_NEW CACHES "/.leo-list"
#define LIVED 65
#define ROOM (1L << 22)

static CFStringRef Str(const char *s) { return CFStringCreateWithCString(0, s, LEO_CF_ASCII); }

/* a whole property list that can be changed, 0 = not there or not one */
static CFMutableDictionaryRef Load(const char *path)
{
	int fd = open(path, 0x0100 /* no link */);
	unsigned char *b;
	long n = 0, k;
	CFDataRef d;
	CFTypeRef p = 0;

	if (fd < 0)
		return 0;
	if (!(b = malloc(ROOM))) {
		(void)close(fd);
		return 0;
	}
	while (n < ROOM && (k = read(fd, b + n, (leo_size)(ROOM - n))) > 0)
		n += k;
	(void)close(fd);
	if (n > 0 && n < ROOM && (d = CFDataCreate(0, b, n))) {
		p = CFPropertyListCreateWithData(0, d, 2 /* everything can be changed */, 0, 0);
		CFRelease(d);
	}
	free(b);
	if (p && CFGetTypeID(p) != CFDictionaryGetTypeID()) {
		CFRelease(p);
		p = 0;
	}
	return (CFMutableDictionaryRef)p;
}

static int Save(CFTypeRef what, const char *path, const char *fresh, unsigned owner)
{
	CFDataRef d = CFPropertyListCreateData(0, what, 200 /* binary */, 0, 0);
	int fd, good = 0;

	if (!d)
		return 0;
	(void)unlink(fresh);
	fd = open(fresh, 0x0001 | 0x0100 | 0x0200 | 0x0800 /* write, no link, make, only new */, 0600);
	if (fd >= 0) {
		const unsigned char *b = CFDataGetBytePtr(d);
		long n = CFDataGetLength(d), at = 0, k;

		while (at < n && (k = write(fd, b + at, (leo_size)(n - at))) > 0)
			at += k;
		good = at == n && !fchown(fd, owner, owner) && !fchmod(fd, 0644) && !fsync(fd);
		(void)close(fd);
		good = good && !rename(fresh, path);
		if (!good)
			(void)unlink(fresh);
	}
	CFRelease(d);
	return good;
}

/* 1 = changed, 0 = was so already */
static int Tag(CFMutableDictionaryRef info, int hide)
{
	CFStringRef key = Str("SBAppTags"), hidden = Str("hidden");
	CFTypeRef old = CFDictionaryGetValue(info, key);
	CFMutableArrayRef tags = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
	CFIndex i, n = old && CFGetTypeID(old) == CFArrayGetTypeID() ? CFArrayGetCount(old) : 0;
	int was = 0;

	for (i = 0; i < n; ++i) {
		const void *t = CFArrayGetValueAtIndex(old, i);

		if (CFEqual(t, hidden))
			was = 1;
		else
			CFArrayAppendValue(tags, t);
	}
	if (hide)
		CFArrayAppendValue(tags, hidden);
	if (was != hide) {
		if (CFArrayGetCount(tags))
			CFDictionarySetValue(info, key, tags);
		else
			CFDictionaryRemoveValue(info, key);
	}
	CFRelease(tags);
	CFRelease(hidden);
	CFRelease(key);
	return was != hide;
}

/* Cydia in "System" of the stored list: a dictionary by bundle identifier, or an array of the apps */
static CFMutableDictionaryRef Entry(CFMutableDictionaryRef list)
{
	CFStringRef key = Str("System"), id = Str("com.saurik.Cydia"), idkey = Str("CFBundleIdentifier");
	CFTypeRef system = CFDictionaryGetValue(list, key), found = 0;

	if (system && CFGetTypeID(system) == CFDictionaryGetTypeID())
		found = CFDictionaryGetValue(system, id);
	else if (system && CFGetTypeID(system) == CFArrayGetTypeID()) {
		CFIndex i, n = CFArrayGetCount(system);

		for (i = 0; i < n && !found; ++i) {
			CFTypeRef app = CFArrayGetValueAtIndex(system, i), v;

			if (CFGetTypeID(app) == CFDictionaryGetTypeID() && (v = CFDictionaryGetValue(app, idkey)) && CFEqual(v, id))
				found = app;
		}
	}
	if (found && CFGetTypeID(found) != CFDictionaryGetTypeID())
		found = 0;
	CFRelease(key);
	CFRelease(id);
	CFRelease(idkey);
	return (CFMutableDictionaryRef)found;
}

/* struct kinfo_proc of a 32-bit system: 492 bytes, start time at 0, number at 24, name at 163 */
#define PROC 492
static int Find(const char *name, long *start)
{
	int mib[3] = { 1, 14, 0 }, pid = 0;
	leo_size n = 0, i;
	char *b, comm[17];

	if (sysctl(mib, 3, 0, &n, 0, 0) || !n)
		return 0;
	n += 16 * PROC;
	if (!(b = malloc(n)))
		return 0;
	if (!sysctl(mib, 3, b, &n, 0, 0) && n % PROC == 0)
		for (i = 0; i < n; i += PROC) {
			memcpy(comm, b + i + 163, 16);
			comm[16] = 0;
			if (strcmp(comm, name))
				continue;
			memcpy(&pid, b + i + 24, 4);
			if (start)
				memcpy(start, b + i, 4);
			break;
		}
	free(b);
	return pid > 1 ? pid : 0;
}
static void End(const char *name)
{
	int pid = Find(name, 0);

	if (pid)
		(void)kill(pid, 15);
}

static int Icon(int hide)
{
	CFMutableDictionaryRef info, list, entry;
	int bad = Done;

	if (!(info = Load(INFO)))
		return NoCydia;
	if (Tag(info, hide) && !Save(info, INFO, INFO_NEW, 0))
		bad = NotWritten;
	CFRelease(info);
	if (bad || !(list = Load(LIST)))                     /* no list: iOS makes it from the apps themselves */
		return bad;
	if ((entry = Entry(list)) && Tag(entry, hide)) {
		if (!Save(list, LIST, LIST_NEW, 501))
			bad = NoList;
		else {                                       /* they keep the old list in memory; they start again when somebody asks them */
			End("installd");
			End("lsd");
		}
	}
	CFRelease(list);
	return bad;
}

static int Restart(void)
{
	long start = 0, age;
	int pid = 0, i;

	(void)setsid();                                      /* Settings, which started us, ends together with SpringBoard */
	for (i = 0; i <= LIVED; ++i) {
		if (!(pid = Find("SpringBoard", &start)))
			return NoBoard;
		age = time(0) - start;
		if (age < 0 || age >= LIVED)
			break;
		(void)sleep(1);
	}
	if (kill(pid, 15))
		return NotEnded;
	for (i = 0; i < 30; ++i) {
		if (Find("SpringBoard", 0) != pid)
			return Done;
		(void)sleep(1);
	}
	return NotEnded;
}

int leo_cydia(int count, char **words);
int leo_cydia(int count, char **words)
{
	const char *word = count == 2 ? words[1] : "";
	int hide = !strcmp(word, "hide"), restart = !strcmp(word, "restart"), r;

	if (!hide && !restart && strcmp(word, "show"))
		return BadWord;
	if (geteuid() || (getuid() && getuid() != 501) || setuid(0))
		return NoRoot;
	r = restart ? Restart() : Icon(hide);
	syslog(5, "leo-cydia: %s, result %d", word, r);
	return r;
}
