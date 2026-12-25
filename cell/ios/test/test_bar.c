/* PC test of the patched statusbar.c against the old one, with the model of the modem side. The phone's functions are small fakes. */
#include <stdlib.h>
#include "modem_model.h"
typedef unsigned u32;
extern int old_tick(void), new_tick(void);
int fail_post, posts;
unsigned char last[0x7c8];
static int fails, state = 0, rssi = -50, has_plist;
static unsigned long long says;
static char language[16];
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

/* ---- fakes ---- */
enum { DICT = 1, STRING, NUMBER, ARRAY };
struct obj { int kind, n; char t[24]; };
static struct obj dict = { DICT, 0, "" }, plist = { DICT, 1, "" }, langs = { ARRAY, 0, "" }, lang = { STRING, 0, "" }, num[2];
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
long CFArrayGetCount(const void *a) { (void)a; return language[0] != 0; }
const void *CFArrayGetValueAtIndex(const void *a, long i) { (void)a; (void)i; return &lang; }
const void *CFStringCreateWithCString(const void *a, const char *t, u32 e) { (void)a; (void)e; struct obj *o = calloc(1, sizeof *o); o->kind = STRING; strcpy(o->t, t); return o; }
unsigned char CFStringGetCString(const void *s, char *out, long n, u32 e) { (void)s; (void)e; if ((long)strlen(language) >= n) return 0; strcpy(out, language); return 1; }
const void *CFDictionaryGetValue(const void *d, const void *k)
{
	const char *t = ((const struct obj *)k)->t;
	num[0].kind = num[1].kind = NUMBER; num[0].n = state; num[1].n = rssi;
	if (((const struct obj *)d)->n) return strcmp(t, "AppleLanguages") ? 0 : &langs;
	return !strcmp(t, "State") ? &num[0] : !strcmp(t, "RSSI") ? &num[1] : 0;
}
unsigned char CFNumberIsFloatType(const void *n) { (void)n; return 0; }
unsigned char CFNumberGetValue(const void *n, int t, void *out) { (void)t; *(long long *)out = ((const struct obj *)n)->n; return 1; }
void CFRelease(const void *o) { (void)o; }
const void *CFDataCreate(const void *a, const unsigned char *b, long n) { (void)a; (void)b; (void)n; return &dict; }
const void *CFPropertyListCreateWithData(const void *a, const void *d, unsigned long o, long *f, const void **e) { (void)a; (void)d; (void)o; (void)f; (void)e; return &plist; }
int lstat(const char *p, void *s) { (void)p; if (!has_plist) return -1; memset(s, 0, 108); *(unsigned long long *)((char *)s + 8) = has_plist; return -1 + (has_plist > 0) + 0 * (int)strlen(p); }
int sysctlbyname(const char *n, void *out, unsigned long *size, void *in, unsigned long k)
{
	(void)in; (void)k;
	if (strcmp(n, "kern.leocell") || modem.mode < 0 || *size != sizeof modem.s) return -1;
	memcpy(out, &modem.s, sizeof modem.s);
	return 0;
}
u32 notify_register_check(const char *n, int *t) { (void)n; *t = 1; return 0; }
u32 notify_get_state(int t, unsigned long long *s) { (void)t; *s = says; return 0; }
extern void set_language(const char *);

static u32 at(unsigned o) { u32 v; memcpy(&v, last + o, 4); return v; }
static const char *service(void) { return last[4] ? last[0x1c + 4] ? (const char *)last + 0x7c : "(hidden)" : "(not touched)"; }

