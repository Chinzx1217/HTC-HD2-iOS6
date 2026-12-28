/* leo-cell: the mobile connection for iOS. A program of its own, started by leo-wifi-dhcp (helpers.c).
 *
 * Without a kernel that has kern.leocell and the boot argument leo_cell it ends at once with 0 and is not started again.
 * It hands the settings of the page "HTC HD2" to the kernel, gives pdp_ip0 its address, tells configd about it (address, DNS, "last in
 * the order", so that Wi-Fi goes first) and counts the data. Apple's CommCenter is not used and stays off.
 *
 * configd's keys are session keys: they vanish when this program ends, however it ends.
 * The APN password comes over a socket in RAM, or from the page's file if the person let it be kept. No address, APN or password is ever logged.
 *
 * Data only with the key CellDataOn: the switch of a page that knows that data works (28 Dec). CellData of the pages before only stored a wish,
 * and a switch left on there must not start a connection that costs money.
 *
 * It also says to the kernel whether the SIM starts by itself (start.c): the kernel opens nothing before that word. */
#include "cell.h"
#include "start.h"
#include "runtime_abi.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
struct in { unsigned char len, family, port[2], ip[4], zero[8]; };
struct alias { char name[16]; struct in address, to, mask; };
struct request { char name[16]; union { struct in address; short flags; } u; };
struct local { unsigned char len, family; char path[104]; };
_Static_assert(sizeof(struct alias) == 64 && sizeof(struct request) == 32 && sizeof(struct local) == 106 && sizeof(Stat) == 108, "as the kernel has them");
extern int lstat(const char *, Stat *), unlink(const char *), chmod(const char *, unsigned short), chown(const char *, leo_u32, leo_u32), rename(const char *, const char *);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int socket(int, int, int), ioctl(int, unsigned long, ...), close(int), bind(int, const void *, leo_u32), listen(int, int), accept(int, void *, leo_u32 *);
extern int fcntl(int, int, ...), getpeereid(int, leo_u32 *, leo_u32 *);
extern long recv(int, void *, leo_size, int);
extern leo_u32 umask(leo_u32);
extern int snprintf(char *, leo_size, const char *, ...);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern leo_u32 notify_register_check(const char *, int *), notify_set_state(int, leo_u64), notify_post(const char *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef, CFIndex, const void *, const void *);
extern CFTypeRef CFArrayCreate(CFAllocatorRef, const void **, CFIndex, const void *);
extern void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[], kCFTypeArrayCallBacks[];
extern CFBooleanRef kCFBooleanTrue;
/* SystemConfiguration */
extern CFTypeRef SCDynamicStoreCreateWithOptions(CFAllocatorRef, CFStringRef, CFDictionaryRef, void *, void *);
extern leo_bool SCDynamicStoreSetMultiple(CFTypeRef, CFDictionaryRef, CFTypeRef, CFTypeRef);
extern CFTypeRef SCDynamicStoreCopyValue(CFTypeRef, CFStringRef);

#define FOLDER "/private/var/mobile/Library/Preferences/"
#define PAGE FOLDER "org.htcleo.hd2settings.plist"
#define USED FOLDER "org.htcleo.celldata.plist"
#define RADIOS "/private/var/preferences/SystemConfiguration/com.apple.radios.plist"
#define SERVICE "/Network/Service/6C656F43-656C-4C00-8000-000000000001"   /* any fixed name that nobody else has */
enum { FILE_MAX = 32768, MOBILE = 501, WIFI_CONNECTED = 4 };
enum { AF_UNIX_ = 1, AF_INET_ = 2, STREAM = 1, DGRAM = 2, UP = 1 };
#define SIOCSIFFLAGS 0x80206910UL
#define SIOCGIFFLAGS 0xc0206911UL
#define SIOCDIFADDR 0x80206919UL
#define SIOCAIFADDR 0x8040691aUL

