/* gps.c (daemon) and hd2s_gps.c (page) on the PC, together: made-up files as small XML lists, a made-up kernel */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hd2s_gps.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; unsigned long long ino; unsigned uid, gid; int rdev; Time atime, mtime, ctime, birth;
	unsigned long long size, blocks; int blksize; unsigned flags, gen; int spare; unsigned long long spares[2]; } Stat;
typedef struct Cf { int kind, n; char text[2048]; struct Cf *key[8], *value[8]; } Cf;   /* 1 data, 2 names, 3 string, 5 number */
struct File { const char *path; int there, stamp, reads, writes; unsigned uid, gid, mode; char text[2048]; };
static struct File page = { "org.htcleo.hd2settings.plist", 0, 1, 0, 0, 501, 501, 0600, "" }, loc = { "com.apple.locationd.plist", 0, 1, 0, 0, 0, 0, 0600, "" }, tmp;
static struct leo_gps_state k;
static int alive, bad, sets, no_node, refuse, full_disk;
extern void leo_gps_tick(void), leo_location_keys(void);

static struct File *find(const char *n) { return strstr(n, ".leo") ? &tmp : strstr(n, page.path) ? &page : &loc; }
int p_lstat(const char *n, Stat *s) { struct File *f = find(n); if (!f->there) return -1; memset(s, 0, sizeof *s); s->mode = (unsigned short)(0100000 | f->mode); s->uid = f->uid; s->gid = f->gid; s->size = strlen(f->text); s->ino = 7; s->mtime.sec = f->stamp; return 0; }
void *p_fopen(const char *n, const char *m) { struct File *f = find(n); if (*m == 'w') { f->there = 1; f->text[0] = 0; ++f->writes; return f; } ++f->reads; return f->there ? f : 0; }
unsigned long p_fread(void *b, unsigned long a, unsigned long c, void *v) { struct File *f = v; unsigned long n = strlen(f->text); if (n > a * c) n = a * c; memcpy(b, f->text, n); return n; }
unsigned long p_fwrite(const void *b, unsigned long a, unsigned long c, void *v) { struct File *f = v; if (full_disk) return 0; memcpy(f->text, b, a * c); f->text[a * c] = 0; return c; }
int p_fclose(void *f) { (void)f; return 0; }
int p_chown(const char *n, unsigned u, unsigned g) { struct File *f = find(n); f->uid = u; f->gid = g; return 0; }
int p_chmod(const char *n, unsigned short m) { find(n)->mode = m; return 0; }
int p_unlink(const char *n) { find(n)->there = 0; return 0; }
int p_rename(const char *a, const char *b) { struct File *f = find(a), *t = find(b); t->there = 1; strcpy(t->text, f->text); t->uid = f->uid; t->gid = f->gid; t->mode = f->mode; ++t->stamp; ++t->writes; f->there = 0; return 0; }