int main(void)
{
	/* without the kernel part, and with leo_cell=0: the same messages at the same seconds as before */
	for (int mode = -1; mode < 1; ++mode) {
		modem_new(mode < 0 ? 0 : 0);
		modem.mode = mode;
		srand(5);
		for (int i = 0; i < 20000; ++i) {
			unsigned char a[sizeof last];
			int pa, pb, ra, rb;
			if (rand() % 15 == 0) state = rand() % 6;
			if (rand() % 9 == 0) rssi = -40 - rand() % 50;
			fail_post = rand() % 20 == 0;
			memset(last, 0xee, sizeof last); posts = 0; ra = old_tick(); pa = posts; memcpy(a, last, sizeof a);
			memset(last, 0xee, sizeof last); posts = 0; rb = new_tick(); pb = posts;
			if (ra != rb || pa != pb || memcmp(a, last, sizeof a)) { printf("FAILED: differs in second %d\n", i); return 1; }
		}
	}
	/* the bar goes back to empty first */
	state = 0; fail_post = 0; (void)new_tick();
	modem_new(1);
	posts = 0; OK(!new_tick() && !posts);                                  /* the modem has not answered yet */
	modem.s.age = 3;
	OK(!new_tick() && posts == 1 && last[3] && last[0x1f] && at(0x78) == 4 && !strcmp(service(), "Test Net") && at(0x18) == (4 | 8 | 0x80) && !last[5]);
	posts = 0; for (int i = 0; i < 9; ++i) (void)new_tick(); OK(!posts); (void)new_tick(); OK(posts == 1);     /* again every 10 s */
	/* Wi-Fi beside it: its icon as before */
	state = 4; rssi = -50; OK(new_tick() == 3 && last[5] && at(0x1c + 0x5fc) == 5 && at(0x1c + 0x5f8) == 3 && !strcmp(service(), "Test Net") && at(0x18) == (0x200 | 0x400 | 4 | 8 | 0x80));
	modem.s.link = LEO_CELL_LINK_UP; (void)new_tick(); OK(at(0x1c + 0x5fc) == 5);
	/* mobile data */
	state = 0; OK(new_tick() == 1 && last[5] && last[0x21] && at(0x1c + 0x5fc) == 2 && at(0x18) == (0x400 | 4 | 8 | 0x80));
	modem.s.access = LEO_CELL_ACCESS_EDGE; (void)new_tick(); OK(at(0x1c + 0x5fc) == 1);
	modem.s.access = LEO_CELL_ACCESS_GSM; (void)new_tick(); OK(at(0x1c + 0x5fc) == 0 && last[5]);
	modem.s.access = LEO_CELL_ACCESS_HSPA; (void)new_tick(); OK(at(0x1c + 0x5fc) == 2);
	modem.s.link = LEO_CELL_LINK_DOWN; (void)new_tick(); OK(!last[5]);
	/* words */
	static const struct { int sim, reg, radio, age; const char *en, *hans, *hant, *ja; } w[] = {
		{ LEO_CELL_SIM_NONE, 0, 1, 3, "No SIM", "无 SIM 卡", "無 SIM 卡", "SIMなし" },
		{ LEO_CELL_SIM_NEEDS_PIN, 0, 1, 3, "SIM Locked", "SIM 卡已锁定", "SIM 卡已鎖定", "SIMがロック中" },
		{ LEO_CELL_SIM_REFUSED, 0, 1, 3, "Invalid SIM", "无效的 SIM 卡", "無效的 SIM 卡", "無効なSIM" },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_SEARCHING, 1, 3, "Searching…", "正在搜索…", "正在搜尋⋯", "検索中…" },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_NONE, 1, 3, "No Service", "无服务", "沒有服務", "圏外" },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_HOME, 2, 3, "No Service", "无服务", "沒有服務", "圏外" },
		{ LEO_CELL_SIM_READY, LEO_CELL_REG_HOME, 1, 900, "No Service", "无服务", "沒有服務", "圏外" },
	};
	const char *codes[] = { "en", "zh-Hans", "zh-Hant", "ja" };
	for (int l = 0; l < 4; ++l) {
		strcpy(language, codes[l]); ++has_plist;
		for (unsigned i = 0; i < sizeof w / sizeof *w; ++i) {
			const char *t = l == 0 ? w[i].en : l == 1 ? w[i].hans : l == 2 ? w[i].hant : w[i].ja;
			modem.s.sim = w[i].sim; modem.s.voice = modem.s.data = w[i].reg; modem.s.radio = w[i].radio; modem.s.age = w[i].age;
			extern const char *new_word_of(const struct leo_cell_state *, const char *, unsigned char *);
			unsigned char m[0x7c8];
			memset(m, 0, sizeof m);
			const char *is = new_word_of(&modem.s, codes[l], m);
			if (strcmp(is, t) || m[3] != 1 || m[0x1f]) { printf("FAILED: %s: '%s' is '%s'\n", codes[l], t, is); ++fails; }
		}
	}
	/* a long name stays inside, no name = nothing shown but the bars */
	modem.s.sim = LEO_CELL_SIM_READY; modem.s.voice = LEO_CELL_REG_HOME; modem.s.radio = 1; modem.s.age = 1;
	memset(modem.s.carrier, 'x', 32); (void)new_tick(); OK(strlen(service()) == 31);
	modem.s.carrier[0] = 0; modem.s.bars = 9; (void)new_tick(); OK(!strcmp(service(), "(hidden)") && at(0x78) == 5 && at(0x18) == 4);
	/* the plane: everything is SpringBoard's again */
	says = 16; posts = 0; (void)new_tick(); OK(posts == 1 && !last[3] && !last[4] && !last[5] && !at(0x18)); (void)new_tick(); OK(posts == 1);
	says = 0; (void)new_tick(); OK(last[3]);
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
