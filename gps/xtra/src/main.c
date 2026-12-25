/* leo-xtra: brings the orbit data of the GPS satellites (XTRA) to the receiver. A program of its own, started by leo-wifi-dhcp (helpers.c).
 *
 * Without a kernel that has kern.leoxtra and the boot argument leo_gps=5 it ends at once with 0 and is not started again.
 * It asks only while iOS uses the receiver (Location Services is on then), only while Wi-Fi is connected and only over the Wi-Fi
 * interface, and only when the stored file is more than a day old. The question is the same for every phone: no name, no number, no
 * place, no cookie. The file is public and the same for everybody. leo-save does not
 * keep it (38 KB more to read at every start): after a restart it is fetched again, unless permanent storage (leo_persist) is on.
 * Nothing is executed from the file; form, size and date are checked here and again in the kernel. */
#include "runtime_abi.h"
#include "xtra.h"
typedef struct { int sec, usec; } Timeval;
struct in { unsigned char len, family, port[2], ip[4], zero[8]; };
struct host { char *name; char **aliases; int type, length; char **addresses; };
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int socket(int, int, int), connect(int, const void *, leo_u32), close(int), setsockopt(int, int, int, const void *, leo_u32);
extern long send(int, const void *, leo_size, int), recv(int, void *, leo_size, int);
extern struct host *gethostbyname(const char *);
extern unsigned if_nametoindex(const char *);
extern int gettimeofday(Timeval *, void *), rename(const char *, const char *), unlink(const char *), chmod(const char *, unsigned short);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern int snprintf(char *, leo_size, const char *, ...);
#define KEPT "/private/var/db/org.htcleo.xtra.bin"
enum { STREAM = 1, INET = 2, SOCKET = 0xffff, SEND_TIMEOUT = 0x1005, RECEIVE_TIMEOUT = 0x1006, NO_SIGNAL = 0x1022, BOUND_IF = 25, WIFI_CONNECTED = 4, SECONDS = 90 };

/* Qualcomm's public servers. The second ones of each name (xtra2, xtrapath2) send the week number in another form and are left out. */
static const char *const servers[] = { "xtra1.gpsonextra.net", "xtrapath1.izatcloud.net", "xtra3.gpsonextra.net", "xtrapath3.izatcloud.net" };

static unsigned interface;
static int state(struct leo_xtra_state *s)
{
	leo_size n = sizeof *s;
	return sysctlbyname("kern.leoxtra", s, &n, 0, 0) || n != sizeof *s;
}
static u32 clock_now(void)
{
	Timeval t = { 0, 0 };
	(void)gettimeofday(&t, 0);
	return t.sec > 0 ? (u32)t.sec : 0;
}
static u32 uptime(void)
{
	static LeoTimebase b;
	if (!b.denom) (void)mach_timebase_info(&b);
	return b.denom ? (u32)(mach_absolute_time() / 1000000ULL * b.numer / b.denom / 1000ULL) : 0;
}
static CFTypeRef get(CFTypeRef d, const char *name)
{
	CFStringRef key = CFStringCreateWithCString(0, name, LEO_CF_ASCII);
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (key) CFRelease(key);
	return v;
}
static int wifi(void)
{
	char name[16];
	leo_i64 n = 0;
	CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
	leo_u32 service = match ? IOServiceGetMatchingService(0, match) : 0;
	interface = 0;
	if (!service) return 0;
	CFStringRef key = CFStringCreateWithCString(0, "HD2WiFiStatus", LEO_CF_ASCII);
	CFTypeRef d = key ? IORegistryEntryCreateCFProperty(service, key, 0, 0) : 0;
	if (key) CFRelease(key);
	(void)IOObjectRelease(service);
	if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
		CFTypeRef v = get(d, "State"), i = get(d, "InterfaceName");
		if (v && i && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, LEO_CF_SINT64, &n) && n == WIFI_CONNECTED
		    && CFGetTypeID(i) == CFStringGetTypeID() && CFStringGetCString(i, name, sizeof name, LEO_CF_ASCII)) interface = if_nametoindex(name);
	}
	if (d) CFRelease(d);
	return interface != 0;
}
static u32 load(unsigned char *to, u32 most)
{
	LeoFILE *f = fopen(KEPT, "rb");
	if (!f) return 0;
	leo_size n = fread(to, 1, most, f);
	int bad = ferror(f);
	(void)fclose(f);
	return bad ? 0 : (u32)n;
}
static int store(const unsigned char *from, u32 n)
{
	LeoFILE *f = fopen(KEPT ".leo", "wb");                        /* leo-save leaves out names that end so */
	if (!f) return -1;
	int bad = fwrite(from, 1, n, f) != n;
	bad |= fclose(f) != 0;
	bad |= chmod(KEPT ".leo", 0600) != 0;
	if (!bad && !rename(KEPT ".leo", KEPT)) return 0;
	(void)unlink(KEPT ".leo");
	return -1;
}
static u32 fetch(unsigned which, unsigned char *to, u32 most)
{
	const u32 begun = uptime();
	const Timeval wait = { 15, 0 };
	const int one = 1;
	char ask[160];
	u32 n = 0;
	struct host *h = gethostbyname(servers[which]);
	if (!h || h->type != INET || h->length != 4 || !h->addresses[0]) return 0;
	struct in a = { sizeof a, INET, { 0, 80 }, { 0 }, { 0 } };
	(void)memcpy(a.ip, h->addresses[0], 4);
	int size = snprintf(ask, sizeof ask, "GET /xtra.bin HTTP/1.0\r\nHost: %s\r\nUser-Agent: curl\r\nConnection: close\r\n\r\n", servers[which]);
	int fd = socket(INET, STREAM, 0);
	if (fd < 0) return 0;
	if (!setsockopt(fd, 0, BOUND_IF, &interface, sizeof interface)          /* never over the mobile network */
	    && !setsockopt(fd, SOCKET, NO_SIGNAL, &one, sizeof one)
	    && !setsockopt(fd, SOCKET, SEND_TIMEOUT, &wait, sizeof wait) && !setsockopt(fd, SOCKET, RECEIVE_TIMEOUT, &wait, sizeof wait)
	    && !connect(fd, &a, sizeof a) && send(fd, ask, (leo_size)size, 0) == size) {
		long got = 1;
		while (n < most && uptime() - begun < SECONDS && (got = recv(fd, to + n, most - n, 0)) > 0) n += (u32)got;
		if (got) n = 0;                                         /* an error, too slow or too long: not a whole answer */
	}
	(void)close(fd);
	return n;
}
static int give(const unsigned char *from, u32 n) { return sysctlbyname("kern.leoxtra", 0, 0, (void *)from, n); }

int main(void)
{
	static const struct xtra_ops ops = { state, clock_now, uptime, wifi, load, store, fetch, give };
	static struct xtra x;
	for (;;) {
		int did = xtra_step(&x, &ops, sizeof servers / sizeof *servers);
		if (did & XTRA_END) return 0;
		if (did) syslog(5, "leo-xtra: %s%s%s", did & XTRA_GAVE_STORED ? "stored orbit data handed over " : "", did & XTRA_GAVE_NEW ? "new orbit data handed over" : "",
		                did & XTRA_FAILED ? "this server gave no usable orbit data" : "");
		(void)sleep(5);
	}
}
