/* Separate lock and home screen wallpapers.
 *
 * SpringBoard keeps the chosen pictures in ~/Library/SpringBoard as CPBitmap
 * files and makes them from the default wallpaper when they are missing. The
 * root file system is read-only, so they are missing at every boot. This writes
 * both before SpringBoard looks, from two pictures of the wallpaper folder.
 *
 * CPBitmap (AppSupport, _CPBitmapCreateImagesFromData): the rows, 32-byte
 * aligned, then u32 property list size, width, height, format (0 = BGRX, 8 bits
 * each), number of images, magic.
 * The pictures are 320x480 RGB PNG files, 8 bits, not interlaced.
 *
 * Next to each there is a small one, *Thumbnail.jpg (read by content, so a PNG file will do). Settings shows them, and
 * SpringBoardUI compares them after a choice: equal files = one picture for both screens, it then deletes the home ones.
 */
#include "runtime_abi.h"
extern int mkdir(const char *, unsigned short), chown(const char *, leo_u32, leo_u32), rename(const char *, const char *);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern int fputs(const char *, LeoFILE *), access(const char *, int);
extern void *malloc(leo_size);
extern void free(void *);
extern leo_u32 notify_post(const char *);
extern int uncompress(unsigned char *, unsigned long *, const unsigned char *, unsigned long);
extern int compress2(unsigned char *, unsigned long *, const unsigned char *, unsigned long, int);
extern unsigned long crc32(unsigned long, const unsigned char *, unsigned);
#define DIR "/private/var/mobile/Library/SpringBoard"
#define PICTURES "/Library/Wallpaper/iPhone/"
enum { W = 320, H = 480, ROW = 1 + 3 * W, FILE_MAX = 512 * 1024 };
enum { SMALL_W = 103, SMALL_H = 154, SMALL_ROW = 1 + 3 * SMALL_W, SMALL_RAW = SMALL_ROW * SMALL_H, SMALL_MAX = SMALL_RAW + 1024 };
typedef struct { leo_u32 size, sum; unsigned char png[SMALL_MAX]; } Small;   /* sum = crc32 of the big file */

static leo_u32 be32(const unsigned char *p) { return (leo_u32)p[0] << 24 | (leo_u32)p[1] << 16 | (leo_u32)p[2] << 8 | p[3]; }
static int distance(int v) { return v < 0 ? -v : v; }

/* file[] becomes the joined IDAT data; returns 0 = rows decoded */
static int decode(unsigned char *file, leo_size size, unsigned char *rows)
{
	leo_size at = 8, packed = 0;
	unsigned long out = ROW * H;
	if (size < 33 || be32(file + 12) != 0x49484452 || be32(file + 16) != W || be32(file + 20) != H || be32(file + 24) != 0x08020000 || file[28]) return 1;
	while (at + 12 <= size) {
		leo_u32 n = be32(file + at), type = be32(file + at + 4);
		if (n > size - at - 12) return 2;
		if (type == 0x49444154) { /* IDAT, always moved towards the start */
			for (leo_u32 i = 0; i < n; ++i) file[packed + i] = file[at + 8 + i];
			packed += n;
		}
		at += 12 + n;
	}
	if (uncompress(rows, &out, file, packed) || out != ROW * H) return 3;
	for (int y = 0; y < H; ++y) {
		unsigned char *r = rows + y * ROW + 1, filter = r[-1];
		const unsigned char *u = r - ROW;
		if (filter > 4) return 4;
		for (int i = 0; i < 3 * W; ++i) {
			int a = i >= 3 ? r[i - 3] : 0, b = y ? u[i] : 0, c = y && i >= 3 ? u[i - 3] : 0, add = 0;
			if (filter == 1) add = a;
			else if (filter == 2) add = b;
			else if (filter == 3) add = (a + b) / 2;
			else if (filter == 4) {
				int pa = distance(b - c), pb = distance(a - c), pc = distance(a + b - 2 * c);
				add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
			}
			r[i] = (unsigned char)(r[i] + add);
		}
	}
	return 0;
}

