/* leo-phone: calls and messages for iOS. Root, started like leo-cell; without a kernel that has kern.leocall and the boot argument leo_call
 * it ends at once with 0 and is not started again.
 * It asks the kernel (no SIM, no modem question by itself), shows the alert of an incoming call or a new message, and answers the phone
 * screen over a local socket. Apple's CommCenter is not used. It never dials, sends or answers by itself.
 * No number, name or text is ever logged. Only the recent calls are in a file, for root only. NOT FOR EMERGENCY CALLS. */
#include "leo_phone.h"
#include "runtime_abi.h"
struct local { unsigned char len, family; char path[104]; };
struct wait { int fd; short events, revents; };
struct span { int sec, usec; };
extern int rename(const char *, const char *), mkdir(const char *, unsigned short), chmod(const char *, unsigned short);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern long time(long *);
extern CFMutableDictionaryRef IOServiceNameMatching(const char *);
extern int IORegistryEntrySetCFProperties(leo_u32, CFTypeRef);
extern int unlink(const char *), chown(const char *, leo_u32, leo_u32);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int socket(int, int, int), close(int), bind(int, const void *, leo_u32), listen(int, int), accept(int, void *, leo_u32 *), setsockopt(int, int, int, const void *, leo_u32);
extern int fcntl(int, int, ...), getpeereid(int, leo_u32 *, leo_u32 *), poll(struct wait *, leo_u32, int);
extern long recv(int, void *, leo_size, int), send(int, const void *, leo_size, int);
extern leo_u32 umask(leo_u32);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex), CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
extern CFTypeID CFArrayGetTypeID(void);
extern CFIndex CFArrayGetCount(CFTypeRef);
extern CFTypeRef CFArrayGetValueAtIndex(CFTypeRef, CFIndex);
extern CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef, CFIndex, const void *, const void *);
extern void CFDictionarySetValue(CFMutableDictionaryRef, const void *, const void *);
extern CFNumberRef CFNumberCreate(CFAllocatorRef, int, const void *);
extern CFTypeRef CFURLCreateFromFileSystemRepresentation(CFAllocatorRef, const unsigned char *, CFIndex, leo_bool);
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];
extern CFBooleanRef kCFBooleanTrue;
extern CFTypeRef CFUserNotificationCreate(CFAllocatorRef, double, unsigned long, int *, CFDictionaryRef);
extern int CFUserNotificationReceiveResponse(CFTypeRef, double, unsigned long *), CFUserNotificationCancel(CFTypeRef);
extern CFStringRef kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey, kCFUserNotificationDefaultButtonTitleKey, kCFUserNotificationAlternateButtonTitleKey,
	kCFUserNotificationAlertTopMostKey, kCFUserNotificationSoundURLKey;
/* SpringBoardServices */
extern CFStringRef SBUserNotificationDontDismissOnUnlock, SBUserNotificationSoundRepeatDurationKey, SBUserNotificationDefaultResponseLaunchBundleID;
extern void SBSUndimScreen(void);

enum { MOBILE = 501, UTF8 = 0x08000100, NO_SIGPIPE = 13 };
#define SOUNDS "/System/Library/Audio/UISounds/"
#define RINGTONE "/Library/Ringtones/Old Phone.m4r"   /* Marimba is not in this image */
#define APP "com.apple.mobilephone"
#define PREFERENCES "/private/var/mobile/Library/Preferences/"
#define RECENTS_FOLDER "/private/var/mobile/Library/CallHistory"        /* one of the places that leo-save keeps over a restart */
#define RECENTS RECENTS_FOLDER "/leo-recents"
#define RING_PATTERNS "/System/Library/PrivateFrameworks/ToneLibraryNoUI.framework/TLVibrationPatterns.plist"
#define SOUND_PATTERNS "/System/Library/Frameworks/MediaToolbox.framework/SystemSoundVibrationPatterns.plist"
enum { T_CALL, T_UNKNOWN, T_HIDDEN, T_ANSWER, T_DECLINE, T_TALKING, T_OPEN, T_END, T_CLOSE, TEXTS };
static const char *const texts[4][TEXTS] = {
	{ "Incoming Call", "Unknown", "No Caller ID", "Answer", "Decline", "Call in Progress", "Open", "End Call", "Close" },
	{ "来电", "未知号码", "无主叫号码", "接听", "拒绝", "通话中", "打开", "结束通话", "关闭" },
	{ "來電", "未知號碼", "無來電號碼", "接聽", "拒絕", "通話中", "打開", "結束通話", "關閉" },
	{ "着信", "不明", "非通知", "応答", "拒否", "通話中", "開く", "通話を終了", "閉じる" } };
static int language;

