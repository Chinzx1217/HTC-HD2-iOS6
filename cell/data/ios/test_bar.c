/* PC test of the patched statusbar.c with the model of the modem side. The phone's functions are small fakes. */
#include <stdlib.h>
#include "modem_model.h"
typedef unsigned u32;
extern int new_tick(void);
int fail_post, posts;
unsigned char last[0x7c8];
static int fails, state = 0, rssi = -50, has_plist, plane;
static unsigned long long says, ready;
static int full, name = -1;                                         /* BarName: -1 = not there */
static char language[16];
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

/* ---- fakes ---- */
enum { DICT = 1, STRING, NUMBER, ARRAY, BOOLEAN };
struct obj { int kind, n; char t[24]; };
static struct obj dict = { DICT, 0, "" }, plist = { DICT, 1, "" }, langs = { ARRAY, 0, "" }, lang = { STRING, 0, "" }, flag = { BOOLEAN, 0, "" }, num[5];
static int smooth = -1, refuse, writes;                             /* "Smooth" in the file */
static unsigned hd2[12] = { 1 };                                   /* struct leo_hd2_state: version have on note … */
u32 bootstrap_port, mach_task_self_;
int bootstrap_look_up(u32 a, const char *b, u32 *p) { (void)a; (void)b; *p = 7; return 0; }
int mach_port_deallocate(u32 a, u32 b) { (void)a; (void)b; return 0; }
void *IOServiceMatching(const char *n) { (void)n; return &dict; }
u32 IOServiceGetMatchingService(u32 a, const void *b) { (void)a; (void)b; return 1; }
const void *IORegistryEntryCreateCFProperty(u32 a, const void *b, const void *c, u32 d) { (void)a; (void)b; (void)c; (void)d; return &dict; }
int IOObjectRelease(u32 a) { (void)a; return 0; }
unsigned long CFGetTypeID(const void *o) { return ((const struct obj *)o)->kind; }
unsigned long CFDictionaryGetTypeID(void) { return DICT; }
unsigned long CFStringGetTypeID(void) { return STRING; }
unsigned long CFNumberGetTypeID(void) { return NUMBER; }
unsigned long CFArrayGetTypeID(void) { return ARRAY; }
unsigned long CFBooleanGetTypeID(void) { return BOOLEAN; }
unsigned char CFBooleanGetValue(const void *b) { (void)b; return plane != 0; }
long CFArrayGetCount(const void *a) { (void)a; return language[0] != 0; }
const void *CFArrayGetValueAtIndex(const void *a, long i) { (void)a; (void)i; return &lang; }
const void *CFStringCreateWithCString(const void *a, const char *t, u32 e) { (void)a; (void)e; struct obj *o = calloc(1, sizeof *o); o->kind = STRING; strcpy(o->t, t); return o; }
unsigned char CFStringGetCString(const void *s, char *out, long n, u32 e) { (void)s; (void)e; if ((long)strlen(language) >= n) return 0; strcpy(out, language); return 1; }
const void *CFDictionaryGetValue(const void *d, const void *k)
{
	const char *t = ((const struct obj *)k)->t;
	num[0].kind = num[1].kind = num[2].kind = NUMBER; num[0].n = state; num[1].n = rssi; num[2].n = full; num[3].kind = NUMBER; num[3].n = name; num[4].kind = NUMBER; num[4].n = smooth;
	if (((const struct obj *)d)->n) return !strcmp(t, "BarFull") ? (const void *)&num[2] : !strcmp(t, "Smooth") ? smooth < 0 ? 0 : (const void *)&num[4] : !strcmp(t, "BarName") ? name < 0 ? 0 : (const void *)&num[3] : !strcmp(t, "AppleLanguages") ? &langs : !strcmp(t, "AirplaneMode") ? &flag : 0;
	return !strcmp(t, "State") ? &num[0] : !strcmp(t, "RSSI") ? &num[1] : 0;
}
unsigned char CFNumberIsFloatType(const void *n) { (void)n; return 0; }
unsigned char CFNumberGetValue(const void *n, int t, void *out) { (void)t; *(long long *)out = ((const struct obj *)n)->n; return 1; }
void CFRelease(const void *o) { (void)o; }
const void *CFDataCreate(const void *a, const unsigned char *b, long n) { (void)a; (void)b; (void)n; return &dict; }
const void *CFPropertyListCreateWithData(const void *a, const void *d, unsigned long o, long *f, const void **e) { (void)a; (void)d; (void)o; (void)f; (void)e; return &plist; }
/* a made-up file of 16 bytes; has_plist = 0: not there; another number = it was written again */
int lstat(const char *p, void *s)
{
	(void)p;
	if (!has_plist) return -1;
	memset(s, 0, 112);                                             /* sizeof CellStat on the PC, not one byte more; eight bytes stand at a multiple of 8; on the phone the size is at 60 */
	*(unsigned long long *)((char *)s + 8) = has_plist;
	*(unsigned long long *)((char *)s + 64) = 16;
	return 0;
}
void *fake_fopen(const char *p, const char *m) { (void)p; (void)m; return &dict; }
unsigned long fake_fread(void *b, unsigned long a, unsigned long n, void *f) { (void)a; (void)n; (void)f; memset(b, 0, 16); return 16; }
int fake_fclose(void *f) { (void)f; return 0; }
int sysctlbyname(const char *n, void *out, unsigned long *size, void *in, unsigned long k)
{
	if (!strcmp(n, "kern.leohd2")) {
		if (out) { OK(*size == sizeof hd2); memcpy(out, hd2, sizeof hd2); return 0; }
		const unsigned *s = in;
		OK(k == 12 && s[0] == 1 && s[1] == 8 && s[2] < 2);
		++writes;
		if (refuse) return -1;
		hd2[2] = (hd2[2] & ~256u) | s[2] << 8;
		return 0;
	}
	if (strcmp(n, "kern.leocell") || modem.mode < 0 || *size != sizeof modem.s) return -1;
	memcpy(out, &modem.s, sizeof modem.s);
	return 0;
}
u32 notify_register_check(const char *n, int *t) { *t = strstr(n, "extrasready") ? 2 : strstr(n, "nosim") ? 3 : 1; return 0; }
static unsigned long long nosim = 9;
u32 notify_set_state(int t, unsigned long long s) { OK(t == 3); nosim = s; return 0; }
u32 notify_get_state(int t, unsigned long long *s) { *s = t == 2 ? ready : says; return 0; }

