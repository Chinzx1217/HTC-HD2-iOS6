/* The switches of the settings page "HTC HD2" at the start, while the phone runs, and at its end. In place of settings.c and trial.c.
 *
 * The page (HD2Settings.bundle) writes only its preferences file, as the normal user. This looks at the file once a second and hands
 * what changed to the kernel (kern.leohd2, kern.leotest, kern.leocheck; root only). leo-save keeps the file.
 *
 * Risky switches (leo_clean.h) are remembered only through an orderly end of the phone. At a start the record is read, then written
 * as OPEN and read back, and only then anything risky is switched on. The orderly end writes CLEAN with the values in use. A start that
 * finds OPEN had a crash, a hang or a lost battery before it: then the defaults count and what the user had
 * switched on is forgotten. What the user switched off by hand stays off.
 *   Defaults: GPU and Fast Drawing on, Faster Picture off, on only if the boot arguments carry leo_show3_on=1, everything else off.
 *   After one bad end: also without Fast Drawing and Faster Picture. After two or more in a row: also without the GPU, which then stays
 *   off, also through orderly ends, until the user switches it on. An orderly end sets the count back.
 *   The record cannot be written: nothing risky goes on by itself, because the next crash could not be noticed.
 * If SpringBoard crashed in this start while a risky switch was not at its default, the end is noted as BOARD: the next start uses the
 * defaults, without counting a crash.
 * The records of older versions (GPU, test features) and their values in the page's file are not used; the records become zeros.
 *
 * Risky switches are asked as number * 16 + level. The numbers rise with every change. What the file says at the first look of a start
 * was not asked in this start and is passed over. */
#include "runtime_abi.h"
#include "leo_hd2.h"
#include "leo_test.h"
#include "leo_check.h"
#include "leo_clean.h"
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern leo_u32 notify_register_check(const char *, int *), notify_check(int, int *), notify_get_state(int, leo_u64 *);
/* save.c. -1 = no HD2SAVE.BIN, 0 = no record in it, 1 = read; set: 0 = written and read back */
extern int leo_save_clean(struct leo_clean_record *);
extern int leo_save_set_clean(const struct leo_clean_record *);
enum { AGAIN = 30, RADIO_REST = 10, ASK_MEASURE = LEO_R_END, ASKS };
enum { HARMLESS = 1 << LEO_HD2_VIB | 1 << LEO_HD2_BACK | 1 << LEO_HD2_LED };
struct asked { leo_u32 key[ASKS], harmless; leo_i64 numbers; };

static struct leo_hd2_state gl;
static struct leo_test_state test;
static struct leo_check_state check;
static struct leo_clean_record rec;
static int has_gl, has_test, has_check, recorded, unwritten, wait_, baseline;
static leo_u32 before;          /* bad ends in a row before this start */
static leo_u32 note, crashed;

/* 1 = the file is there and has changed: *out is what it says. 0 = nothing new. -1 = no file */
static int read_file(struct asked *out);

