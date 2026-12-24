/* save.c and pictures.c against a made-up phone in memory: files, HD2SAVE.BIN, starts, cuts of the power.
 * A cut keeps every finished name operation (the HFS journal does) but the bytes of a file only if fsync was called on it.
 * trace     prints everything the program does to files and card without storage, to compare two versions
 * (nothing) the storage tests */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <zlib.h>
typedef unsigned int u32;
typedef unsigned long long u64;
typedef struct { int sec, nsec; } T;
typedef struct { int dev; unsigned short mode, nlink; u64 ino; u32 uid, gid; int rdev; T a, mtime, c, b; u64 size, blocks; int blksize; u32 flags, gen; int spare; u64 spares[2]; } St;
typedef struct { u64 ino, seek; unsigned short reclen, namlen; unsigned char type; char name[1024]; } De;
typedef struct { char path[256]; u32 mode, uid, gid; T mtime; unsigned char *data; u32 size; int synced; } Node;
typedef struct { Node n[60]; int count; } Fs;
typedef struct { int node, write; u32 pos; char path[256]; } F;
typedef struct { char dir[256]; int at; De e; } D;
static Fs fs, base, disk;
static unsigned char card[8192 * 512], keep[sizeof card];
static int have_card = 1, journaled, tracing, clocks, ops, cut_at, put_back;
static u32 springboards;
static jmp_buf cut;
static F files[16];

static void step(const char *what, const char *a, u32 n)
{
	if (tracing) printf("%s %s %u\n", what, a, n);
	if (++ops == cut_at) longjmp(cut, 1);
}
static int find(const char *p) { for (int i = 0; i < fs.count; ++i) if (!strcmp(fs.n[i].path, p)) return i; return -1; }
static int add(const char *p, u32 mode)
{
	Node *n = &fs.n[fs.count];
	if (fs.count == 60) abort();
	memset(n, 0, sizeof *n);
	strcpy(n->path, p);
	n->mode = mode;
	n->mtime.sec = 1000 + ++clocks;
	return fs.count++;
}
static void drop(int i)
{
	free(fs.n[i].data);
	fs.n[i] = fs.n[--fs.count];
	for (int k = 0; k < 16; ++k) if (files[k].path[0] && files[k].node != -3) files[k].node = -2;
}
static void copy(Fs *to, const Fs *from, int torn)
{
	for (int i = 0; i < to->count; ++i) free(to->n[i].data);
	*to = *from;
	for (int i = 0; i < to->count; ++i) {
		Node *n = &to->n[i];
		n->data = calloc(1, n->size + 1);
		if (n->size && !(torn && !n->synced)) memcpy(n->data, from->n[i].data, n->size);
		n->synced = 1;
	}
}
static void put(const char *p, const char *text)
{
	int i = find(p);
	if (i < 0) i = add(p, 0100644);
	free(fs.n[i].data);
	fs.n[i].size = (u32)strlen(text);
	fs.n[i].data = malloc(fs.n[i].size + 1);
	memcpy(fs.n[i].data, text, fs.n[i].size + 1);
	fs.n[i].mtime.sec = 1000 + ++clocks;
	fs.n[i].synced = 1;
}
static int is(const char *p, const char *text) { int i = find(p); return i >= 0 && fs.n[i].size == strlen(text) && !memcmp(fs.n[i].data, text, fs.n[i].size); }

