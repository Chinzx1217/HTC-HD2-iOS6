/* Settings that survive a restart.
 *
 * The root file system is read-only; everything written goes to memory and is
 * lost. This keeps a copy of the user's settings in HD2SAVE.BIN, a file of a
 * fixed size in the root of the SD card, and puts it back at boot before the
 * kernel lets SpringBoard start (sysctl kern.leosave, bounded wait).
 *
 * HD2SAVE.BIN, in 512-byte sectors: 0 = boot counter, then two halves. Each
 * half is one header sector and the packed files. A save goes into the older
 * half and its header is written last, so an interrupted save changes nothing.
 * The boot counter protects against settings that stop the system: after two
 * boots that never settled the older half is used, after three none.
 */
#include "runtime_abi.h"
typedef struct { int sec, nsec; } Time;
typedef struct { int dev; unsigned short mode, nlink; leo_u64 ino; leo_u32 uid, gid; int rdev; Time atime, mtime, ctime, birth;
	leo_u64 size, blocks; int blksize; leo_u32 flags, gen; int spare; leo_u64 spares[2]; } Stat;
typedef struct { leo_u64 ino, seek; unsigned short reclen, namlen; unsigned char type; char name[1024]; } Dirent;
typedef struct { leo_u32 op, sector; unsigned char data[512]; } Request;
typedef struct { int result; leo_u32 sectors, starts; unsigned char data[512]; } Answer;
typedef struct { leo_u32 magic, sequence, packed, raw, check, spare; } Header;
typedef struct { leo_u32 magic, fails; } Boot;
typedef struct { leo_u32 mode, uid, gid, name, size; } Entry;
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern void *opendir(const char *);
extern Dirent *readdir(void *);
extern int closedir(void *), lstat(const char *, Stat *), mkdir(const char *, unsigned short), chmod(const char *, unsigned short);
extern int chown(const char *, leo_u32, leo_u32), lchown(const char *, leo_u32, leo_u32), rename(const char *, const char *);
extern int unlink(const char *), symlink(const char *, const char *);
extern long readlink(const char *, char *, leo_size);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern int fputs(const char *, LeoFILE *);
extern void *malloc(leo_size);
extern void free(void *);
extern unsigned long crc32(unsigned long, const unsigned char *, unsigned);
extern int compress2(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int);
extern int uncompress(unsigned char *, unsigned long *, const unsigned char *, unsigned long);
enum { OPEN, READ, WRITE, RESTORED };
enum { SAVE_MAGIC = 0x31564153, BOOT_MAGIC = 0x31544f42, RAW_MAX = 4 << 20, FILE_LIMIT = 1 << 20, PATH = 512,
	SCAN_TICKS = 5, REST_TICKS = 60, SETTLED_TICKS = 90, DEPTH = 3 };

static const char *const places[] = {
	"/private/var/mobile/Library/Preferences", "/private/var/preferences", "/private/var/db/timezone",
	"/private/var/mobile/Library/SpringBoard", "/private/var/mobile/Library/AddressBook", "/private/var/mobile/Library/Notes",
	"/private/var/mobile/Library/Calendar", "/private/var/mobile/Library/Safari", "/private/var/mobile/Library/Cookies",
	"/private/var/mobile/Library/Keyboard", "/private/var/mobile/Library/SMS", "/private/var/mobile/Library/CallHistory",
	"/private/var/mobile/Library/BulletinBoard",      /* notification settings; last = first to go if space runs out */
};
static Request request;
static Answer answer;
static leo_u32 half, sequence, saved_check, saved_signature, seen_signature, fails;
static int ready, settled;
static Time wallpaper[2];      /* pictures made by this program at boot are not settings */
static const char *const bitmaps[2] = { "LockBackground.cpbitmap", "HomeBackground.cpbitmap" };

/* one walk either adds up a signature (raw = 0) or packs the files */
typedef struct { unsigned char *raw; leo_u32 used, signature, files; int full; } Walk;