static void look(void)
{
	leo_size n = sizeof gl;
	has_gl = !sysctlbyname("kern.leohd2", &gl, &n, 0, 0) && n == sizeof gl && gl.version == LEO_HD2_VERSION;
	n = sizeof test;
	has_test = !sysctlbyname("kern.leotest", &test, &n, 0, 0) && n == sizeof test && test.version == LEO_TEST_VERSION;
	n = sizeof check;
	has_check = !sysctlbyname("kern.leocheck", &check, &n, 0, 0) && n == sizeof check && check.version == LEO_CHECK_VERSION;
}
static int set_gl(leo_u32 key, leo_u32 value)
{
	struct leo_hd2_set s = { LEO_HD2_VERSION, key, value };
	return sysctlbyname("kern.leohd2", 0, 0, &s, sizeof s);
}
static int set_check(leo_u32 key, leo_u32 value)
{
	struct leo_check_set s = { LEO_CHECK_VERSION, key, value };
	return sysctlbyname("kern.leocheck", 0, 0, &s, sizeof s);
}
static int set_test(leo_u32 key, leo_u32 value)
{
	struct leo_test_set s = { LEO_TEST_VERSION, key, value, { 0, 0, 0 }, { 0, 0, 0 } };
	if (key == LEO_T_BIAS) for (int i = 0; i < 3; ++i) { s.bias[i] = rec.bias[i]; s.dac[i] = rec.dac[i]; }
	return sysctlbyname("kern.leotest", 0, 0, &s, sizeof s);
}
static int can(leo_u32 key)
{
	if (key == LEO_R_GPU) return has_gl && (gl.have >> LEO_HD2_GPU & 1);
	if (key == LEO_R_SPEED) return has_gl && (gl.have >> LEO_HD2_SPEED & 1);
	if (key == LEO_T_PICTURE) return has_gl && (gl.have >> LEO_HD2_PICTURE & 1);
	if (key == LEO_R_TOUCH) return has_check && (check.have >> LEO_CH_TOUCH & 1);
	return has_test && (LEO_T_ALL >> key & 1) && (test.can >> key & 1);
}
static int set(leo_u32 key, leo_u32 level)
{
	if (key == LEO_R_GPU) return set_gl(LEO_HD2_GPU, level);
	if (key == LEO_R_SPEED) return set_gl(LEO_HD2_SPEED, level);
	if (key == LEO_T_PICTURE) return set_gl(LEO_HD2_PICTURE, level);
	if (key == LEO_R_TOUCH) return set_check(LEO_C_TOUCH, level);
	return set_test(key, level);
}

/* The whole word MARK in the boot arguments: "Faster Picture" means the three outputs in this kernel. A word at the end of a full buffer
 * may be cut off and does not count, so the mark has to stand in front. */
static int marked(void)
{
	static const char mark[] = "leo_show3_on=1";
	char line[257];
	leo_size n = 256, i, k;
	if (sysctlbyname("kern.bootargs", line, &n, 0, 0) || !n || n > 256) return 0;
	line[n] = 0;
	for (i = 0; line[i]; ++i) {
		if (i && line[i - 1] != ' ') continue;
		for (k = 0; mark[k] && line[i + k] == mark[k]; ++k) { }
		if (!mark[k] && (line[i + k] == ' ' || (!line[i + k] && i + k < 255))) return 1;
	}
	return 0;
}
/* the default after so many bad ends in a row */
static leo_u32 plain(leo_u32 key, leo_u32 bad, leo_u32 held)
{
	if (key == LEO_R_GPU) return bad < 2 && !held;
	if (key == LEO_R_SPEED) return !bad;
	if (key == LEO_T_PICTURE) return !bad && marked();
	return 0;
}
static leo_u32 level_of(const struct leo_clean_record *r, leo_u32 key, leo_u32 bad)
{
	return r->chosen >> key & 1 ? r->level[key] : plain(key, bad, r->held);
}

static int put(void)
{
	rec.magic = LEO_CLEAN_MAGIC;
	rec.check = leo_clean_sum(&rec);
	unwritten = !recorded || leo_save_set_clean(&rec);
	if (unwritten) wait_ = AGAIN;
	return unwritten;
}
static void tell(void)
{
	(void)set_test(LEO_T_STOPPED, leo_note_lost(note) & LEO_T_ALL);
	(void)set_test(LEO_T_TRYING, 0);
	(void)set_test(LEO_T_SEEN, rec.seen);
	(void)set_check(LEO_C_NOTE, note);
}
/* what was switched on by hand; "off" by hand is the safe direction and stays */
static void forget_choices(void)
{
	for (leo_u32 key = 1; key < LEO_R_END; ++key) if (rec.level[key]) { rec.level[key] = 0; rec.chosen &= ~(1u << key); }
}
static void nothing(void)
{
	(void)memset(&rec, 0, sizeof rec);
	rec.run = 1;
	rec.harmless = HARMLESS;
}