static Cf *make(int kind, const char *text, size_t n) { Cf *c = calloc(1, sizeof *c); c->kind = kind; memcpy(c->text, text, n); ++alive; return c; }
void p_CFRelease(const void *v) { Cf *c = (Cf *)v; for (int i = 0; i < c->n; ++i) { p_CFRelease(c->key[i]); p_CFRelease(c->value[i]); } --alive; free(c); }
const void *p_CFDataCreate(const void *a, const unsigned char *b, long n) { (void)a; return make(1, (const char *)b, (size_t)n); }
const unsigned char *p_CFDataGetBytePtr(const void *c) { return (const unsigned char *)((const Cf *)c)->text; }
long p_CFDataGetLength(const void *c) { return (long)strlen(((const Cf *)c)->text); }
const void *p_CFStringCreateWithCString(const void *a, const char *s, unsigned e) { (void)a; (void)e; return make(3, s, strlen(s)); }
const void *p_CFPropertyListCreateWithData(const void *a, const void *d, unsigned long o, long *f, const void **e)
{
	(void)a; (void)o; (void)f; (void)e;
	const char *p = ((const Cf *)d)->text;
	if (!strstr(p, "<dict>")) return 0;
	Cf *c = make(2, "", 0);
	while ((p = strstr(p, "<key>"))) {
		const char *end = strstr(p, "</key>"), *v = strchr(end + 6, '>') + 1;
		c->key[c->n] = make(3, p + 5, (size_t)(end - p - 5));
		c->value[c->n++] = make(end[7] == 'i' ? 5 : 3, v, (size_t)(strchr(v, '<') - v));
		p = v;
	}
	return c;
}
const void *p_CFPropertyListCreateData(const void *a, const void *d, long format, unsigned long o, const void **e)
{
	(void)a; (void)o; (void)e;
	const Cf *c = d;
	Cf *out = make(1, "<dict>", 6);
	if (format != 200) abort();
	for (int i = 0; i < c->n; ++i) sprintf(out->text + strlen(out->text), c->value[i]->kind == 5 ? "<key>%s</key><integer>%s</integer>" : "<key>%s</key><string>%s</string>", c->key[i]->text, c->value[i]->text);
	strcat(out->text, "</dict>");
	return out;
}
static Cf *copy(const Cf *c) { return make(c->kind, c->text, strlen(c->text)); }
const void *p_CFDictionaryGetValue(const void *d, const void *key) { const Cf *c = d; for (int i = 0; i < c->n; ++i) if (!strcmp(c->key[i]->text, ((const Cf *)key)->text)) return c->value[i]; return 0; }
void *p_CFDictionaryCreateMutableCopy(const void *a, long n, const void *d) { (void)a; (void)n; const Cf *c = d; Cf *m = make(2, "", 0); for (; m->n < c->n; ++m->n) { m->key[m->n] = copy(c->key[m->n]); m->value[m->n] = copy(c->value[m->n]); } return m; }
void p_CFDictionarySetValue(void *d, const void *key, const void *v)
{
	Cf *c = d;
	int i = 0;
	while (i < c->n && strcmp(c->key[i]->text, ((const Cf *)key)->text)) ++i;
	if (i < c->n) p_CFRelease(c->value[i]); else { c->key[i] = copy(key); ++c->n; }
	c->value[i] = copy(v);
}
unsigned char p_CFEqual(const void *a, const void *b) { return ((const Cf *)a)->kind == ((const Cf *)b)->kind && !strcmp(((const Cf *)a)->text, ((const Cf *)b)->text); }
unsigned long p_CFGetTypeID(const void *c) { return (unsigned long)((const Cf *)c)->kind; }
unsigned long p_CFDictionaryGetTypeID(void) { return 2; }
unsigned long p_CFNumberGetTypeID(void) { return 5; }
unsigned char p_CFNumberIsFloatType(const void *c) { (void)c; return 0; }
unsigned char p_CFNumberGetValue(const void *c, long type, void *out) { (void)type; *(long long *)out = atoll(((const Cf *)c)->text); return 1; }

int p_sysctl(const char *name, void *old, unsigned long *n, void *new, unsigned long m)
{
	if (strcmp(name, "kern.leogps")) abort();
	if (no_node) return -1;
	if (new) {
		struct leo_gps_set *s = new;
		if (m != sizeof *s || s->version != LEO_GPS_VERSION || s->on > 1 || s->seen > LEO_GPS_SEEN_MAX) abort();
		++sets;
		if (refuse) return -1;
		k.on = s->on; k.seen = s->seen; k.served = 1; k.state = k.on ? LEO_GPS_STARTING : LEO_GPS_OFF;
	}
	if (old) { *n = sizeof k; memcpy(old, &k, sizeof k); }
	return 0;
}
static void must(int ok, const char *text) { printf("%s %s\n", ok ? "ok   " : "WRONG", text); bad += !ok; }
static long long number = -1;
static void put(long long n) { number = n; page.there = 1; ++page.stamp; sprintf(page.text, "<dict><key>GPU</key><string>x</string><key>Gps</key><integer>%lld</integer></dict>", n); }
static void tap(int on) { put(hd2s_gps_next(number, &k, on)); }
static int same(const char *t) { return !strcmp(loc.text, t); }
#define OURS "<key>NmeaDeviceName</key><string>/dev/cu.leogps</string><key>NmeaHorizontalAccuracy</key><integer>30</integer><key>AutoShutdownDelay</key><integer>3</integer>"