/* ---- what the program calls (names through -D) ---- */
void *t_malloc(unsigned long n) { return malloc(n); }
void t_free(void *p) { free(p); }
void *t_memcpy(void *a, const void *b, unsigned long n) { return memcpy(a, b, n); }
void *t_memset(void *a, int c, unsigned long n) { return memset(a, c, n); }
void *t_fopen(const char *p, const char *mode)
{
	int w = mode[0] == 'w', i = find(p), k = 0;
	if (!strcmp(p, "/dev/console")) i = -3;
	else if (!w && i < 0) return 0;
	if (w && i != -3) {
		step("create", p, 0);
		if (i < 0) i = add(p, 0100644);
		free(fs.n[i].data);
		fs.n[i].data = malloc(1);
		fs.n[i].size = 0;
		fs.n[i].synced = 0;
		fs.n[i].mtime.sec = 1000 + ++clocks;
	}
	while (files[k].path[0]) if (++k == 16) abort();
	strcpy(files[k].path, p);
	files[k].node = i;
	files[k].write = w;
	files[k].pos = 0;
	return &files[k];
}
static Node *node_of(F *f) { if (f->node == -2) f->node = find(f->path); return f->node < 0 ? 0 : &fs.n[f->node]; }
unsigned long t_fread(void *b, unsigned long s, unsigned long n, void *h)
{
	F *f = h;
	Node *d = node_of(f);
	u32 left = d ? d->size - f->pos : 0;
	n *= s;
	if (n > left) n = left;
	if (n) memcpy(b, d->data + f->pos, n);
	f->pos += n;
	return n / s;
}
unsigned long t_fwrite(const void *b, unsigned long s, unsigned long n, void *h)
{
	F *f = h;
	Node *d = node_of(f);
	if (!d || !f->write) abort();
	d->data = realloc(d->data, d->size + s * n + 1);
	memcpy(d->data + d->size, b, s * n);
	d->size += s * n;
	return n;
}
int t_fputs(const char *s, void *h) { (void)h; if (tracing) printf("console %s", s); if (strstr(s, "files put back")) put_back = atoi(strrchr(s, ':') + 1); return 0; }
int t_fclose(void *h) { F *f = h; if (f->write && f->node != -3) { Node *d = node_of(f); step("close", f->path, d ? d->size : 0); } f->path[0] = 0; return 0; }
int t_fflush(void *h) { (void)h; return 0; }
int t_fileno(void *h) { return (int)((F *)h - files); }
int t_fsync(int k) { Node *d = node_of(&files[k]); step("fsync", files[k].path, 0); if (d) d->synced = 1; return 0; }
int t_ferror(void *h) { (void)h; return 0; }
int t_statfs(const char *p, void *b) { if (strcmp(p, "/")) abort(); memset(b, 0xFF, 2168); ((u32 *)b)[16] = 0x04001000 | (journaled ? 0x00800000 : 0); return 0; }
int t_access(const char *p, int m) { (void)m; return find(p) < 0 ? -1 : 0; }
int t_mkdir(const char *p, unsigned short m) { if (find(p) >= 0) return -1; step("mkdir", p, m); add(p, 040000 | m); return 0; }
int t_chmod(const char *p, unsigned short m) { int i = find(p); step("chmod", p, m); if (i < 0) return -1; fs.n[i].mode = (fs.n[i].mode & 0170000) | m; return 0; }
int t_chown(const char *p, u32 u, u32 g) { int i = find(p); step("chown", p, u); if (i < 0) return -1; fs.n[i].uid = u; fs.n[i].gid = g; return 0; }
int t_lchown(const char *p, u32 u, u32 g) { return t_chown(p, u, g); }
int t_unlink(const char *p) { int i = find(p); if (i < 0) return -1; step("unlink", p, 0); drop(i); return 0; }
int t_rename(const char *a, const char *b)
{
	int i;
	if (find(a) < 0) return -1;
	step("rename", b, 0);
	if ((i = find(b)) >= 0) drop(i);
	strcpy(fs.n[find(a)].path, b);
	return 0;
}
int t_symlink(const char *to, const char *p) { step("symlink", p, 0); put(p, to); fs.n[find(p)].mode = 0120777; return 0; }
long t_readlink(const char *p, char *b, unsigned long n) { int i = find(p); if (i < 0) return -1; memcpy(b, fs.n[i].data, n); return (long)fs.n[i].size; }
int t_lstat(const char *p, void *b)
{
	int i = find(p);
	St *s = b;
	if (i < 0) return -1;
	memset(s, 0, sizeof *s);
	s->mode = (unsigned short)fs.n[i].mode;
	s->uid = fs.n[i].uid;
	s->gid = fs.n[i].gid;
	s->mtime = fs.n[i].mtime;
	s->size = fs.n[i].size;
	return 0;
}
void *t_opendir(const char *p) { if (find(p) < 0) return 0; D *d = calloc(1, sizeof *d); strcpy(d->dir, p); return d; }
void *t_readdir(void *h)
{
	D *d = h;
	size_t n = strlen(d->dir);
	while (d->at < fs.count) {
		const char *p = fs.n[d->at++].path;
		if (!strncmp(p, d->dir, n) && p[n] == '/' && !strchr(p + n + 1, '/')) { strcpy(d->e.name, p + n + 1); return &d->e; }
	}
	return 0;
}
int t_closedir(void *h) { free(h); return 0; }
u32 t_notify(const char *s) { step("notify", s, 0); return 0; }
int t_sysctl(const char *name, void *old, unsigned long *n, void *new, unsigned long m)
{
	struct { u32 op, sector; unsigned char data[512]; } *in = new;
	struct { int result; u32 sectors, starts; unsigned char data[512]; } *out = old;
	if (strcmp(name, "kern.leosave") || m != sizeof *in || *n != sizeof *out) abort();
	memset(out, 0, sizeof *out);
	out->starts = springboards;
	if (in->op == 3) { if (tracing) printf("restored\n"); return 0; }
	if (!have_card) { out->result = -5; return 0; }
	out->sectors = sizeof card / 512;
	if (in->sector >= out->sectors) abort();
	if (in->op == 1) memcpy(out->data, card + in->sector * 512, 512);
	if (in->op == 2) {
		if (tracing) printf("sum %08lx ", crc32(0, in->data, 512));
		step("card", "", in->sector);
		memcpy(card + in->sector * 512, in->data, 512);
	}
	return 0;
}