/* only this program was started again, not the phone: the kernel has everything. An end noted by the program before was none */
static void resume(int known)
{
	note = has_check ? check.note : 0;
	if (known <= 0) {
		nothing();
		if (has_test) rec.seen = test.seen;
		for (leo_u32 key = 1; key < LEO_R_END; ++key) {
			leo_u32 now = key == LEO_R_GPU ? gl.gpu != LEO_GL_OFF : key == LEO_R_SPEED ? gl.on >> LEO_HD2_SPEED & 1 : key == LEO_T_PICTURE ? gl.on >> LEO_HD2_PICTURE & 1
				: key == LEO_R_TOUCH ? check.touch : leo_test_level(test.level, key);
			if (!can(key) || !now || now > leo_risky_max(key)) continue;    /* off: nobody knows if by hand */
			rec.level[key] = (unsigned char)now;
			rec.chosen |= 1u << key;
		}
	}
	before = rec.run - 1;
	if (rec.end != LEO_END_OPEN || known <= 0) {
		rec.end = LEO_END_OPEN;
		(void)put();
	}
}

/* first thing of all, before the page's file is put back by leo-save: the earlier the GPU starts, the less has to be drawn again */
void leo_switches_boot(void)
{
	look();
	if (!has_gl && !has_test && !has_check) return;        /* a kernel without switches */
	int known = leo_save_clean(&rec);
	recorded = known >= 0;
	if ((has_gl && gl.note) || (has_test && test.begun) || (has_check && check.note)) { resume(known); return; }
	baseline = 1;
	if (known <= 0) nothing();
	struct leo_clean_record old = rec;
	leo_u32 old_bad = old.run - 1, why = LEO_WHY_NOTHING, lost = 0, key;
	before = known > 0 && old.end == LEO_END_OPEN ? old.run : 0;
	if (known > 0 && old.end != LEO_END_CLEAN) {
		forget_choices();
		why = old.end == LEO_END_BOARD ? LEO_WHY_BOARD : before > 1 ? LEO_WHY_CRASHES : LEO_WHY_CRASH;
	}
	if (before > 1) rec.held = 1;
	rec.level[LEO_T_USB] = 0;                              /* never by a start of the phone */
	rec.chosen &= ~(leo_u32)LEO_T_NOT_AT_START;
	rec.end = LEO_END_OPEN;
	rec.run = before < 1000 ? before + 1 : before;
	if (known > 0 && why != LEO_WHY_NOTHING)
		for (key = 1; key < LEO_R_END; ++key)
			if (key != LEO_T_USB && level_of(&old, key, old_bad) && !level_of(&rec, key, before)) lost |= 1u << key;
	if (lost) rec.told = (rec.told + 1) & 0xffffu;
	else why = LEO_WHY_NOTHING;                            /* nothing was on: nothing to say */
	leo_u32 gpu;
	int safe = !put();                                     /* the mark is gone and read back, before anything is switched on */
	if (!safe) why = LEO_WHY_NO_RECORD;
	note = leo_note_make(why, lost, rec.told);

	for (key = LEO_HD2_VIB; key <= LEO_HD2_LED; ++key)
		if (has_gl && (gl.have >> key & 1) && ((rec.harmless ^ gl.on) >> key & 1)) (void)set_gl(key, rec.harmless >> key & 1);
	if (can(LEO_R_SPEED)) (void)set(LEO_R_SPEED, safe ? level_of(&rec, LEO_R_SPEED, before) : 0);
	if (!safe) gpu = LEO_NOTE_NO_RECORD;
	else if (rec.held && !(rec.chosen >> LEO_R_GPU & 1)) gpu = LEO_NOTE_AFTER_CRASH;
	else if (!level_of(&rec, LEO_R_GPU, before)) gpu = LEO_NOTE_OFF;
	else if (gl.forced) gpu = LEO_NOTE_FORCED;
	else gpu = can(LEO_R_GPU) && !set(LEO_R_GPU, 1) ? LEO_NOTE_STARTED : LEO_NOTE_NOT_THERE;
	if (has_gl) (void)set_gl(LEO_HD2_NOTE, gpu);           /* the kernel refuses Faster Picture before this word */
	/* a feature that does not go on is no fault: the wish stays for the next start */
	for (key = 1; safe && key < LEO_R_END; ++key)
		if (key != LEO_R_GPU && key != LEO_R_SPEED && can(key) && (key != LEO_T_PICTURE || gpu == LEO_NOTE_STARTED) && level_of(&rec, key, before))
			(void)set(key, level_of(&rec, key, before));
	tell();
	(void)set_test(LEO_T_BEGUN, 1);
}