static volatile int stopping;
static void stop(int number) { (void)number; stopping = 1; }
static CFStringRef text(const char *t) { return CFStringCreateWithCString(0, t, LEO_CF_ASCII); }
static void put(CFMutableDictionaryRef d, const char *key, CFTypeRef v)          /* takes over v */
{
	CFStringRef k = text(key);
	if (d && k && v) CFDictionarySetValue(d, k, v);
	if (k) CFRelease(k);
	if (v) CFRelease(v);
}
static CFMutableDictionaryRef dictionary(void) { return CFDictionaryCreateMutable(0, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks); }
static CFTypeRef get(CFTypeRef d, const char *name)
{
	CFStringRef key = text(name);
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (key) CFRelease(key);
	return v;
}
static leo_i64 number(CFTypeRef d, const char *name)
{
	leo_i64 n = 0;
	CFTypeRef v = get(d, name);
	if (!v) return 0;
	if (CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue(v);
	return CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v) && CFNumberGetValue(v, LEO_CF_SINT64, &n) ? n : 0;
}
static void string(CFTypeRef d, const char *name, char *out, leo_u32 size)       /* too long or not ASCII: as if it were not there */
{
	CFTypeRef v = get(d, name);
	(void)memset(out, 0, size);
	if (v && CFGetTypeID(v) == CFStringGetTypeID() && !CFStringGetCString(v, out, (CFIndex)size, LEO_CF_ASCII)) (void)memset(out, 0, size);
}

struct file { const char *path; int seen; Time time; leo_u64 ino; };
/* The dictionary in the file if it is new, else 0. *gone = there is no file. A file that cannot be read for a moment changes nothing. */
static CFTypeRef fresh(struct file *f, int *gone)
{
	static unsigned char bytes[FILE_MAX + 1];
	Stat s;
	*gone = 0;
	if (lstat(f->path, &s)) { *gone = 1; f->seen = 0; return 0; }
	if ((s.mode & 0170000) != 0100000 || !s.size || s.size > FILE_MAX) return 0;
	if (f->seen && s.ino == f->ino && s.mtime.sec == f->time.sec && s.mtime.nsec == f->time.nsec) return 0;
	LeoFILE *h = fopen(f->path, "rb");
	if (!h) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, h);
	(void)fclose(h);
	if (n != s.size) return 0;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) != CFDictionaryGetTypeID()) { CFRelease(list); list = 0; }
	if (list) { f->seen = 1; f->ino = s.ino; f->time = s.mtime; }
	return list;
}

static struct leo_cell_want want;
static struct leo_start_want begin = { 0, 1, 0 };
static int reset;
static void read_settings(void)
{
	static struct file page = { PAGE, 0, { 0, 0 }, 0 }, radios = { RADIOS, 0, { 0, 0 }, 0 };
	static int page_known, radios_known, kept;
	int gone;
	CFTypeRef d = fresh(&page, &gone);
	page_known |= d || gone;
	if (d) {
		char password[LEO_CELL_LOGIN_MAX];
		string(d, "CellPassword", password, sizeof password);
		if (password[0] || kept) (void)memcpy(want.password, password, sizeof password);   /* not in the file and never was: what the socket brought stays */
		kept = password[0] != 0;
		(void)memset(password, 0, sizeof password);
		__asm__ volatile("" : : "r"(password) : "memory");
		begin.start = !get(d, "CellStart") || number(d, "CellStart") > 0;
		begin.type = (int)number(d, "CellNetworkType");
		want.data = number(d, "CellDataOn") > 0;
		want.roaming = number(d, "CellRoaming") > 0;
		reset = (int)number(d, "CellReset");
		string(d, "CellApn", want.apn, sizeof want.apn);
		string(d, "CellUser", want.user, sizeof want.user);
		CFRelease(d);
	}
	if (gone) want.data = 0;
	d = fresh(&radios, &gone);
	radios_known |= d || gone;
	if (d) { want.plane = number(d, "AirplaneMode") > 0; CFRelease(d); }
	begin.known = page_known && radios_known;
}

