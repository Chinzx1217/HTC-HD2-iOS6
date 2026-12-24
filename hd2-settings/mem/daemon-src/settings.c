/* The switches of the settings page "HTC HD2", and the GPU at start.
 *
 * The page (HD2Settings.bundle) writes only its preferences file, as the normal user. This looks at the file once a
 * second and hands what changed to the kernel (sysctl kern.leohd2, root only). The file is kept by leo-save.
 *
 * The GPU draws at every start. The guard: before the GPU is started, "trying" is written into sector 0 of
 * HD2SAVE.BIN, and "fine" after it ran well for RAN_WELL seconds, after an orderly power-off, and when the picture went
 * back to Apple's renderer while the phone kept running. "trying" that is still there at the next start means that the
 * phone crashed or hung: that one start is without the GPU, the one after it uses it again. A power cut during the
 * first RAN_WELL seconds looks the same and costs the same. No record can be written: no GPU by itself.
 */
#include "runtime_abi.h"
#include "leo_hd2.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int lstat(const char *, Stat *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
/* save.c. -1 = no HD2SAVE.BIN, 0 = it has no record, 1 = read; set: 0 = written and read back */
extern int leo_save_record(struct leo_hd2_record *);
extern int leo_save_set_record(leo_u32 want, leo_u32 state);
#define FILE_NAME "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
enum { RAN_WELL = 180, AGAIN = 30, FILE_MAX = 4096 };

static const char *const names[LEO_HD2_NOTE] = { 0, "GPU", "Speed", "Vibration", "BackKey", "Light" };
static leo_u32 want = LEO_HD2_ALL, asked;
static int live, trying, good, wait_, seen, first = 1;
static Time seen_time;
static leo_u64 seen_ino;
static struct leo_hd2_state now;

static int look(void)
{
	leo_size n = sizeof now;
	return sysctlbyname("kern.leohd2", &now, &n, 0, 0) || n != sizeof now || now.version != LEO_HD2_VERSION;
}
static int set(leo_u32 key, leo_u32 value)
{
	struct leo_hd2_set s = { LEO_HD2_VERSION, key, value };
	return sysctlbyname("kern.leohd2", 0, 0, &s, sizeof s);
}
static int wanted(leo_u32 key) { return (want >> key & 1) != 0; }

/* a start of the GPU that is on record before it happens. by_hand: also without HD2SAVE.BIN, for this start of the phone only */
static leo_u32 start(int by_hand)
{
	int recorded = !leo_save_set_record(want, LEO_RECORD_TRYING);
	if (!recorded && !by_hand) return LEO_NOTE_NO_RECORD;
	if (set(LEO_HD2_GPU, 1)) {
		if (recorded) (void)leo_save_set_record(want, LEO_RECORD_FINE);
		return LEO_NOTE_NOT_THERE;
	}
	trying = recorded;
	good = wait_ = 0;
	return LEO_NOTE_STARTED;
}

/* first thing of all: the earlier the GPU starts, the less has to be drawn again */
void leo_settings_boot(void)
{
	struct leo_hd2_record r;
	if (look()) return;                                    /* a kernel without the switches */
	live = 1;
	int known = leo_save_record(&r);
	if (known > 0) want = r.want;
	leo_u32 state = known > 0 ? r.state : LEO_RECORD_FINE, note;
	for (leo_u32 key = LEO_HD2_SPEED; key < LEO_HD2_NOTE; ++key)
		if ((now.have >> key & 1) && wanted(key) != (int)(now.on >> key & 1)) (void)set(key, (leo_u32)wanted(key));
	if (now.note) {                                        /* only this program was started again, not the phone */
		trying = state == LEO_RECORD_TRYING;
		return;
	}
	if (!wanted(LEO_HD2_GPU)) note = LEO_NOTE_OFF;
	else if (now.forced) note = LEO_NOTE_FORCED;
	else if (!(now.have >> LEO_HD2_GPU & 1)) note = LEO_NOTE_NOT_THERE;
	else if (known < 0) note = LEO_NOTE_NO_RECORD;
	else if (state == LEO_RECORD_TRYING) {
		note = LEO_NOTE_AFTER_CRASH;
		(void)leo_save_set_record(want, LEO_RECORD_SKIPPED);
	} else note = start(0);
	/* this start is without the GPU anyway: that is the one after a crash */
	if (state == LEO_RECORD_TRYING && note != LEO_NOTE_AFTER_CRASH && note != LEO_NOTE_STARTED) (void)leo_save_set_record(want, LEO_RECORD_FINE);
	(void)set(LEO_HD2_NOTE, note);
}