static int call(leo_u32 op, leo_u32 sector)
{
	leo_size n = sizeof answer;
	request.op = op;
	request.sector = sector;
	answer.result = -1;
	return sysctlbyname("kern.leosave", &answer, &n, &request, sizeof request) || n != sizeof answer ? -1 : answer.result;
}

static leo_u32 length(const char *s) { leo_u32 n = 0; while (s[n]) ++n; return n; }
static int ends(const char *s, const char *tail)
{
	leo_u32 a = length(s), b = length(tail), i = 0;
	if (a < b) return 0;
	while (i < b && s[a - b + i] == tail[i]) ++i;
	return i == b;
}
static int join(char *out, const char *a, const char *b)
{
	leo_u32 n = length(a), m = length(b);
	if (n + m + 2 > PATH) return 0;
	(void)memcpy(out, a, n);
	(void)memcpy(out + n, b, m + 1);
	return 1;
}

static void say(const char *what, leo_u32 a, leo_u32 b)
{
	char text[96];
	leo_u32 n = length(what);
	LeoFILE *console;
	(void)memcpy(text, what, n);
	for (int k = 0; k < 2; ++k) {
		leo_u32 v = k ? b : a, d = 1000000000;
		text[n++] = ' ';
		while (d > 1 && v / d == 0) d /= 10;
		for (; d; d /= 10) text[n++] = (char)('0' + v / d % 10);
	}
	text[n++] = '\n';
	text[n] = 0;
	console = fopen("/dev/console", "w");
	if (console) {
		(void)fputs(text, console);
		(void)fclose(console);
	}
}

static void one(Walk *w, const char *path, const Stat *s)
{
	leo_u32 kind = s->mode & 0170000, n = length(path) + 1, size = (leo_u32)s->size;
	if ((kind != 0100000 && kind != 0120000) || s->size > FILE_LIMIT || ends(path, "-shm") || ends(path, ".leo")) return;
	for (int i = 0; i < 2; ++i)
		if (ends(path, bitmaps[i]) && wallpaper[i].sec == s->mtime.sec && wallpaper[i].nsec == s->mtime.nsec) return;
	++w->files;
	if (!w->raw) {
		w->signature = (leo_u32)crc32(w->signature, (const unsigned char *)path, n);
		w->signature = (leo_u32)crc32(w->signature, (const unsigned char *)&s->mtime, sizeof s->mtime);
		w->signature = (leo_u32)crc32(w->signature, (const unsigned char *)&size, sizeof size);
		return;
	}
	if (w->used + sizeof(Entry) + n + size > RAW_MAX) { w->full = 1; return; }
	Entry e = { s->mode, s->uid, s->gid, n, size };
	unsigned char *at = w->raw + w->used;
	(void)memcpy(at, &e, sizeof e);
	(void)memcpy(at + sizeof e, path, n);
	at += sizeof e + n;
	if (kind == 0120000) {
		if (readlink(path, (char *)at, size) != (long)size) return;
	} else {
		LeoFILE *f = fopen(path, "rb");
		if (!f) return;
		leo_size got = fread(at, 1, size, f);
		(void)fclose(f);
		if (got != size) return;
	}
	w->used += sizeof e + n + size;
}

static void walk(Walk *w, const char *dir, int depth)
{
	static const char skip[] = "Thumbnails";
	void *d = opendir(dir);
	Dirent *e;
	if (!d) return;
	while ((e = readdir(d))) {
		char path[PATH], base[PATH];
		Stat s;
		if (e->name[0] == '.' || ends(e->name, skip) || !join(base, dir, "/") || !join(path, base, e->name) || lstat(path, &s)) continue;
		if ((s.mode & 0170000) != 0040000) one(w, path, &s);
		else if (depth) walk(w, path, depth - 1);
	}
	(void)closedir(d);
}

static leo_u32 look(Walk *w)
{
	for (unsigned i = 0; i < sizeof places / sizeof *places; ++i) walk(w, places[i], DEPTH);
	return w->signature;
}

/* half 0 or 1: its first sector */
static leo_u32 start_of(leo_u32 which, leo_u32 sectors) { return which ? 1 + (sectors - 1) / 2 : 1; }