static u32 at(unsigned o) { u32 v; memcpy(&v, last + o, 4); return v; }
static const char *service(void) { return last[4] ? last[0x1c + 4] ? (const char *)last + 0x7c : "(hidden)" : "(not touched)"; }
/* what stands there after some seconds */
static const char *now(int seconds) { while (seconds--) (void)new_tick(); OK(strcmp(service(), "No SIM") || nosim == 1); return service(); }
/* the modem is asked again every 30 s */
static const char *rounds(int n) { while (n--) for (modem.s.age = 0; modem.s.age < 30; ++modem.s.age) (void)new_tick(); return service(); }

int main(void)
{
	/* no mobile part in the kernel, or it is locked: never SpringBoard's "Searching…" */
	modem_new(0); modem.mode = -1; OK(!strcmp(now(1), "No Service") && posts == 1 && last[3] && !last[0x1f] && !last[5]); OK(!strcmp(now(500), "No Service"));
	modem_new(0); OK(!strcmp(now(500), "No Service"));
	/* Wi-Fi beside it: its icon as before */
	state = 4; OK(new_tick() == 3 && last[5] && last[0x21] && at(0x1c + 0x5fc) == 5 && at(0x1c + 0x5f8) == 3 && at(0x18) == (0x200 | 0x400 | 8 | 0x80) && !strcmp(service(), "No Service"));
	rssi = -80; OK(new_tick() == 1); rssi = -50; state = 0; OK(!new_tick() && !last[5]);
	/* airplane mode, from Apple's file, also without leo-cell: everything is SpringBoard's again */
	plane = 1; has_plist = 1; posts = 0; OK(!new_tick() && posts == 1 && !last[3] && !last[4] && !last[5] && !at(0x18)); (void)new_tick(); OK(posts == 1);
	state = 4; OK(new_tick() == 3 && last[5] && !last[4]); state = 0; plane = 0; ++has_plist; OK(!strcmp(now(1), "No Service"));
	/* the switch is off, or the start has not begun: the kernel part is there and nobody has asked */
	modem_new(2); modem.s.radio = modem.s.sim = modem.s.voice = modem.s.data = modem.s.asked = 0; OK(!strcmp(now(400), "No Service"));
	/* the start: radio off, card found, searching, registered */
	modem.s.age = 2; modem.s.radio = LEO_CELL_RADIO_OFF; modem.s.sim = LEO_CELL_SIM_READY; OK(!strcmp(now(1), "No Service"));
	modem.s.radio = LEO_CELL_RADIO_ON; modem.s.voice = modem.s.data = LEO_CELL_REG_SEARCHING; OK(!strcmp(now(1), "Searching…")); OK(!strcmp(now(170), "Searching…"));
	OK(!strcmp(now(20), "No Service")); OK(!strcmp(now(3000), "No Service"));                         /* not for ever */
	modem.s.voice = LEO_CELL_REG_HOME; fail_post = 1; (void)new_tick(); fail_post = 0;
	OK(!new_tick() && last[3] && last[0x1f] && at(0x78) == 4 && !strcmp(service(), "Test Net") && at(0x18) == (4 | 8 | 0x80) && !last[5]);
	posts = 0; for (int i = 0; i < 9; ++i) (void)new_tick(); OK(!posts); (void)new_tick(); OK(posts == 1);     /* again every 10 s */
	modem.s.voice = LEO_CELL_REG_SEARCHING; OK(!strcmp(now(5), "Searching…"));                          /* a new search counts from the beginning */
	/* refused: also when data still searches */
	modem.s.voice = LEO_CELL_REG_DENIED; OK(!strcmp(now(1), "No Service")); modem.s.data = LEO_CELL_REG_DENIED; OK(!strcmp(now(1), "No Service"));
	/* no card: whatever the registration says */
	modem.s.sim = LEO_CELL_SIM_NONE; modem.s.voice = modem.s.data = LEO_CELL_REG_SEARCHING; OK(!strcmp(rounds(2), "No Service") && !nosim); OK(!strcmp(rounds(1), "No SIM") && nosim == 1); OK(!strcmp(rounds(20), "No SIM") && !last[0x1f]);
	/* not after one old answer, not with the radio off or not known, not when the card is read late */
	modem.s.sim = LEO_CELL_SIM_UNKNOWN; OK(!strcmp(now(1), "No Service") && !nosim); modem.s.sim = LEO_CELL_SIM_NONE; modem.s.age = 3; OK(!strcmp(now(250), "No Service"));
	modem.s.radio = LEO_CELL_RADIO_OFF; OK(!strcmp(rounds(9), "No Service")); modem.s.radio = LEO_CELL_RADIO_UNKNOWN; OK(!strcmp(rounds(9), "No Service")); modem.s.radio = LEO_CELL_RADIO_ON;
	OK(!strcmp(rounds(2), "No Service")); modem.s.sim = LEO_CELL_SIM_READY; OK(!strcmp(now(1), "Searching…")); modem.s.sim = LEO_CELL_SIM_NONE; OK(!strcmp(rounds(2), "No Service"));
	modem.s.sim = LEO_CELL_SIM_BUSY; OK(!strcmp(now(1), "No Service"));
	/* a search for networks blocks the answers up to 180 s */
	modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME; modem.s.age = 250; OK(!strcmp(now(1), "Test Net")); modem.s.age = 301; OK(!strcmp(now(1), "Test Net"));   /* the screen was dark */
	modem.s.asked = LEO_CELL_ASK_FAILED; OK(!strcmp(now(1), "No Service")); modem.s.asked = LEO_CELL_ASK_DONE; modem.s.age = 721; OK(!strcmp(now(1), "No Service")); modem.s.age = 3;
	/* the kernel has judged it, the radio is off and nobody asks any more: it stays, however old; a radio switched off by hand is not that */
	modem.s.sim = LEO_CELL_SIM_NONE; modem.s.voice = 0; modem.s.radio = LEO_CELL_RADIO_OFF; OK(!strcmp(now(1), "No Service") && !nosim); modem.s.verdict = LEO_CELL_V_NO_SIM_OFF; OK(!strcmp(now(9), "No Service") && !nosim);
	modem.s.verdict = LEO_CELL_V_NO_SIM; OK(!strcmp(now(1), "No SIM") && nosim == 1); modem.s.age = 90000; OK(!strcmp(now(50), "No SIM") && !last[0x1f]);
	modem.s.verdict = 0; modem.s.radio = LEO_CELL_RADIO_ON; modem.s.age = 3; modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME; OK(!strcmp(now(1), "Test Net") && !nosim);
	/* mobile data */
	modem.s.link = LEO_CELL_LINK_UP; modem.s.access = LEO_CELL_ACCESS_3G; OK(new_tick() == 1 && last[5] && last[0x21] && at(0x1c + 0x5fc) == 2 && at(0x18) == (0x400 | 4 | 8 | 0x80));
	modem.s.access = LEO_CELL_ACCESS_EDGE; (void)new_tick(); OK(at(0x1c + 0x5fc) == 1);
	modem.s.access = LEO_CELL_ACCESS_GSM; (void)new_tick(); OK(at(0x1c + 0x5fc) == 0 && last[5]);
	modem.s.access = LEO_CELL_ACCESS_HSPA; (void)new_tick(); OK(at(0x1c + 0x5fc) == 2);
	state = 4; (void)new_tick(); OK(at(0x1c + 0x5fc) == 5); state = 0;
	modem.s.link = LEO_CELL_LINK_DOWN; (void)new_tick(); OK(!last[5]);
	/* words */
	static const struct { int sim, reg, radio, age; const char *t[4]; } w[] = {
		{ LEO_CELL_SIM_NONE, 0, 1, 3, { "No SIM", "无 SIM 卡", "無 SIM 卡", "SIMなし" } },
		{ LEO_CELL_SIM_NEEDS_PIN, 0, 1, 3, { "Locked SIM", "SIM 卡已锁定", "SIM 已鎖定", "ロックされたSIM" } },
		{ LEO_CELL_SIM_REFUSED, 0, 1, 3, { "Invalid SIM", "无效 SIM 卡", "無效的 SIM", "不正なSIMです" } },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_SEARCHING, 1, 3, { "Searching…", "正在搜索…", "正在搜尋⋯", "検索中…" } },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_NONE, 1, 3, { "No Service", "无服务", "沒有服務", "圏外" } },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_HOME, 2, 3, { "No Service", "无服务", "沒有服務", "圏外" } },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_HOME, 1, 900, { "No Service", "无服务", "沒有服務", "圏外" } },
	};
	const char *codes[] = { "en", "zh-Hans", "zh-Hant", "ja" };
	for (int l = 0; l < 4; ++l) {
		strcpy(language, codes[l]); ++has_plist;
		for (unsigned i = 0; i < sizeof w / sizeof *w; ++i) {
			modem.s.sim = w[i].sim; modem.s.voice = modem.s.data = w[i].reg; modem.s.radio = w[i].radio; modem.s.age = w[i].age;
			const char *is = w[i].sim == LEO_CELL_SIM_NONE ? rounds(3) : now(1);
			if (strcmp(is, w[i].t[l]) || last[3] != 1 || last[0x1f]) { printf("FAILED: %s: '%s' is '%s'\n", codes[l], w[i].t[l], is); ++fails; }
		}
	}
	/* a long name stays inside, no name = nothing shown but the bars */
	modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME; modem.s.radio = 1; modem.s.age = 1;
	memset(modem.s.carrier, 'x', 32); (void)new_tick(); OK(strlen(service()) == 31);
	modem.s.carrier[0] = 0; modem.s.bars = 9; (void)new_tick(); OK(!strcmp(service(), "(hidden)") && at(0x78) == 5 && at(0x18) == 4);
	/* Full Status Bar: with Wi-Fi and no mobile network the place of the text is left to the library in SpringBoard, only while that runs */
	strcpy(language, "en"); modem.s.sim = LEO_CELL_SIM_NONE; modem.s.voice = modem.s.data = 0; modem.s.bars = 4; strcpy(modem.s.carrier, "Test Net");
	full = 1; ready = 1; ++has_plist; OK(!strcmp(rounds(3), "No SIM"));
	state = 4; OK(!strcmp(now(1), "(not touched)") && last[3] && !last[0x1f] && at(0x18) == (0x200 | 0x400) && !at(0x7c));
	ready = 0x101; OK(!strcmp(now(1), "No SIM")); ready = 0; OK(!strcmp(now(1), "No SIM")); ready = 1; OK(!strcmp(now(1), "(not touched)"));
	/* the library of version 2 asks BarName, without it BarFull; version 1 does not know BarName */
	ready = 2; OK(!strcmp(now(1), "(not touched)")); name = 0; ++has_plist; OK(!strcmp(now(1), "No SIM")); ready = 1; OK(!strcmp(now(1), "(not touched)"));
	name = 1; full = 0; ++has_plist; OK(!strcmp(now(1), "No SIM")); ready = 2; OK(!strcmp(now(1), "(not touched)")); ready = 0x102; OK(!strcmp(now(1), "No SIM"));
	name = -1; full = 1; ready = 1; ++has_plist; OK(!strcmp(now(1), "(not touched)"));
	modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME; OK(!strcmp(now(1), "Test Net") && last[0x1f]);
	modem.s.sim = LEO_CELL_SIM_NONE; modem.s.voice = 0; full = 0; ++has_plist; OK(!strcmp(rounds(3), "No SIM")); state = 0;
	modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME;
	/* leo-cell says airplane mode a moment before the file is read */
	says = 16; posts = 0; (void)new_tick(); OK(posts == 1 && !last[3] && !last[4] && !at(0x18)); says = 0; (void)new_tick(); OK(last[3]);
	/* Maximum Smoothness: nothing without the kernel part, without a word of the user or before the GPU has started */
	OK(!writes); hd2[2] = 2; smooth = 1; ++has_plist; (void)now(5); OK(!writes);
	hd2[1] = 0x1be; (void)now(5); OK(!writes); hd2[3] = 4; (void)now(5); OK(!writes); hd2[3] = 1; (void)now(1); OK(writes == 1 && hd2[2] == 0x102); (void)now(200); OK(writes == 1);
	smooth = 0; ++has_plist; (void)now(1); OK(writes == 2 && hd2[2] == 2); refuse = 1; smooth = 1; ++has_plist; (void)now(60); OK(writes == 3); (void)now(3); OK(writes == 4);
	refuse = 0; smooth = 0; ++has_plist; (void)now(2); OK(writes == 4); smooth = 1; ++has_plist; (void)now(1); OK(writes == 5 && hd2[2] == 0x102);
	smooth = -1; ++has_plist; hd2[2] = 0x102; (void)now(9); OK(writes == 5);
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