static void change(leo_u32 key, leo_u32 level, leo_i64 numbers)
{
	if (key == ASK_MEASURE) {
		(void)set_test(LEO_T_MEASURE, level != 0);
		return;
	}
	if (!can(key) || level > leo_risky_max(key)) return;
	if (key == LEO_T_BIAS && level) {
		short bias[3], dac[3];
		if (!leo_test_unpack(numbers, bias, dac)) return;
		for (int i = 0; i < 3; ++i) { rec.bias[i] = bias[i]; rec.dac[i] = dac[i]; }
	}
	rec.level[key] = (unsigned char)level;
	rec.chosen |= 1u << key;
	if (key == LEO_R_GPU) rec.held = 0;
	note &= ~(1u << (key + 3));                            /* its place in lost: the user has decided */
	if (level) (void)put();                                /* on record first; off is noted by the caller, after it is off */
	if (key == LEO_R_GPU) {
		if (level && gl.gpu) return;                   /* it draws already */
		int bad = set(key, level);
		(void)set_gl(LEO_HD2_NOTE, !level ? LEO_NOTE_OFF : bad ? LEO_NOTE_NOT_THERE : LEO_NOTE_STARTED);
		return;
	}
	if (set(key, level) && level) {
		(void)set(key, 0);
		rec.level[key] = 0;
		rec.chosen &= ~(1u << key);                    /* the kernel refused: that is not "off by hand" */
	}
}

static void follow(void)
{
	struct asked a;
	(void)memset(&a, 0, sizeof a);
	a.harmless = rec.harmless;
	a.numbers = -1;
	int got = read_file(&a);
	if (got < 0) baseline = 0;                              /* the page was never used */
	if (got <= 0) return;
	int changed = 0;
	for (leo_u32 key = LEO_HD2_VIB; key <= LEO_HD2_LED; ++key)
		if ((a.harmless ^ rec.harmless) >> key & 1) { (void)set_gl(key, a.harmless >> key & 1); changed = 1; }
	rec.harmless = a.harmless & HARMLESS;
	for (;;) {                                             /* in the order in which the user did it */
		leo_u32 next = 0;
		for (leo_u32 key = 1; key < ASKS; ++key)
			if (a.key[key] >> 4 > rec.seen && (!next || a.key[key] >> 4 < a.key[next] >> 4)) next = key;
		if (!next) break;
		rec.seen = a.key[next] >> 4;
		changed = 1;
		if (!baseline) change(next, a.key[next] & 15, a.numbers);
	}
	baseline = 0;
	if (!changed) return;
	(void)put();
	tell();
}

/* "Hardware Check": the page asks with a notification, the kernel sets the limits */
static void checks(void)
{
	static int token, ready, rest;
	int posted = 0;
	leo_u64 state = 0;
	if (rest) --rest;
	if (!has_check) return;
	if (!ready) {
		if (notify_register_check(LEO_ASK_NAME, &token)) return;
		ready = 1;
		(void)notify_check(token, &posted);            /* the first check of a new registration always says yes */
		return;
	}
	if (notify_check(token, &posted) || !posted || notify_get_state(token, &state)) return;
	leo_u32 what = (leo_u32)state & 15;
	if (what == LEO_ASK_LOOK) { (void)set_check(LEO_C_SENSORS, 3); (void)set_check(LEO_C_JACK, 1); }
	else if (what == LEO_ASK_END) { (void)set_check(LEO_C_SENSORS, 0); (void)set_check(LEO_C_LED, 0); }
	else if (what == LEO_ASK_EAR) (void)set_check(LEO_C_EAR, 1);
	else if (what == LEO_ASK_RADIO && !rest) { rest = RADIO_REST; (void)set_check(LEO_C_RADIO, 1); }
	else if (what >= LEO_ASK_LED && what <= LEO_ASK_LAST) (void)set_check(LEO_C_LED, what - LEO_ASK_LED);
}