static int put_file(const Entry *e, const char *path, const unsigned char *data)
{
	static const char *const old[] = { "-wal", "-shm", "-journal" };
	char other[PATH], dir[PATH];
	leo_u32 known = 0;
	for (unsigned i = 0; i < sizeof places / sizeof *places; ++i) {
		leo_u32 k = 0;
		while (places[i][k] && places[i][k] == path[k]) ++k;
		if (!places[i][k] && path[k] == '/') known = k;
	}
	if (!known) return 0;
	for (leo_u32 i = 0; path[i]; ++i) if (path[i] == '.' && path[i + 1] == '.' && path[i + 2] == '/') return 0;
	for (leo_u32 i = known; path[i]; ++i) {
		dir[0] = 0;
		if (path[i] != '/') continue;
		(void)memcpy(dir, path, i);
		dir[i] = 0;
		if (!mkdir(dir, 0755)) (void)chown(dir, e->uid, e->gid);
	}
	if (!join(other, path, ".leo")) return 0;
	(void)unlink(other);
	if ((e->mode & 0170000) == 0120000) {
		char target[PATH];
		if (e->size >= PATH) return 0;
		(void)memcpy(target, data, e->size);
		target[e->size] = 0;
		if (symlink(target, other)) return 0;
		(void)lchown(other, e->uid, e->gid);
	} else {
		LeoFILE *f = fopen(other, "wb");
		if (!f) return 0;
		int bad = fwrite(data, 1, e->size, f) != e->size;
		if (fclose(f) || bad) { (void)unlink(other); return 0; }
		(void)chown(other, e->uid, e->gid);
		(void)chmod(other, (unsigned short)(e->mode & 07777));
	}
	if (rename(other, path)) return 0;
	/* leftovers of the database that was here before must not be applied to this one */
	if (!ends(path, old[0]) && !ends(path, old[2]))
		for (int i = 0; i < 3; ++i) if (join(other, path, old[i])) (void)unlink(other);
	return 1;
}

static leo_u32 unpack(const Header *h, leo_u32 at)
{
	unsigned char *packed = malloc(h->packed + 512), *raw = malloc(h->raw);
	leo_u32 files = 0;
	unsigned long n = h->raw;
	if (packed && raw) {
		leo_u32 got = 0;
		while (got < h->packed && !call(READ, ++at)) {
			(void)memcpy(packed + got, answer.data, 512);
			got += 512;
		}
		if (got >= h->packed && !uncompress(raw, &n, packed, h->packed) && n == h->raw && (leo_u32)crc32(0, raw, h->raw) == h->check) {
			leo_u32 p = 0;
			while (p + sizeof(Entry) <= h->raw) {
				Entry e;
				(void)memcpy(&e, raw + p, sizeof e);
				p += sizeof e;
				if (e.name < 2 || e.name > PATH || e.name > h->raw - p || e.size > h->raw - p - e.name || raw[p + e.name - 1]) break;
				files += (leo_u32)put_file(&e, (const char *)raw + p, raw + p + e.name);
				p += e.name + e.size;
			}
		}
	}
	free(packed);
	free(raw);
	return files;
}

static void write_boot(leo_u32 value)
{
	Boot b = { BOOT_MAGIC, value };
	(void)memset(request.data, 0, 512);
	(void)memcpy(request.data, &b, sizeof b);
	(void)call(WRITE, 0);
}

