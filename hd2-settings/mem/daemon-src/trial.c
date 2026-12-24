/* The test features of the settings page "HTC HD2" (sysctl kern.leotest), all off by default.
 *
 * Each feature has its own "trying" bit in sector 0 of HD2SAVE.BIN. It is written before the feature is switched on, by
 * hand or at a start of the phone, and taken away after RAN_WELL seconds, by an orderly power-off or when the feature is
 * switched off. A bit that is still there at the next start means that the phone crashed or hung (or lost its power).
 * Then ONE feature goes off and stays off until the user switches it on again: of those being tried the one changed last.
 * The others are tried again; if the phone crashes again, the next one goes.
 *
 * Standby saving does its work only while the screen is off, so only those seconds count for it. The USB switch is never
 * switched on by a start of the phone (LEO_T_NOT_AT_START).
 *
 * "Faster picture" belongs to the GPU switch and is set through kern.leohd2. The kernel refuses it in a start without the GPU:
 * at a start of the phone that is no fault, the wish stays for the next one.
 *
 * The page writes "Test1".."Test6" and "Measure" = number * 16 + level. The numbers rise with every change; what was
 * carried out is on record, so an old file that comes back never switches anything on again. Without a record (no
 * HD2SAVE.BIN) a feature works until the next start, which begins with everything off. */
#include "runtime_abi.h"
#include "leo_test.h"
#include "leo_hd2.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int lstat(const char *, Stat *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
/* save.c. -1 = no HD2SAVE.BIN, 0 = no record in it, 1 = read; set: 0 = written and read back */
extern int leo_save_trial(struct leo_test_record *);
extern int leo_save_set_trial(const struct leo_test_record *);
#define FILE_NAME "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
enum { RAN_WELL = 600, AGAIN = 30, FILE_MAX = 4096, ASK_MEASURE = LEO_T_END };

static const char *const names[ASK_MEASURE + 1] = { 0, "Test1", "Test2", "Test3", "Test4", "Test5", "Test6", "Measure" };
static struct leo_test_state now;
static struct leo_test_record rec;
static int live, recorded, unwritten, wait_, baseline, seen;
static leo_u32 good[LEO_T_END];
static Time seen_time;
static leo_u64 seen_ino;

static int look(void)
{
	leo_size n = sizeof now;
	struct leo_hd2_state gl;
	if (sysctlbyname("kern.leotest", &now, &n, 0, 0) || n != sizeof now || now.version != LEO_TEST_VERSION) return 1;
	n = sizeof gl;
	if (!sysctlbyname("kern.leohd2", &gl, &n, 0, 0) && n == sizeof gl && gl.version == LEO_HD2_VERSION && (gl.have >> LEO_HD2_PICTURE & 1)) {
		now.can |= 1u << LEO_T_PICTURE;
		now.level = leo_test_with(now.level, LEO_T_PICTURE, gl.on >> LEO_HD2_PICTURE & 1);
	}
	return 0;
}
static int set(leo_u32 key, leo_u32 value)
{
	struct leo_test_set s = { LEO_TEST_VERSION, key, value, { 0, 0, 0 }, { 0, 0, 0 } };
	if (key == LEO_T_PICTURE) {
		struct leo_hd2_set gl = { LEO_HD2_VERSION, LEO_HD2_PICTURE, value };
		return sysctlbyname("kern.leohd2", 0, 0, &gl, sizeof gl);
	}
	if (key == LEO_T_BIAS) for (int i = 0; i < 3; ++i) { s.bias[i] = rec.bias[i]; s.dac[i] = rec.dac[i]; }
	return sysctlbyname("kern.leotest", 0, 0, &s, sizeof s);
}
static int put(void)
{
	rec.magic = LEO_TEST_MAGIC;
	rec.check = leo_test_sum(&rec);
	unwritten = !recorded || leo_save_set_trial(&rec);
	return unwritten;
}
static void tell(void)
{
	(void)set(LEO_T_STOPPED, rec.stopped);
	(void)set(LEO_T_TRYING, rec.trying);
	(void)set(LEO_T_SEEN, rec.seen);
}
/* changed last = lowest place */
static void newest(leo_u32 key)
{
	leo_u32 out = key, at = 4;
	for (leo_u32 o = rec.order; o; o >>= 4) if ((o & 15) != key && (o & 15) && at < 24) { out |= (o & 15) << at; at += 4; }
	rec.order = out;
}
static void nothing(void)
{
	(void)memset(&rec, 0, sizeof rec);
	baseline = 1;                                          /* what the file says now was not asked in this start */
}