/* once a second; last = the system is going down in good order */
void leo_switches_tick(int last)
{
	if (!rec.run) return;                                  /* nothing to switch at this start */
	if (last) {
		/* crashed: as it was a second ago. What ends now is ended by the system. */
		rec.end = LEO_END_CLEAN;
		for (leo_u32 key = 1; crashed && key < LEO_R_END; ++key)
			if (level_of(&rec, key, before) != plain(key, before, rec.held)) rec.end = LEO_END_BOARD;
		if (put()) (void)put();
		return;
	}
	look();
	if (has_check) crashed = check.board_crashes;
	if (wait_) --wait_;
	if (unwritten && recorded && !wait_) (void)put();      /* the card did not take it: again */
	follow();
	checks();
}

#ifndef LEO_SWITCHES_TEST
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
extern int lstat(const char *, Stat *);
extern CFTypeRef CFDataCreate(CFAllocatorRef, const unsigned char *, CFIndex);
extern CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef, CFTypeRef, unsigned long, CFIndex *, CFTypeRef *);
#define FILE_NAME "/private/var/mobile/Library/Preferences/org.htcleo.hd2settings.plist"
enum { FILE_MAX = 4096 };
static const char *const names[ASKS] = { 0, "Test1", "Test2", "Test3", "Test4", "Test5", "Test6", 0, "RiskGPU", "RiskSpeed", "RiskTouch", "Measure" };
static const char *const switches[LEO_HD2_NOTE] = { 0, 0, 0, "Vibration", "BackKey", "Light" };

static CFTypeRef value_of(CFTypeRef list, const char *text)
{
	CFStringRef name = CFStringCreateWithCString(0, text, LEO_CF_ASCII);
	CFTypeRef v = name ? CFDictionaryGetValue(list, name) : 0;
	if (name) CFRelease(name);
	return v;
}
static leo_i64 number_of(CFTypeRef v)
{
	leo_i64 number = -1;
	if (!v || CFGetTypeID(v) != CFNumberGetTypeID() || CFNumberIsFloatType(v) || !CFNumberGetValue(v, LEO_CF_SINT64, &number)) return -1;
	return number;
}
static int read_file(struct asked *out)
{
	static unsigned char bytes[FILE_MAX + 1];
	static Time seen_time;
	static leo_u64 seen_ino;
	static int seen;
	Stat s;
	if (lstat(FILE_NAME, &s)) return -1;
	if ((s.mode & 0170000) != 0100000 || s.size > FILE_MAX) return 0;
	if (seen && s.ino == seen_ino && s.mtime.sec == seen_time.sec && s.mtime.nsec == seen_time.nsec) return 0;
	LeoFILE *f = fopen(FILE_NAME, "rb");
	if (!f) return 0;
	leo_size n = fread(bytes, 1, sizeof bytes, f);
	(void)fclose(f);
	seen = 1;
	seen_ino = s.ino;
	seen_time = s.mtime;
	if (!n || n > FILE_MAX) return 0;
	CFTypeRef data = CFDataCreate(0, bytes, (CFIndex)n), list = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
	int ok = list && CFGetTypeID(list) == CFDictionaryGetTypeID();
	for (leo_u32 key = 1; ok && key < ASKS; ++key) {
		leo_i64 number = names[key] ? number_of(value_of(list, names[key])) : -1;
		if (number > 0 && number >> 4 && number >> 4 <= LEO_T_SEEN_MAX) out->key[key] = (leo_u32)number;
	}
	for (leo_u32 key = LEO_HD2_VIB; ok && key <= LEO_HD2_LED; ++key) {
		CFTypeRef v = value_of(list, switches[key]);
		if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) out->harmless = CFBooleanGetValue(v) ? out->harmless | 1u << key : out->harmless & ~(1u << key);
	}
	if (ok) out->numbers = number_of(value_of(list, "BiasValue"));
	if (data) CFRelease(data);
	if (list) CFRelease(list);
	return ok;
}
#endif