extern void leo_wallpaper_install(void), leo_wallpaper_tick(void), leo_save_tick(int);
extern void fresh(void);                 /* their variables as at the start of a program (test_start.py) */

#define N "/private/var/mobile/Library/Notes/notes.sqlite"
#define P "/private/var/mobile/Library/Preferences/com.apple.springboard.plist"
#define SB "/private/var/mobile/Library/SpringBoard"
#define L SB "/LockBackground.cpbitmap"
#define H SB "/HomeBackground.cpbitmap"
static int bad;
static void must(int ok, const char *text) { if (!ok) { ++bad; printf("WRONG %s\n", text); } }

static int start(int cut_op)
{
	fresh();
	memset(files, 0, sizeof files);
	ops = 0;
	put_back = -1;
	cut_at = cut_op;
	springboards = 0;
	if (setjmp(cut)) { cut_at = 0; return 0; }
	leo_wallpaper_install();
	springboards = 1;
	cut_at = 0;
	return 1;
}
static void run(int seconds) { for (int i = 0; i < seconds; ++i) { leo_wallpaper_tick(); leo_save_tick(0); } }
static void off(void) { leo_save_tick(1); copy(&disk, &fs, 0); }
static void power_cut(void) { copy(&disk, &fs, 1); }
static void from(const Fs *f) { copy(&fs, f, 0); }

static void picture(const char *path, int colour)
{
	static unsigned char rows[961 * 480], z[500000];
	unsigned long n = sizeof z;
	for (int i = 0; i < (int)sizeof rows; ++i) rows[i] = i % 961 ? (unsigned char)colour : 0;
	compress(z, &n, rows, sizeof rows);
	unsigned char h[41] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 1, 64, 0, 0, 1, 224, 8, 2 };
	h[33] = (unsigned char)(n >> 24); h[34] = (unsigned char)(n >> 16); h[35] = (unsigned char)(n >> 8); h[36] = (unsigned char)n;
	memcpy(h + 37, "IDAT", 4);
	int i = add(path, 0100644);
	fs.n[i].data = calloc(1, n + 46);
	fs.n[i].size = (u32)n + 45;
	fs.n[i].synced = 1;
	memcpy(fs.n[i].data, h, 41);
	memcpy(fs.n[i].data + 41, z, n);
}
static int same_picture(const char *a, int colour) { int i = find(a); return i >= 0 && fs.n[i].size == 320 * 480 * 4 + 24 && fs.n[i].data[1000] == colour && fs.n[i].data[600000] == colour; }
static void make_base(void)
{
	add("/private/var/db", 040755);
	add("/private/var/mobile/Library", 040755);
	add("/private/var/mobile/Library/Preferences", 040755);
	picture("/Library/Wallpaper/iPhone/122~iphone.png", 40);
	picture("/Library/Wallpaper/iPhone/1292~iphone.png", 90);
	put(P, "base");
	copy(&base, &fs, 0);
}
/* two saves as today: the newer one has "old note", "old set" and a chosen lock picture */
static void yesterday(void)
{
	from(&base);
	start(0);
	must(same_picture(L, 90) && same_picture(H, 40), "the two pictures are made");
	run(200);
	add("/private/var/mobile/Library/Notes", 040755);
	put(N, "older note");
	put(P, "older set");
	run(200);
	put(N, "old note");
	put(P, "old set");
	put(L, "chosen picture");
	run(200);
	off();
}

