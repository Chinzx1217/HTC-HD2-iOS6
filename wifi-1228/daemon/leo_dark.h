/* Our background programs in the dark: they sleep up to a minute instead of one second, and wake at once when the screen comes on.
 * SpringBoard posts SCREEN when the screen goes off and on. That has to be seen when it goes off, each time; without it we look every
 * five seconds. For two minutes after the screen went dark everything runs as before, so what was just changed is saved and told.
 * A signal (the end, a child that ended) wakes too, by a pipe: nothing can fall between the look and the sleep. Used by leo-wifi-dhcp and leo-xtra. */
#ifndef LEO_DARK_H
#define LEO_DARK_H
#ifndef LEO_NONBLOCK
#define LEO_NONBLOCK 4
#endif
struct leo_dark { leo_u64 dark_at; leo_u32 seen, before; int proved; };
enum { LEO_DARK_AFTER = 120, LEO_DARK_LINK = 5, LEO_DARK_BLIND = 5, LEO_DARK_LONG = 60 };       /* seconds */

/* how long to sleep. seen = messages so far; busy = something runs; link = joined, then the lease and the clock want us more often */
static leo_u32 leo_dark_wait(struct leo_dark *k, leo_u64 now, int lit, int busy, int link, leo_u32 seen, leo_u32 step)
{
	if (lit) {
		k->dark_at = 0;
		k->proved = 0;
		k->before = k->seen;            /* the message may come a moment before the screen reads dark */
		k->seen = seen;
		return step;
	}
	if (!k->dark_at) k->dark_at = now ? now : 1;
	if (seen != k->before) k->proved = 1;
	if (busy || now < k->dark_at + LEO_DARK_AFTER) return step;
	leo_u32 most = link ? LEO_DARK_LINK : k->proved ? LEO_DARK_LONG : LEO_DARK_BLIND;
	return most > step ? most : step;
}

#define SCREEN "com.apple.springboard.hasBlankedScreen"
typedef struct { int sec, usec; } LeoDarkTime;
extern leo_u32 notify_register_file_descriptor(const char *, int *, int, int *);
extern int select(int, void *, void *, void *, LeoDarkTime *);
extern int pipe(int *);
extern int fcntl(int, int, ...);
extern long read(int, void *, leo_size), write(int, const void *, leo_size);
static int leo_dark_fd = -1, leo_dark_pipe[2] = { -1, -1 };

/* from a signal handler */
static __attribute__((unused)) void leo_dark_poke(void) { if (leo_dark_pipe[1] >= 0) (void)write(leo_dark_pipe[1], "", 1); }
static void leo_dark_begin(void)
{
	int token;
	if (pipe(leo_dark_pipe)) leo_dark_pipe[0] = leo_dark_pipe[1] = -1;
	for (int i = 0; i < 2; ++i) if (leo_dark_pipe[i] >= 0) {
		(void)fcntl(leo_dark_pipe[i], 2 /* F_SETFD */, 1);
		(void)fcntl(leo_dark_pipe[i], 4 /* F_SETFL */, LEO_NONBLOCK);
	}
	if (notify_register_file_descriptor(SCREEN, &leo_dark_fd, 0, &token)) leo_dark_fd = -1;
	else (void)fcntl(leo_dark_fd, 2, 1);
}
#ifndef LEO_DARK_TEST
static int leo_dark_lit(void)
{
	leo_i64 n = 1;
	CFMutableDictionaryRef match = IOServiceMatching("IOS7LeoBacklight");
	leo_u32 service = match ? IOServiceGetMatchingService(0, match) : 0;
	CFStringRef key = service ? CFStringCreateWithCString(0, "DisplayPowerState", LEO_CF_ASCII) : 0;
	CFTypeRef v = key ? IORegistryEntryCreateCFProperty(service, key, 0, 0) : 0;
	if (key) CFRelease(key);
	if (service) (void)IOObjectRelease(service);
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) (void)CFNumberGetValue(v, LEO_CF_SINT64, &n);
	if (v) CFRelease(v);
	return n != 0;                          /* not known = lit = as before */
}
#endif
/* sleeps and returns how many messages came */
static leo_u32 leo_dark_sleep(leo_u32 seconds, leo_u32 step)
{
	leo_u32 set[32], messages = 0;
	const int top = leo_dark_fd > leo_dark_pipe[0] ? leo_dark_fd : leo_dark_pipe[0];
	int late = 0;
	if (seconds <= step || top < 0 || top > 1023) { (void)sleep(step); late = 1; }
	for (int i = 0; top >= 0 && top <= 1023 && i < 8; ++i) {
		LeoDarkTime t = { late ? 0 : (int)seconds, 0 };
		unsigned char bytes[64];
		(void)memset(set, 0, sizeof set);
		if (leo_dark_fd >= 0) set[leo_dark_fd / 32] |= 1u << leo_dark_fd % 32;
		if (leo_dark_pipe[0] >= 0) set[leo_dark_pipe[0] / 32] |= 1u << leo_dark_pipe[0] % 32;
		int n = select(top + 1, set, 0, 0, &t);
		if (!n) break;
		late = 1;                       /* what else is there? without waiting */
		if (n < 0) continue;            /* a signal: its byte is in the pipe */
		if (leo_dark_pipe[0] >= 0 && set[leo_dark_pipe[0] / 32] >> leo_dark_pipe[0] % 32 & 1) (void)read(leo_dark_pipe[0], bytes, sizeof bytes);
		if (leo_dark_fd >= 0 && set[leo_dark_fd / 32] >> leo_dark_fd % 32 & 1 && read(leo_dark_fd, bytes, 4) == 4) ++messages;
	}
	return messages;
}
/* instead of sleep(step); now = seconds of a clock that never jumps */
static void leo_dark_rest(leo_u64 now, int busy, int link, leo_u32 step)
{
	static struct leo_dark k;
	static leo_u32 seen;
	leo_u32 n = leo_dark_wait(&k, now, leo_dark_lit(), busy, link, seen, step);
	seen += leo_dark_sleep(n, step);
}
#endif