static int wifi_connected(void)
{
	CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoWiFiController");
	leo_u32 service = match ? IOServiceGetMatchingService(0, match) : 0;
	if (!service) return 0;
	CFStringRef key = text("HD2WiFiStatus");
	CFTypeRef d = key ? IORegistryEntryCreateCFProperty(service, key, 0, 0) : 0;
	if (key) CFRelease(key);
	(void)IOObjectRelease(service);
	int is = d && CFGetTypeID(d) == CFDictionaryGetTypeID() && number(d, "State") == WIFI_CONNECTED;
	if (d) CFRelease(d);
	return is;
}

static int look(struct leo_cell_state *s)
{
	leo_size n = sizeof *s;
	return sysctlbyname("kern.leocell", s, &n, 0, 0) || n != sizeof *s || s->version != LEO_CELL_VERSION || !s->have;
}
static void look_nets(struct leo_cell_nets *n)                    /* an older kernel: version 0 */
{
	leo_size k = sizeof *n;
	if (sysctlbyname("kern.leocellnets", n, &k, 0, 0) || k != sizeof *n) (void)memset(n, 0, sizeof *n);
}
static int op_nets(unsigned what, unsigned value)
{
	struct leo_cell_nets_order o = { LEO_NETS_VERSION, what, LEO_NET_ANY, value, "" };
	return sysctlbyname("kern.leocellnets", 0, 0, &o, sizeof o);
}
static int op_set(const struct leo_cell_set *s) { return sysctlbyname("kern.leocell", 0, 0, (void *)s, sizeof *s); }

/* ---- the interface ---- */
static void name_it(char name[16]) { (void)memset(name, 0, 16); (void)memcpy(name, "pdp_ip0", 7); }
static struct in place(const unsigned char ip[4])
{
	struct in a = { sizeof a, AF_INET_, { 0, 0 }, { ip[0], ip[1], ip[2], ip[3] }, { 0 } };
	return a;
}
static void no_address(int fd)
{
	for (int i = 0; i < 4; ++i) {                                /* one, or what a program before this one left */
		struct request r;
		(void)memset(&r, 0, sizeof r);
		name_it(r.name);
		r.u.address.len = sizeof r.u.address;
		r.u.address.family = AF_INET_;
		if (ioctl(fd, SIOCDIFADDR, &r)) break;
	}
}
static int address(const unsigned char *ip)
{
	static const unsigned char one[4] = { 255, 255, 255, 255 };
	int fd = socket(AF_INET_, DGRAM, 0), error = -1;
	if (fd < 0) return -1;
	no_address(fd);
	if (ip) {
		struct alias a;
		struct request r;
		(void)memset(&a, 0, sizeof a);
		(void)memset(&r, 0, sizeof r);
		name_it(a.name);
		name_it(r.name);
		a.address = a.to = place(ip);                             /* like an iPhone: the other end has our own address */
		a.mask = place(one);
		error = ioctl(fd, SIOCAIFADDR, &a);
		if (!error) error = ioctl(fd, SIOCGIFFLAGS, &r);
		if (!error) { r.u.flags |= UP; error = ioctl(fd, SIOCSIFFLAGS, &r); }
		if (error) no_address(fd);
	}
	(void)close(fd);
	return error;
}

/* ---- configd ----
 * No key Setup:SERVICE/com.apple.CommCenter: it would make SystemConfiguration call this a mobile network (IsWWAN), and then Mail asks
 * Apple's CommCenter whether data is allowed, gets no answer and does not fetch (MFNetworkController dataStatus). Without it the
 * network is an ordinary one for all apps. */