static void put32(unsigned char *p, leo_u32 v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static unsigned char *chunk(unsigned char *p, leo_u32 type, leo_u32 n) /* its n bytes are at p + 8 already */
{
	put32(p, n);
	put32(p + 4, type);
	put32(p + 8 + n, (leo_u32)crc32(0, p + 4, n + 4));
	return p + 12 + n;
}

/* the small picture as a PNG file in memory; uses raw[SMALL_RAW] */
static void shrink(const unsigned char *rows, unsigned char *raw, Small *s)
{
	static const unsigned char head[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 }, form[5] = { 8, 2, 0, 0, 0 };
	unsigned long n = SMALL_MAX - 64;
	for (unsigned y = 0; y < SMALL_H; ++y) { /* the mean of 3 x 3 */
		*raw++ = 0;
		for (unsigned i = 0; i < 3 * SMALL_W; ++i) {
			const unsigned char *from = rows + y * H / SMALL_H * ROW + 1 + i / 3 * W / SMALL_W * 3 + i % 3;
			unsigned sum = 0;
			for (unsigned k = 0; k < 9; ++k) sum += from[k / 3 * ROW + k % 3 * 3];
			*raw++ = (unsigned char)(sum / 9);
		}
	}
	raw -= SMALL_RAW;
	(void)memcpy(s->png, head, 8);
	put32(s->png + 16, SMALL_W);
	put32(s->png + 20, SMALL_H);
	(void)memcpy(s->png + 24, form, 5);
	unsigned char *p = chunk(s->png + 8, 0x49484452, 13);
	s->size = 0;
	if (compress2(p + 8, &n, raw, SMALL_RAW, 6)) return;
	p = chunk(p, 0x49444154, (leo_u32)n);
	s->size = (leo_u32)(chunk(p, 0x49454e44, 0) - s->png);
}

static void put_small(const Small *s, const char *temporary, const char *path)
{
	LeoFILE *f = s->size ? fopen(temporary, "wb") : 0;
	if (!f) return;
	int bad = fwrite(s->png, 1, s->size, f) != s->size;
	if (fclose(f) || bad) return;
	(void)chown(temporary, 501, 501);
	(void)rename(temporary, path);
}

static int install(const char *png, const char *temporary, const char *bitmap, unsigned char *file, unsigned char *rows, Small *small)
{
	leo_u32 sum = 0;
	static const leo_u32 trailer[6] = { 0, W, H, 0, 1, 0xcba43291 };
	static unsigned char line[4 * W];
	LeoFILE *f = fopen(png, "rb");
	if (!f) return 10;
	leo_size size = fread(file, 1, FILE_MAX, f);
	(void)fclose(f);
	int bad = decode(file, size, rows);
	if (bad) return bad;
	f = fopen(temporary, "wb");
	if (!f) return 11;
	for (int y = 0; y < H; ++y) {
		const unsigned char *r = rows + y * ROW + 1;
		for (int x = 0; x < W; ++x) {
			line[4 * x] = r[3 * x + 2];
			line[4 * x + 1] = r[3 * x + 1];
			line[4 * x + 2] = r[3 * x];
			line[4 * x + 3] = 255;
		}
		sum = (leo_u32)crc32(sum, line, sizeof line);
		if (fwrite(line, 1, sizeof line, f) != sizeof line) bad = 12;
	}
	if (fwrite(trailer, 1, sizeof trailer, f) != sizeof trailer) bad = 12;
	if (fclose(f)) bad = 12;
	if (bad) return bad;
	small->sum = (leo_u32)crc32(sum, (const unsigned char *)trailer, sizeof trailer);
	shrink(rows, file, small);
	(void)chown(temporary, 501, 501);
	return rename(temporary, bitmap) ? 13 : 0;
}

extern int leo_save_restore(void), leo_save_kept(void);
static int kept;
static leo_u32 lock_sum;               /* of the lock screen file as made here, and as SpringBoard makes it from default.png */
extern void leo_save_wallpapers(int which);   /* bit 0 lock, 1 home */
extern int leo_save_release(void);
extern int leo_save_one_picture(void), unlink(const char *);
extern int leo_save_boot_picture(int);

/* 1 = the lock screen file is the one that SpringBoard makes from the default picture: nobody chose it */
static int lock_is_default(void)
{
	static const leo_u32 trailer[6] = { 0, W, H, 0, 1, 0xcba43291 };
	unsigned char *file = malloc(FILE_MAX), *rows = malloc(ROW * H), line[4 * W];
	leo_u32 want = 0, sum = 0;
	leo_size n = 0;
	int same = 0;
	LeoFILE *f = file && rows ? fopen(PICTURES "1292~iphone.png", "rb") : 0;
	if (f) {
		n = fread(file, 1, FILE_MAX, f);
		(void)fclose(f);
	}
	if (n && !decode(file, n, rows) && (f = fopen(DIR "/LockBackground.cpbitmap", "rb"))) {
		for (int y = 0; y < H; ++y) {
			const unsigned char *r = rows + y * ROW + 1;
			for (int x = 0; x < W; ++x) {
				line[4 * x] = r[3 * x + 2];
				line[4 * x + 1] = r[3 * x + 1];
				line[4 * x + 2] = r[3 * x];
				line[4 * x + 3] = 255;
			}
			want = (leo_u32)crc32(want, line, sizeof line);
		}
		want = (leo_u32)crc32(want, (const unsigned char *)trailer, sizeof trailer);
		while ((n = fread(file, 1, FILE_MAX, f)) > 0) sum = (leo_u32)crc32(sum, file, (unsigned)n);
		(void)fclose(f);
		same = sum == want;
	}
	free(file);
	free(rows);
	return same;
}

static void tell(void) { (void)notify_post("com.apple.springboard.wallpaperchanged"); }
static int again;                      /* seconds until SpringBoard is told a second time: at the first time it may not have been listening yet */

void leo_wallpaper_install(void)
{
	unsigned char *file, *rows;
	Small *small;
	int lock = 20, home = 20, late = !access(DIR "/LockBackground.cpbitmap", 0);
	kept = late && leo_save_kept(); /* permanent storage: made at an earlier start, or chosen since */
	if (!mkdir(DIR, 0755)) (void)chown(DIR, 501, 501);
	if (!kept && !leo_save_kept()) {   /* this program was started again, or new storage lost its power in the first start: as at the first start */
		(void)unlink(DIR "/LockBackground.cpbitmap");
		(void)unlink(DIR "/HomeBackground.cpbitmap");
	}
	file = malloc(FILE_MAX);
	rows = malloc(ROW * H);
	small = malloc(2 * sizeof *small);
	if (file && rows && small && !kept) {
		/* before the settings: these take a while, SpringBoard does not wait for ever, and what it sees first must be right.
		 * Home first: SpringBoard only makes its own when the lock screen one is missing */
		if (access(DIR "/HomeBackground.cpbitmap", 0))
			home = install(PICTURES "122~iphone.png", DIR "/.home", DIR "/HomeBackground.cpbitmap", file, rows, small + 1);
		if (access(DIR "/LockBackground.cpbitmap", 0))
			lock = install(PICTURES "1292~iphone.png", DIR "/.lock", DIR "/LockBackground.cpbitmap", file, rows, small);
		if (!lock) lock_sum = small[0].sum;
	}
	free(file);
	free(rows);
	if (!kept) leo_save_wallpapers((!lock) | (!home) << 1);
	(void)leo_save_restore(); /* a picture that the user has chosen replaces the one made here */
	if (leo_save_one_picture()) lock_sum = 0;      /* the home file is missing on purpose */
	int behind = leo_save_release(), own = 0;
	if (behind || (late && !kept)) {        /* late: SpringBoard was even faster than this program, or this one was started again */
		tell();
		again = 30;
	}
	/* a lock screen file that is there, but is not a choice: it must not be saved as one. With one picture for both screens it is left alone */
	if (!kept && !leo_save_boot_picture(0) && !leo_save_one_picture() && (own = lock_is_default())) leo_save_wallpapers(1);
	if (!kept) { /* the small pictures of those that were not replaced */
		if (!lock && leo_save_boot_picture(0)) put_small(small, DIR "/.lock", DIR "/LockBackgroundThumbnail.jpg");
		if (!home && leo_save_boot_picture(1)) put_small(small + 1, DIR "/.home", DIR "/HomeBackgroundThumbnail.jpg");
	}
	free(small);
	LeoFILE *console = fopen("/dev/console", "w");
	if (console) {
		char text[] = "leo-wallpaper: home=00 lock=00 late=0 behind=0 default=0\n";
		text[20] = (char)('0' + home / 10);
		text[21] = (char)('0' + home % 10);
		text[28] = (char)('0' + lock / 10);
		text[29] = (char)('0' + lock % 10);
		text[36] = (char)('0' + late);
		text[45] = (char)('0' + behind);
		text[55] = (char)('0' + own);
		(void)fputs(text, console);
		(void)fclose(console);
	}
}

/* SpringBoard may have been faster: it then set the default wallpaper for both
 * screens, which deletes the home screen picture. Put it back once and tell
 * SpringBoard. The user can delete it too, with "Set Both": then the lock screen
 * has another picture. Called once a second, only during the first minutes. */
static int springboard_was_faster(unsigned char *file, leo_size size)
{
	LeoFILE *f = fopen(DIR "/LockBackground.cpbitmap", "rb");
	leo_u32 sum = 0;
	leo_size n;
	if (!f) return 0;
	while ((n = fread(file, 1, size, f)) > 0) sum = (leo_u32)crc32(sum, file, (unsigned)n);
	(void)fclose(f);
	return sum == lock_sum;
}
void leo_wallpaper_tick(void)
{
	static unsigned ticks;
	unsigned char *file, *rows;
	Small *small;
	if (again && !--again) tell();
	if (ticks > 600 || kept) return;
	++ticks;
	if (access(DIR "/LockBackground.cpbitmap", 0) || !access(DIR "/HomeBackground.cpbitmap", 0)) return;
	ticks = 601;
	file = malloc(FILE_MAX);
	rows = malloc(ROW * H);
	small = malloc(sizeof *small);
	if (file && rows && small && springboard_was_faster(file, FILE_MAX) && !install(PICTURES "122~iphone.png", DIR "/.home", DIR "/HomeBackground.cpbitmap", file, rows, small))
	{
		put_small(small, DIR "/.home", DIR "/HomeBackgroundThumbnail.jpg");
		leo_save_wallpapers(3);
		(void)notify_post("com.apple.springboard.wallpaperchanged");
	}
	free(small);
	free(file);
	free(rows);
}