/* before the page's file is put back by leo-save */
void leo_trial_boot(void)
{
	if (look()) return;                                    /* a kernel without test features */
	live = 1;
	int known = leo_save_trial(&rec);
	recorded = known >= 0;
	if (known <= 0) nothing();
	if (now.begun) {                                       /* only this program was started again, not the phone */
		if (known <= 0) {
			rec.level = now.level & LEO_T_LEVELS; rec.trying = now.trying; rec.stopped = now.stopped; rec.seen = now.seen;
			baseline = 0;
		}
		return;
	}
	leo_u32 before = rec.level, tried = rec.trying, on = 0;
	if (rec.trying) {                                      /* the last start ended in a crash */
		leo_u32 key = 0;
		for (leo_u32 o = rec.order; o && !key; o >>= 4) if (rec.trying >> (o & 15) & 1) key = o & 15;
		for (leo_u32 k = LEO_T_END - 1; k && !key; --k) if (rec.trying >> k & 1) key = k;
		rec.level = leo_test_with(rec.level, key, 0);
		rec.stopped |= 1u << key;
	}
	for (leo_u32 key = 1; key < LEO_T_END; ++key) {
		if (LEO_T_NOT_AT_START >> key & 1) rec.level = leo_test_with(rec.level, key, 0);
		if (leo_test_level(rec.level, key) && (now.can >> key & 1)) on |= 1u << key;
	}
	rec.trying = on;
	if ((on || tried || before != rec.level) && put()) {   /* it cannot be noted: nothing goes on by itself */
		leo_u32 stopped = rec.stopped, last = rec.seen;
		on = 0;
		nothing();
		rec.stopped = stopped;
		rec.seen = last;
		baseline = !last;
	}
	for (leo_u32 key = 1; key < LEO_T_END; ++key) if ((on >> key & 1) && set(key, leo_test_level(rec.level, key))) rec.trying &= ~(1u << key);
	if (rec.trying != on) (void)put();
	tell();
	(void)set(LEO_T_BEGUN, 1);
}

static void change(leo_u32 key, leo_u32 level, leo_i64 numbers)
{
	leo_u32 bit = 1u << key;
	if (key == ASK_MEASURE) {
		(void)set(LEO_T_MEASURE, level != 0);
		return;
	}
	if (!(now.can & bit) || level > leo_test_max(key)) return;
	if (key == LEO_T_BIAS && level) {
		short bias[3], dac[3];
		if (!leo_test_unpack(numbers, bias, dac)) return;
		for (int i = 0; i < 3; ++i) { rec.bias[i] = bias[i]; rec.dac[i] = dac[i]; }
	}
	rec.level = leo_test_with(rec.level, key, level);
	rec.stopped &= ~bit;
	newest(key);
	good[key] = 0;
	if (!level) {                                          /* off first, then the note */
		(void)set(key, 0);
		rec.trying &= ~bit;
		return;
	}
	rec.trying |= bit;
	(void)put();                                           /* the note first; without HD2SAVE.BIN for this start only */
	if (set(key, level)) {
		(void)set(key, 0);
		rec.level = leo_test_with(rec.level, key, 0);
		rec.trying &= ~bit;
	}
}

/* asked[key] = number * 16 + level, 0 = not in the file */
static int read_file(leo_u32 *asked, leo_i64 *numbers)
{
	static unsigned char bytes[FILE_MAX + 1];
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
		for (leo_u32 key = 1; key <= ASK_MEASURE + 1; ++key) {
			CFStringRef name = CFStringCreateWithCString(0, key <= ASK_MEASURE ? names[key] : "BiasValue", LEO_CF_ASCII);
			CFTypeRef v = name ? CFDictionaryGetValue(list, name) : 0;
			leo_i64 number = 0;
			if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v) && CFNumberGetValue(v, LEO_CF_SINT64, &number)) {
				if (key > ASK_MEASURE) *numbers = number;
				else if (number > 0 && number >> 4 && number >> 4 <= LEO_T_SEEN_MAX) asked[key] = (leo_u32)number;
			}
			if (name) CFRelease(name);
		}
	}
	if (list) CFRelease(list);
	return ok;
}

static void follow(void)
{
	Stat s;
	leo_u32 asked[ASK_MEASURE + 1] = { 0 }, from = rec.seen;
	leo_i64 numbers = -1;
	if (lstat(FILE_NAME, &s)) { baseline = 0; return; }     /* the page was never used */
	if ((s.mode & 0170000) != 0100000 || s.size > FILE_MAX) return;
	if (seen && s.ino == seen_ino && s.mtime.sec == seen_time.sec && s.mtime.nsec == seen_time.nsec) return;
	seen = 1;
	seen_ino = s.ino;
	seen_time = s.mtime;
	if (!read_file(asked, &numbers)) return;
	for (;;) {                                             /* in the order in which the user did it */
		leo_u32 next = 0;
		for (leo_u32 key = 1; key <= ASK_MEASURE; ++key)
			if (asked[key] >> 4 > rec.seen && (!next || asked[key] >> 4 < asked[next] >> 4)) next = key;
		if (!next) break;
		rec.seen = asked[next] >> 4;
		if (!baseline) change(next, asked[next] & 15, numbers);
	}
	baseline = 0;
	if (rec.seen == from) return;
	(void)put();
	tell();
}

/* once a second; last = the system is going down in good order */
void leo_trial_tick(int last)
{
	if (!live || look()) return;
	leo_u32 was = rec.trying;
	if (last) rec.trying = 0;
	for (leo_u32 key = 1; key < LEO_T_END; ++key)
		if ((rec.trying >> key & 1) && (key != LEO_T_STANDBY || now.dark) && ++good[key] >= RAN_WELL) rec.trying &= ~(1u << key);
	if (wait_) --wait_;
	if (was != rec.trying || (unwritten && recorded && (last || !wait_))) {
		if (put()) wait_ = AGAIN;                      /* the card did not take it: later */
		(void)set(LEO_T_TRYING, rec.trying);
	}
	if (!last) follow();
}