static volatile int stopping;
static void stop(int number) { (void)number; stopping = 1; }
static CFStringRef text(const char *t) { return CFStringCreateWithCString(0, t, UTF8); }

/* a property list that is a dictionary, or 0 */
static CFDictionaryRef list_in(const char *path)
{
	static unsigned char bytes[131072];
	LeoFILE *f = fopen(path, "rb");
	if (!f) return 0;
	const leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	CFTypeRef data = n && n < sizeof bytes ? CFDataCreate(0, bytes, (CFIndex)n) : 0, all = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	(void)memset(bytes, 0, sizeof bytes);
	if (all && CFGetTypeID(all) != CFDictionaryGetTypeID()) { CFRelease(all); all = 0; }
	return all;
}
static CFTypeRef value(CFTypeRef d, const char *name)
{
	CFStringRef key = d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? text(name) : 0;
	CFTypeRef v = key ? CFDictionaryGetValue(d, key) : 0;
	if (key) CFRelease(key);
	return v;
}
/* the first language of iOS; anything else than the four is English */
static void read_language(void)
{
	char t[16] = "";
	CFDictionaryRef all = list_in(PREFERENCES ".GlobalPreferences.plist");
	CFTypeRef list = value(all, "AppleLanguages");
	if (list && CFGetTypeID(list) == CFArrayGetTypeID() && CFArrayGetCount(list) > 0) {
		CFTypeRef v = CFArrayGetValueAtIndex(list, 0);
		if (CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString(v, t, sizeof t, UTF8)) t[0] = 0;
	}
	language = t[0] == 'j' && t[1] == 'a' ? 3 : t[0] == 'z' && t[1] == 'h' ? (t[2] && t[3] == 'H' && t[6] == 't' ? 2 : 1) : 0;   /* zh-Hant */
	if (all) CFRelease(all);
}

/* ---- the motor: iOS's own patterns, read from iOS's files, given to our driver (IOS6LeoAlerts.cpp) in the form iOS gives them. The driver
 * stops by itself after 5 minutes or when this program ends. Without leo_vib=1 it has no motor and nothing moves. ---- */
static int moves;
static leo_u32 motor(void)
{
	static leo_u32 service;
	if (!service) { CFMutableDictionaryRef m = IOServiceNameMatching("vibrator"); service = m ? IOServiceGetMatchingService(0, m) : 0; }
	return service;
}
static void still(void)
{
	static const int zero = 0;
	if (!moves) return;
	moves = 0;
	CFNumberRef n = CFNumberCreate(0, 3, &zero);
	if (n) { (void)IORegistryEntrySetCFProperties(motor(), n); CFRelease(n); }
}
static void vibrate(const char *file, const char *name, int repeat)
{
	if (!motor() || (moves && !repeat)) return;                     /* a message does not end the ringing */
	CFDictionaryRef choice = list_in(PREFERENCES "com.apple.springboard.plist");
	CFTypeRef v = value(choice, "ring-vibrate");                    /* Settings, Sounds, Vibrate on Ring */
	const int off = v && CFGetTypeID(v) == CFBooleanGetTypeID() && !CFBooleanGetValue(v);
	if (choice) CFRelease(choice);
	CFDictionaryRef all = off ? 0 : list_in(file);
	CFTypeRef pattern = value(value(all, name), "VibePattern");
	CFMutableDictionaryRef d = pattern && CFGetTypeID(pattern) == CFArrayGetTypeID() ? CFDictionaryCreateMutable(0, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks) : 0;
	CFStringRef key = d ? text("hertz_millisecs") : 0, again = d ? text("repeat") : 0;
	if (key && again) {
		CFDictionarySetValue(d, key, pattern);
		if (repeat) CFDictionarySetValue(d, again, kCFBooleanTrue);
		if (!IORegistryEntrySetCFProperties(motor(), d)) moves = repeat;
	}
	if (again) CFRelease(again);
	if (key) CFRelease(key);
	if (d) CFRelease(d);
	if (all) CFRelease(all);
}

/* ---- recent calls ---- */
static struct leo_phone phone;
static long long op_clock(void) { return time(0); }
static void op_keep(const struct leo_phone_recents *r)
{
	const leo_size n = (leo_size)((const char *)(r->list + r->count) - (const char *)r);
	if (!mkdir(RECENTS_FOLDER, 0755)) (void)chown(RECENTS_FOLDER, MOBILE, MOBILE);
	const leo_u32 old = umask(0177);
	LeoFILE *f = fopen(RECENTS ".leo", "wb");                       /* .leo: never in a save */
	(void)umask(old);
	if (!f) return;
	int bad = chmod(RECENTS ".leo", 0600) || fwrite(r, 1, n, f) != n;
	bad |= fclose(f);
	if (bad || rename(RECENTS ".leo", RECENTS)) (void)unlink(RECENTS ".leo");
}
static void read_recents(void)
{
	static struct leo_phone_recents r;
	LeoFILE *f = fopen(RECENTS, "rb");
	if (!f) return;
	const leo_size n = fread(&r, 1, sizeof r, f);
	(void)fclose(f);
	if (leo_phone_recents_load(&phone, &r, (unsigned)n)) syslog(4, "leo-phone: the list of recent calls is damaged, a new one begins");
	(void)memset(&r, 0, sizeof r);
}