int leo_save_restore(void)
{
	Header h[2];
	Boot boot;
	leo_u32 sectors, room, files = 0;
	int result = call(OPEN, 0), good[2];
	sectors = answer.sectors;
	if (result || sectors < 64) {
		say("leo-save: no HD2SAVE.BIN", (leo_u32)-result, sectors);
		(void)call(RESTORED, 0);
		return 0;
	}
	room = (sectors - 1) / 2 - 1;
	(void)call(READ, 0);
	(void)memcpy(&boot, answer.data, sizeof boot);
	fails = boot.magic == BOOT_MAGIC ? boot.fails : 0;
	for (leo_u32 i = 0; i < 2; ++i) {
		good[i] = !call(READ, start_of(i, sectors));
		(void)memcpy(&h[i], answer.data, sizeof h[i]);
		good[i] = good[i] && h[i].magic == SAVE_MAGIC && h[i].raw && h[i].raw <= RAW_MAX && h[i].packed && h[i].packed <= room * 512;
	}
	half = good[1] && (!good[0] || h[1].sequence > h[0].sequence);
	if (good[half]) {
		leo_u32 use = fails == 2 && good[!half] ? !half : half;
		sequence = h[half].sequence;
		write_boot(fails + 1);
		if (fails < 3) files = unpack(&h[use], start_of(use, sectors));
		if (files && use == half) saved_check = h[use].check;
	} else half = 1; /* nothing yet: the first save goes into half 0 */
	ready = 1;
	(void)call(RESTORED, 0);
	say("leo-save: files put back, boots that did not settle:", files, fails);
	return files != 0;
}

/* after the boot pictures were made: remember them, so that they are not taken for a choice of the user */
void leo_save_wallpapers(void)
{
	for (int i = 0; i < 2; ++i) {
		char path[PATH];
		Stat s;
		if (join(path, "/private/var/mobile/Library/SpringBoard/", bitmaps[i]) && !lstat(path, &s)) wallpaper[i] = s.mtime;
	}
}

static void save(leo_u32 signature)
{
	Walk w = { malloc(RAW_MAX), 0, 0, 0, 0 }, after = { 0, 0, 0, 0, 0 };
	unsigned char *packed = 0;
	if (!w.raw || call(OPEN, 0)) { free(w.raw); return; }
	leo_u32 sectors = answer.sectors, room = ((sectors - 1) / 2 - 1) * 512;
	(void)look(&w);
	leo_u32 check = (leo_u32)crc32(0, w.raw, w.used);
	if (look(&after) != signature) goto out;           /* changed while reading: later */
	if (check == saved_check) { saved_signature = signature; goto out; }
	unsigned long n = room;
	packed = malloc(room + 512);
	if (!packed || !w.used || compress2(packed, &n, w.raw, w.used, 1)) {
		saved_signature = signature;
		say("leo-save: too much to save, bytes files", w.used, w.files);
		goto out;
	}
	(void)memset(packed + n, 0, 512);
	leo_u32 target = !half, at = start_of(target, sectors);
	for (leo_u32 done = 0; done < n; done += 512) {
		(void)memcpy(request.data, packed + done, 512);
		if (call(WRITE, at + 1 + done / 512)) { say("leo-save: card error, sector", done / 512, 0); goto out; }
	}
	Header h = { SAVE_MAGIC, sequence + 1, (leo_u32)n, w.used, check, 0 };
	(void)memset(request.data, 0, 512);
	(void)memcpy(request.data, &h, sizeof h);
	if (call(WRITE, at)) goto out;
	half = target;
	++sequence;
	saved_check = check;
	saved_signature = signature;
	say(w.full ? "leo-save: saved, some files did not fit, files bytes:" : "leo-save: saved, files bytes:", w.files, (leo_u32)n);
out:
	free(packed);
	free(w.raw);
}

/* once a second; last = the system is going down */
void leo_save_tick(int last)
{
	static leo_u32 ticks, rest, starts;
	Walk w = { 0, 0, 0, 0, 0 };
	if (!ready) return;
	++ticks;
	if (rest) --rest;
	if (!settled && ticks % SETTLED_TICKS == 0 && !call(OPEN, 0)) {
		/* no SpringBoard restart during the last 90 seconds */
		if (answer.starts && answer.starts == starts) { settled = 1; write_boot(0); }
		starts = answer.starts;
	}
	if (last && settled == 0 && ticks > 20) write_boot(0); /* switched off by the user: the system worked */
	if (!last && ticks % SCAN_TICKS) return;
	leo_u32 now = look(&w);
	if (now != saved_signature && (last || (now == seen_signature && !rest && ticks > 30))) {
		save(now);
		rest = REST_TICKS;
	}
	seen_signature = now;
}