static void location(void)
{
	k.have = LEO_GPS_RECEIVER; leo_location_keys();
	must(!loc.there, "leo_gps=2: Apple's settings are not touched");
	no_node = 1; k.have |= LEO_GPS_FOR_IOS; leo_location_keys(); no_node = 0;
	must(!loc.there, "an older kernel: not touched");
	leo_location_keys();
	must(loc.there && same("<dict>" OURS "</dict>") && loc.uid == 501 && loc.mode == 0644, "no file yet: a new one with the three names");
	int w = loc.writes; leo_location_keys();
	must(loc.writes == w && !tmp.there, "everything there: nothing written");
	strcpy(loc.text, "<dict><key>LocationServicesEnabled</key><integer>1</integer><key>AutoShutdownDelay</key><integer>60</integer></dict>"); loc.uid = 0; loc.gid = 0; loc.mode = 0600;
	leo_location_keys();
	must(same("<dict><key>LocationServicesEnabled</key><integer>1</integer><key>AutoShutdownDelay</key><integer>3</integer><key>NmeaDeviceName</key><string>/dev/cu.leogps</string>"
	          "<key>NmeaHorizontalAccuracy</key><integer>30</integer></dict>") && !loc.uid && loc.mode == 0600, "the user's settings, the owner and the rights stay");
	strcpy(loc.text, "broken"); w = loc.writes; leo_location_keys();
	must(same("broken") && loc.writes == w, "a file that cannot be read stays as it is");
	strcpy(loc.text, "<dict></dict>"); full_disk = 1; leo_location_keys(); full_disk = 0;
	must(same("<dict></dict>") && !tmp.there, "no room: the old file stays, nothing is left over");
}

int main(int argc, char **argv)
{
	const char *a = argc > 1 ? argv[1] : "";
	k.version = LEO_GPS_VERSION; k.have = LEO_GPS_RECEIVER;
	if (!strcmp(a, "keys")) location();
	else if (!strcmp(a, "old")) {
		no_node = 1; put(3); for (int i = 0; i < 50; ++i) leo_gps_tick();
		must(!sets && page.reads <= 1, "a kernel without the switch: nothing sent, the file is not read again");
	} else if (!strcmp(a, "again")) {                              /* only the daemon was started again while the receiver is on */
		k.on = k.served = 1; k.seen = 3; k.state = LEO_GPS_FIX; put(3); leo_gps_tick();
		must(k.on && sets == 1, "daemon started again: the receiver stays on");
		tap(0); leo_gps_tick(); must(!k.on, "and can be switched off");
	} else if (!strcmp(a, "refused")) {
		refuse = 1; leo_gps_tick(); tap(1); leo_gps_tick(); must(!k.on && !k.served, "refused");
		refuse = 0; leo_gps_tick(); must(!k.on && k.served, "a wish from before the first contact does not switch it on");
		tap(1); leo_gps_tick(); must(k.on == 1, "the next one does");
	} else {
		put(7); leo_gps_tick(); leo_gps_tick();
		must(!k.on && k.served && k.seen == 7 && sets == 1, "start of the phone with \"on\" in the file: stays off");
		must(!hd2s_gps_on(number, &k) && hd2s_gps_shown(number, &k) == LEO_GPS_OFF, "and the page shows off");
		tap(1); must(hd2s_gps_on(number, &k) && hd2s_gps_shown(number, &k) == LEO_GPS_STARTING, "switched on: shown at once");
		leo_gps_tick(); must(k.on && k.seen == (unsigned)number && sets == 2, "carried out within a second");
		for (int i = 0; i < 20; ++i) leo_gps_tick();
		must(sets == 2 && page.reads == 2, "and only once");
		k.on = 0; k.state = LEO_GPS_OFF; must(!hd2s_gps_on(number, &k), "the kernel ends it after 15 minutes: the page shows off");
		leo_gps_tick(); must(!k.on, "and it stays off");
		tap(1); leo_gps_tick(); must(k.on == 1, "on again");
		tap(0); leo_gps_tick(); must(!k.on && !hd2s_gps_on(number, &k), "off");
		tap(1); tap(0); leo_gps_tick(); must(!k.on, "on and off within a second: off");
		++page.stamp; strcpy(page.text, "broken"); leo_gps_tick(); must(!k.on && k.seen == (unsigned)number, "an unreadable file changes nothing");
		put(-1); must(hd2s_gps_next(-1, &k, 1) > (int)k.seen, "number lost from the file: the next one is still new");
		k.seen = LEO_GPS_SEEN_MAX; must(hd2s_gps_next(LEO_GPS_SEEN_MAX, &k, 1) == 3 && hd2s_gps_on(3, &k), "the count starts over at its end");
		k.state = 99; must(hd2s_gps_shown(3, &k) == LEO_GPS_OFF, "an unknown state is no crash");
	}
	must(!alive, "nothing of the property lists is left over");
	printf(bad ? "%d WRONG\n" : "ALL OK\n", bad);
	return bad != 0;
}