/* ---- alerts. SpringBoard shows them above everything, also when locked ---- */
static CFTypeRef call_alert, mail_alert;
static void add(CFMutableDictionaryRef d, CFStringRef key, CFTypeRef v) { if (d && v) CFDictionarySetValue(d, key, v); if (v) CFRelease(v); }
static CFTypeRef show(const char *head, const char *body, const char *first, const char *second, const char *sound, int seconds)
{
	int error = 0;
	CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks);
	if (!d) return 0;
	add(d, kCFUserNotificationAlertHeaderKey, text(head));
	add(d, kCFUserNotificationAlertMessageKey, text(body));
	add(d, kCFUserNotificationDefaultButtonTitleKey, text(first));
	if (second) add(d, kCFUserNotificationAlternateButtonTitleKey, text(second));
	if (second) add(d, SBUserNotificationDefaultResponseLaunchBundleID, text(APP));
	CFDictionarySetValue(d, kCFUserNotificationAlertTopMostKey, kCFBooleanTrue);
	CFDictionarySetValue(d, SBUserNotificationDontDismissOnUnlock, kCFBooleanTrue);
	if (sound) {
		leo_size n = 0;
		while (sound[n]) ++n;
		add(d, kCFUserNotificationSoundURLKey, CFURLCreateFromFileSystemRepresentation(0, (const unsigned char *)sound, (CFIndex)n, 0));
		if (seconds) add(d, SBUserNotificationSoundRepeatDurationKey, CFNumberCreate(0, 3 /* SInt32 */, &seconds));
	}
	CFTypeRef a = CFUserNotificationCreate(0, 0, 3 /* plain, no icon */, &error, d);
	CFRelease(d);
	if (a && error) { CFRelease(a); a = 0; }
	if (!a) syslog(4, "leo-phone: an alert could not be shown, error %d", error);
	return a;
}
static void take_back(CFTypeRef *a) { if (*a) { (void)CFUserNotificationCancel(*a); CFRelease(*a); *a = 0; } }
/* -1 nothing yet, else 0 the first button, 1 the second, 3 it went away */
static int pressed(CFTypeRef *a)
{
	unsigned long flags = 3;
	if (!*a || CFUserNotificationReceiveResponse(*a, 0.01, &flags)) return -1;
	CFRelease(*a);
	*a = 0;
	return (int)(flags & 3);
}
static int op_set(const struct leo_call_set *s) { return sysctlbyname("kern.leocall", 0, 0, (void *)s, sizeof *s); }
static void op_ring(const char *number, int hidden)
{
	take_back(&call_alert);
	read_language();
	const char *const *t = texts[language];
	call_alert = show(hidden ? t[T_HIDDEN] : number[0] ? number : t[T_UNKNOWN], t[T_CALL], t[T_ANSWER], t[T_DECLINE], RINGTONE, 120);
	SBSUndimScreen();
	vibrate(RING_PATTERNS, "Alert", 1);
	syslog(5, "leo-phone: a call comes in");
}
static void op_talk(const char *number)
{
	const char *const *t = texts[language];
	take_back(&call_alert);
	call_alert = show(t[T_TALKING], number[0] ? number : t[T_UNKNOWN], t[T_OPEN], t[T_END], 0, 0);
}
static void op_no_alert(void) { still(); take_back(&call_alert); }
static void op_tell(const struct leo_phone_message *m)
{
	take_back(&mail_alert);
	read_language();
	mail_alert = show(m->who[0] ? m->who : texts[language][T_UNKNOWN], m->text, texts[language][T_CLOSE], 0, SOUNDS "sms-received1.caf", 0);
	vibrate(SOUND_PATTERNS, "SMSReceived", 0);                      /* before the screen is lit: the notification light looks at that */
	SBSUndimScreen();
	syslog(5, "leo-phone: a message came");
}
static const struct leo_phone_ops ops = { op_set, op_ring, op_talk, op_no_alert, op_tell, op_clock, op_keep };