int main(int argc, char **argv)
{
	make_base();
	if (argc > 1) {                                      /* without storage */
		tracing = 1;
		yesterday();
		for (int i = 0; i < 6; ++i) {                /* two good starts, three that hang, one without the save file */
			from(&base);
			have_card = i != 5;
			start(0);
			if (i < 2 || i == 5) {
				run(300);
				put(N, i ? "next note" : "a note");
				if (i) drop(find(H));
				run(400);
				off();
			} else run(10);
		}
		return bad;
	}
	yesterday();
	memcpy(keep, card, sizeof card);

	journaled = 1;                                       /* new storage */
	from(&base);
	start(0);
	must(is(N, "old note") && is(P, "old set") && is(L, "chosen picture"), "new storage: the present settings move over");
	must(same_picture(H, 40), "new storage: home picture made");
	int last = ops;
	run(100);
	put(N, "new note");                                  /* HD2SAVE.BIN does not get these before the power goes */
	put(H, "home chosen later");
	power_cut();
	for (int i = 0; i < 4; ++i) {
		from(&disk);
		start(0);
		must(is(N, "new note") && is(P, "old set") && put_back < 1, "next start: the newer note stays");
		must(is(L, "chosen picture") && is(H, "home chosen later"), "next start: the chosen pictures stay");
		must(!ops, "next start: nothing is written before SpringBoard");
		run(i == 2 ? 5 : 300);
		must(is(H, "home chosen later"), "the home picture is not made again later");
		if (i == 2) power_cut(); else off();
	}
	from(&base);                                         /* one start without the storage */
	journaled = 0;
	start(0);
	must(is(N, "new note") && is(H, "home chosen later"), "start without storage: HD2SAVE.BIN went on and is used");
	put(N, "note of a start without storage");
	run(300);
	leo_save_tick(1);
	journaled = 1;
	from(&disk);
	start(0);
	must(is(N, "new note"), "with storage again: its own note, not the other one");
	if (find(H) >= 0) drop(find(H));                     /* iOS does that when one picture is chosen for both */
	off();
	from(&disk);
	start(0);
	run(300);
	must(find(H) < 0, "one picture for both screens stays that way");

	int cuts = 0;                                        /* the power goes at every single step of the first start */
	for (int at = 1; at <= last; ++at) {
		memcpy(card, keep, sizeof card);
		from(&base);
		if (start(at)) { must(0, "cut test ran through"); break; }
		power_cut();
		++cuts;
		from(&disk);
		start(0);
		int ok = is(N, "old note") && is(P, "old set") && is(L, "chosen picture") && same_picture(H, 40);
		if (!ok) printf("  cut at step %d\n", at);
		must(ok, "after a cut in the first start everything is moved over, nothing torn");
		power_cut();
		from(&disk);
		ok = is(N, "old note") && is(P, "old set") && is(L, "chosen picture") && same_picture(H, 40);
		must(ok, "and it is on the disk");
		put(N, "newest");
		start(0);
		must(is(N, "newest"), "after a cut: once is once");
	}
	printf("%d cuts in the first start, %d steps\n", cuts, last);

	memcpy(card, keep, sizeof card);                     /* the newer half is damaged */
	u32 *a = (u32 *)(card + 512), *b = (u32 *)(card + 512 * (1 + (sizeof card / 512 - 1) / 2));
	((unsigned char *)(a[1] > b[1] ? a : b))[520] ^= 1;
	from(&base);
	start(0);
	must(is(N, "older note"), "damaged newer half: the older one is taken");
	put(N, "mine");
	start(0);
	must(is(N, "mine"), "and only once");

	have_card = 0;                                       /* no save file, it comes later */
	from(&base);
	start(0);
	must(same_picture(L, 90) && same_picture(H, 40), "no save file: the two pictures");
	add("/private/var/mobile/Library/Notes", 040755);
	put(N, "mine");
	off();
	have_card = 1;
	memcpy(card, keep, sizeof card);
	from(&disk);
	start(0);
	must(is(N, "mine"), "a save file that comes later is not put back");
	run(300);
	from(&base);
	journaled = 0;
	start(0);
	must(is(N, "mine") && same_picture(L, 90), "but it is written, and used without storage");
	if (bad) printf("%d WRONG\n", bad); else printf("ALL OK\n");
	return bad != 0;
}