static const char *const keys[] = { "State:" SERVICE "/IPv4", "State:" SERVICE "/DNS", ("State:" SERVICE) };
enum { KEYS = sizeof keys / sizeof *keys };
static CFTypeRef store(void)
{
	static CFTypeRef session;
	if (session) return session;
	CFMutableDictionaryRef options = dictionary();
	CFStringRef key = text("UseSessionKeys"), name = text("leo-cell");
	if (options && key && name) {
		CFDictionarySetValue(options, key, kCFBooleanTrue);
		session = SCDynamicStoreCreateWithOptions(0, name, options, 0, 0);
	}
	if (name) CFRelease(name);
	if (key) CFRelease(key);
	if (options) CFRelease(options);
	return session;
}
static CFTypeRef list_of(const unsigned char (*ip)[4], int count)
{
	const void *items[2];
	int n = 0;
	for (int i = 0; i < count && n < 2; ++i) {
		char t[16];
		if (!(ip[i][0] | ip[i][1] | ip[i][2] | ip[i][3])) continue;
		(void)snprintf(t, sizeof t, "%u.%u.%u.%u", ip[i][0], ip[i][1], ip[i][2], ip[i][3]);
		if ((items[n] = text(t))) ++n;
	}
	CFTypeRef a = n ? CFArrayCreate(0, items, n, kCFTypeArrayCallBacks) : 0;
	while (n) CFRelease(items[--n]);
	return a;
}
static int publish(const struct leo_cell_state *s)
{
	CFMutableDictionaryRef all = dictionary(), ip = dictionary(), dns = dictionary(), service = dictionary();
	CFTypeRef servers = list_of(s->dns, 2);
	char t[16];
	(void)snprintf(t, sizeof t, "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2], s->ip[3]);
	put(ip, "InterfaceName", text("pdp_ip0"));
	put(ip, "Addresses", list_of(&s->ip, 1));
	put(ip, "Router", text(t));                                  /* our own address = straight into the interface */
	put(service, "PrimaryRank", text("Last"));
	if (servers) put(dns, "ServerAddresses", servers); else if (dns) { CFRelease(dns); dns = 0; }
	put(all, keys[0], ip);
	put(all, keys[1], dns);
	put(all, keys[2], service);
	int error = !all || !ip || !service || !store() || !SCDynamicStoreSetMultiple(store(), all, 0, 0);
	if (all) CFRelease(all);
	return error;
}
static void unpublish(void)
{
	const void *names[KEYS];
	int n = 0;
	for (int i = 0; i < KEYS; ++i) if ((names[n] = text(keys[i]))) ++n;
	CFTypeRef a = n ? CFArrayCreate(0, names, n, kCFTypeArrayCallBacks) : 0;
	while (n) CFRelease(names[--n]);
	if (a && store()) (void)SCDynamicStoreSetMultiple(store(), 0, a, 0);
	if (a) CFRelease(a);
}
static int op_up(const struct leo_cell_state *s)
{
	if (address(s->ip)) return -1;                                /* the interface is not there yet */
	if (publish(s)) { (void)address(0); return -1; }
	syslog(5, "leo-cell: the mobile connection is ready, %s", s->dns[0][0] ? "with DNS" : "WITHOUT DNS");
	return 0;
}
static void op_down(void)
{
	unpublish();
	(void)address(0);
	syslog(5, "leo-cell: the mobile connection is gone");
}
/* are all keys still there? */
static void op_keep(const struct leo_cell_state *s)
{
	for (int i = 0; i < KEYS; ++i) {
		if (i == 1 && !(s->dns[0][0] | s->dns[1][0])) continue;
		CFStringRef key = text(keys[i]);
		CFTypeRef v = key && store() ? SCDynamicStoreCopyValue(store(), key) : 0;
		if (key) CFRelease(key);
		if (!v) { (void)publish(s); return; }
		CFRelease(v);
	}
}

/* ---- the password ---- */
static int open_socket(void)
{
	struct local a;
	(void)memset(&a, 0, sizeof a);
	a.len = sizeof a;
	a.family = AF_UNIX_;
	(void)memcpy(a.path, LEO_CELL_SOCKET, sizeof LEO_CELL_SOCKET);
	int fd = socket(AF_UNIX_, STREAM, 0);
	if (fd < 0) return -1;
	(void)unlink(LEO_CELL_SOCKET);
	leo_u32 old = umask(0177);
	int error = bind(fd, &a, sizeof a) || chown(LEO_CELL_SOCKET, MOBILE, MOBILE) || listen(fd, 2) || fcntl(fd, 4 /* F_SETFL */, 4 /* O_NONBLOCK */);
	(void)umask(old);
	if (!error) return fd;
	(void)close(fd);
	return -1;
}
static void hear(int fd)
{
	leo_u32 uid = 0, gid = 0;
	int c = fd < 0 ? -1 : accept(fd, 0, 0);
	if (c < 0) return;
	if (!getpeereid(c, &uid, &gid) && (uid == MOBILE || !uid)) {
		char t[LEO_CELL_LOGIN_MAX];
		long n = recv(c, t, sizeof t, 0x80 /* MSG_DONTWAIT */);
		if (n == (long)sizeof t && !t[sizeof t - 1]) (void)memcpy(want.password, t, sizeof t);
		(void)memset(t, 0, sizeof t);
		__asm__ volatile("" : : "r"(t) : "memory");
	}
	(void)close(c);
}

/* ---- the counter ---- */
static struct leo_cell_used used;
static void read_used(void)
{
	static struct file f = { USED, 0, { 0, 0 }, 0 };
	int gone;
	CFTypeRef d = fresh(&f, &gone);
	if (!d) return;
	used.before = number(d, "Before");
	used.now = number(d, "Now");
	used.reset = (int)number(d, "Reset");
	CFRelease(d);
}
static void write_used(void)
{
	char t[400];
	int n = snprintf(t, sizeof t, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict><key>Before</key><integer>%lld</integer>"
		"<key>Now</key><integer>%lld</integer><key>Reset</key><integer>%d</integer></dict></plist>\n", used.before, used.now, used.reset);
	LeoFILE *f = n > 0 && n < (int)sizeof t ? fopen(USED ".leo", "wb") : 0;
	if (!f) return;
	int bad = fwrite(t, 1, (leo_size)n, f) != (leo_size)n;
	if (fclose(f) || bad || chown(USED ".leo", MOBILE, MOBILE) || chmod(USED ".leo", 0600) || rename(USED ".leo", USED)) (void)unlink(USED ".leo");
}

int main(void)
{
	static const struct leo_cell_ops ops = { op_set, op_up, op_down, op_keep };
	static struct leo_cell_brain brain;
	static struct leo_cell_state state;
	static struct leo_start_brain starter;
	static struct leo_cell_nets nets;
	if (look(&state)) return 0;                                   /* not this kernel, or not wanted */
	(void)signal(15, stop);
	(void)signal(2, stop);
	int fd = open_socket(), token = 0, said = -1, there = !notify_register_check(LEO_CELL_NOTIFY, &token);
	read_used();
	if (leo_cell_used_start(&used, (long long)state.in_kb + state.out_kb)) write_used();
	while (!stopping) {
		if (look(&state)) break;
		read_settings();
		hear(fd);
		leo_cell_step(&brain, &state, &want, wifi_connected(), &ops);
		look_nets(&nets);
		leo_start_step(&starter, &nets, &state, &begin, brain.planed == want.plane, op_nets);
		if (leo_cell_used_step(&used, (long long)state.in_kb + state.out_kb, reset, brain.configured)) write_used();
		int say = LEO_CELL_SAYS_READY | (want.password[0] ? LEO_CELL_SAYS_PASSWORD : 0) | (brain.configured ? LEO_CELL_SAYS_CONNECTED : 0) | (brain.on_wifi ? LEO_CELL_SAYS_WIFI : 0)
			| (want.plane ? LEO_CELL_SAYS_PLANE : 0);
		if (there && say != said && !notify_set_state(token, (leo_u64)say)) { said = say; (void)notify_post(LEO_CELL_NOTIFY); }
		(void)sleep(1);
	}
	if (brain.configured) op_down();
	(void)unlink(LEO_CELL_SOCKET);
	return 0;
}