/* ---- the kernel, the screen ---- */
static struct leo_call_state state;
static int look(void)
{
	leo_size n = sizeof state;
	return sysctlbyname("kern.leocall", &state, &n, 0, 0) || n != sizeof state || state.version != LEO_CALL_VERSION || !state.have;
}
static unsigned seconds(void)
{
	static LeoTimebase b;
	if (!b.denom && (mach_timebase_info(&b) || !b.denom)) { b.numer = b.denom = 1; }
	/* no 64-bit division by a variable: 1e9 * denom / numer ticks are a second */
	static leo_u64 last, rest;
	static unsigned s = 1;
	const leo_u64 t = mach_absolute_time();
	if (last) rest += (t - last) * b.numer;
	last = t;
	while (rest >= 1000000000ULL * b.denom) { rest -= 1000000000ULL * b.denom; ++s; }
	return s;
}
static int open_socket(void)
{
	struct local a;
	(void)memset(&a, 0, sizeof a);
	a.len = sizeof a;
	a.family = 1;
	(void)memcpy(a.path, LEO_PHONE_SOCKET, sizeof LEO_PHONE_SOCKET);
	int fd = socket(1, 1, 0);
	if (fd < 0) return -1;
	(void)unlink(LEO_PHONE_SOCKET);
	const leo_u32 old = umask(0177);
	const int error = bind(fd, &a, sizeof a) || chown(LEO_PHONE_SOCKET, MOBILE, MOBILE) || listen(fd, 4) || fcntl(fd, 4 /* F_SETFL */, 4 /* O_NONBLOCK */);
	(void)umask(old);
	if (!error) return fd;
	(void)close(fd);
	return -1;
}
static int all(int c, void *p, leo_size n, int out)
{
	char *b = p;
	while (n) {
		const long k = out ? send(c, b, n, 0) : recv(c, b, n, 0);
		if (k <= 0) return -1;
		b += k;
		n -= (leo_size)k;
	}
	return 0;
}
static void hear(int fd)
{
	static struct leo_phone_ask ask;
	static struct leo_phone_say say;
	static const struct span second = { 1, 0 };
	leo_u32 uid = ~0U, gid = 0;
	const int c = accept(fd, 0, 0);
	if (c < 0) return;
	(void)fcntl(c, 4, 0);                                          /* waits, but not longer than a second */
	(void)setsockopt(c, 0xffff, 0x1005, &second, sizeof second);
	(void)setsockopt(c, 0xffff, 0x1006, &second, sizeof second);
	if (!getpeereid(c, &uid, &gid) && (uid == MOBILE || !uid) && !all(c, &ask, sizeof ask, 0)) {
		say.version = LEO_PHONE_VERSION;
		say.result = leo_phone_order(&phone, &ask, seconds(), &ops);
		if (ask.what != LEO_PHONE_LOOK && ask.what != LEO_PHONE_LIST && ask.what != LEO_PHONE_RECENTS) (void)look();
		say.count = phone.count;
		say.change = phone.change;
		say.recents = phone.recents.count;
		say.recents_change = phone.recents_change;
		say.call = state;
		say.call.sms_serial = 0;
		(void)memset(&say.call.sms, 0, sizeof say.call.sms);
		if (!all(c, &say, sizeof say, 1)) {
			if (ask.what == LEO_PHONE_LIST) (void)all(c, phone.list, phone.count * sizeof phone.list[0], 1);
			if (ask.what == LEO_PHONE_RECENTS) (void)all(c, phone.recents.list, phone.recents.count * sizeof phone.recents.list[0], 1);
		}
	}
	(void)memset(&ask, 0, sizeof ask);
	(void)close(c);
}
int main(void)
{
	if (look()) return 0;                                          /* not this kernel, or not wanted */
	(void)signal(15, stop);
	(void)signal(2, stop);
	(void)signal(NO_SIGPIPE, (LeoSignalHandler)1);
	const int fd = open_socket();
	read_language();
	read_recents();
	syslog(5, "leo-phone: ready. Do not rely on this phone for emergency calls.");
	while (!stopping) {
		for (int n = 0; n < 64; ++n) { if (look()) goto end; if (!leo_phone_step(&phone, &state, seconds(), &ops)) break; }
		int b = pressed(&call_alert), busy = phone.alert || state.send == LEO_SMS_SEND_NOW;
		if (b >= 0) { still(); leo_phone_button(&phone, b == 0 ? 1 : b == 1 ? 0 : -1, seconds(), &ops); }
		(void)pressed(&mail_alert);
		for (int i = 0; i < LEO_CALL_MAX; ++i) busy |= state.call[i].state != LEO_CALL_NONE;
		struct wait w = { fd, 1 /* POLLIN */, 0 };
		if (fd < 0) (void)sleep(1); else if (poll(&w, 1, busy ? 250 : 1000) > 0) hear(fd);
	}
end:
	still();
	take_back(&call_alert);
	take_back(&mail_alert);
	(void)unlink(LEO_PHONE_SOCKET);
	return 0;
}