/* the page's file: want as it says; a switch that is not in it stays. 0 = not readable */
static int read_file(leo_u32 *out, leo_u32 *ask)
{
	static unsigned char bytes[FILE_MAX + 1];
	leo_u32 w = want;
	int ok = 0;
	LeoFILE *f = fopen(FILE_NAME, "rb");
	if (!f) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	if (!n || n > FILE_MAX) return 0;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	if (data) CFRelease(data);
	if (list && CFGetTypeID(list) == CFDictionaryGetTypeID()) {
		ok = 1;
		for (leo_u32 key = 1; key <= LEO_HD2_NOTE; ++key) {
			CFStringRef name = CFStringCreateWithCString(0, key < LEO_HD2_NOTE ? names[key] : "Asked", LEO_CF_ASCII);
			CFTypeRef v = name ? CFDictionaryGetValue(list, name) : 0;
			leo_i64 number = 0;
			if (v && key < LEO_HD2_NOTE && CFGetTypeID(v) == CFBooleanGetTypeID()) w = CFBooleanGetValue(v) ? w | 1U << key : w & ~(1U << key);
			if (v && key == LEO_HD2_NOTE && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v) && CFNumberGetValue(v, LEO_CF_SINT64, &number)) *ask = (leo_u32)number;
			if (name) CFRelease(name);
		}
	}
	if (list) CFRelease(list);
	*out = w & LEO_HD2_ALL;
	return ok;
}

static void follow(void)
{
	Stat s;
	leo_u32 new_want = want, ask = asked;
	if (lstat(FILE_NAME, &s)) { first = 0; return; }        /* the page was never used */
	if ((s.mode & 0170000) != 0100000 || s.size > FILE_MAX) return;
	if (seen && s.ino == seen_ino && s.mtime.sec == seen_time.sec && s.mtime.nsec == seen_time.nsec) return;
	seen = 1;
	seen_ino = s.ino;
	seen_time = s.mtime;
	if (!read_file(&new_want, &ask)) return;
	leo_u32 changed = new_want ^ want;
	int again = !first && ask != asked && (new_want >> LEO_HD2_GPU & 1);  /* switched on by hand, perhaps after it went back */
	first = 0;
	asked = ask;
	if (!changed && !again) return;
	want = new_want;
	for (leo_u32 key = LEO_HD2_SPEED; key < LEO_HD2_NOTE; ++key)
		if (changed >> key & 1) (void)set(key, (leo_u32)wanted(key));
	if (wanted(LEO_HD2_GPU) && ((changed >> LEO_HD2_GPU & 1) || again) && !now.gpu && (now.have >> LEO_HD2_GPU & 1)) {
		(void)set(LEO_HD2_NOTE, start(1));
		return;
	}
	if ((changed >> LEO_HD2_GPU & 1) && !wanted(LEO_HD2_GPU)) {
		(void)set(LEO_HD2_GPU, 0);
		(void)set(LEO_HD2_NOTE, LEO_NOTE_OFF);
		trying = 0;
	}
	(void)leo_save_set_record(want, trying ? LEO_RECORD_TRYING : LEO_RECORD_FINE);
}

/* once a second; last = the system is going down in good order */
void leo_settings_tick(int last)
{
	if (!live || look()) return;
	if (trying) {
		if (now.gpu == LEO_GL_GOOD) ++good;
		if (wait_) --wait_;
		if (last || (!wait_ && (!now.gpu || good >= RAN_WELL))) {
			if (leo_save_set_record(want, LEO_RECORD_FINE)) wait_ = AGAIN;   /* the card did not take it: later */
			else trying = 0;
		}
	}
	if (!last) follow();
}
