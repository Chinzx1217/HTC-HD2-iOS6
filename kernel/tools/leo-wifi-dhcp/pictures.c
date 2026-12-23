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
 */
#include "runtime_abi.h"
extern int mkdir(const char *, unsigned short), chown(const char *, leo_u32, leo_u32), rename(const char *, const char *);
extern leo_size fwrite(const void *, leo_size, leo_size, LeoFILE *);
extern int fputs(const char *, LeoFILE *), access(const char *, int);
extern void *malloc(leo_size);
extern void free(void *);
extern leo_u32 notify_post(const char *);
extern int uncompress(unsigned char *, unsigned long *, const unsigned char *, unsigned long);
#define DIR "/private/var/mobile/Library/SpringBoard"
#define PICTURES "/Library/Wallpaper/iPhone/"
enum { W = 320, H = 480, ROW = 1 + 3 * W, FILE_MAX = 512 * 1024 };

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

static int install(const char *png, const char *temporary, const char *bitmap, unsigned char *file, unsigned char *rows)
{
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
		if (fwrite(line, 1, sizeof line, f) != sizeof line) bad = 12;
	}
	if (fwrite(trailer, 1, sizeof trailer, f) != sizeof trailer) bad = 12;
	if (fclose(f)) bad = 12;
	if (bad) return bad;
	(void)chown(temporary, 501, 501);
	return rename(temporary, bitmap) ? 13 : 0;
}

extern int leo_save_restore(void);
extern void leo_save_wallpapers(void);

void leo_wallpaper_install(void)
{
	unsigned char *file, *rows;
	int lock = 20, home = 20, late = !access(DIR "/LockBackground.cpbitmap", 0);
	if (!mkdir(DIR, 0755)) (void)chown(DIR, 501, 501);
	file = malloc(FILE_MAX);
	rows = malloc(ROW * H);
	if (file && rows) {
		/* home first: SpringBoard only makes its own when the lock screen one is missing */
		home = install(PICTURES "122~iphone.png", DIR "/.home", DIR "/HomeBackground.cpbitmap", file, rows);
		lock = install(PICTURES "1292~iphone.png", DIR "/.lock", DIR "/LockBackground.cpbitmap", file, rows);
	}
	free(file);
	free(rows);
	leo_save_wallpapers();
	(void)leo_save_restore(); /* a wallpaper chosen in Settings replaces these */
	LeoFILE *console = fopen("/dev/console", "w");
	if (console) {
		char text[] = "leo-wallpaper: home=00 lock=00 late=0\n";
		text[20] = (char)('0' + home / 10);
		text[21] = (char)('0' + home % 10);
		text[28] = (char)('0' + lock / 10);
		text[29] = (char)('0' + lock % 10);
		text[36] = (char)('0' + late);
		(void)fputs(text, console);
		(void)fclose(console);
	}
}

/* SpringBoard may have been faster: it then set the default wallpaper for both
 * screens, which deletes the home screen picture. Put it back once and tell
 * SpringBoard. Called once a second, only during the first minutes. */
void leo_wallpaper_tick(void)
{
	static unsigned ticks;
	unsigned char *file, *rows;
	if (ticks > 600) return;
	++ticks;
	if (access(DIR "/LockBackground.cpbitmap", 0) || !access(DIR "/HomeBackground.cpbitmap", 0)) return;
	ticks = 601;
	file = malloc(FILE_MAX);
	rows = malloc(ROW * H);
	if (file && rows && !install(PICTURES "122~iphone.png", DIR "/.home", DIR "/HomeBackground.cpbitmap", file, rows))
	{
		leo_save_wallpapers();
		(void)notify_post("com.apple.springboard.wallpaperchanged");
	}
	free(file);
	free(rows);
}
