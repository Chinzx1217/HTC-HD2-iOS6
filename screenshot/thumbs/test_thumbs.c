/* 16-bit thumbnails through the real engine, called as QuartzCore calls it. The helpers come from the library's own host_test.c. */
#define main host_main
#include "test/host_test.c"
#undef main
extern int hgl_thumbs;
enum { TW = 20, TH = 14, PAD = 6 };
static uint16_t raw[TH][TW + PAD];
static const uint8_t white[4] = { 255, 255, 255, 255 };
static int five(int v) { return (int) (v * 255 / 31.0 + 0.5); }

static unsigned short_texture(int type)
{
	unsigned t;
	F(98, void, int, unsigned *)(G, 1, &t);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t);
	F(195, void, unsigned, int)(G, 0x8A16, (int) sizeof(raw[0]));           /* rows longer than the picture, as in an .ithmb table */
	F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, TW, TH, 0, 0x80E1, (unsigned) type, raw);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2801, 0x2600);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2800, 0x2600);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2802, 0x812F);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2803, 0x812F);
	return t;
}
static int wrong(void)          /* pixels that differ from the 16-bit picture by more than one step, or are not opaque */
{
	int x, y, n = 0;
	for (y = 0; y < TH; y++) for (x = 0; x < TW; x++) {
		const uint8_t *p = px(x + 3, y + 2);
		int v = raw[y][x];
		n += abs(p[2] - five(v >> 10 & 31)) > 1 || abs(p[1] - five(v >> 5 & 31)) > 1 || abs(p[0] - five(v & 31)) > 1 || p[3] != 255;
	}
	return n;
}
static int untouched(int v) { int x, y, n = 0; for (y = 0; y < H; y++) for (x = 0; x < W * 4; x++) n += px(0, y)[x] != v; return !n; }

int main(void)
{
	hgl_share *s;
	unsigned p, t;
	int x, y;
	srand(5);
	hgl_fill_table(T);
	s = hgl_share_create();
	G = hgl_create(s, &hgl_soft);
	quiet = 1;
	for (y = 0; y < TH; y++) for (x = 0; x < TW + PAD; x++) raw[y][x] = (uint16_t) (rand() ^ rand() << 7);       /* the x bit is random too */
	raw[0][0] = 0x7C00; raw[0][1] = 0x03E0; raw[0][2] = 0x001F; raw[0][3] = 0x7FFF; raw[0][4] = 0x8000;
	target();
	p = make_program(1, "vec4(t%d.rgb, 1.)", "s0");
	ortho(p, W, H);
	texmat(p, 0, 1.0f / TW, 1.0f / TH, 0, 0);
	F(63, void, unsigned)(G, 0x0BE2);

	hgl_thumbs = 0;
	screen_fill(0xE4);
	t = short_texture(0x8034);
	OK(!strcmp(last_log, "gl: internal 0x1908 format 0x80e1 type 0x8034") || strstr(last_log, "0x8034"));
	quad(3, 2, TW, TH, white);
	hgl_flush(G);
	OK(untouched(0xE4) && fence_ok());
	printf("off: the picture is refused and nothing is drawn, as on the phone today: %s\n", untouched(0xE4) ? "yes" : "NO");

	hgl_thumbs = 1;
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t = short_texture(0x8034));
	quad(3, 2, TW, TH, white);
	hgl_flush(G);
	OK(wrong() == 0 && fence_ok());
	printf("on: %d of %d pixels wrong; red %02x%02x%02x green %02x%02x%02x blue %02x%02x%02x\n", wrong(), TW * TH, px(3, 2)[2], px(3, 2)[1], px(3, 2)[0],
	       px(4, 2)[2], px(4, 2)[1], px(4, 2)[0], px(5, 2)[2], px(5, 2)[1], px(5, 2)[0]);

	raw[5][7] = 0x7C1F;             /* a part is replaced later */
	F(307, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 7, 5, 1, 1, 0x80E1, 0x8034, &raw[5][7]);
	quad(3, 2, TW, TH, white);
	hgl_flush(G);
	OK(wrong() == 0 && px(10, 7)[2] == 255 && px(10, 7)[1] == 0);

	(void) short_texture(0x8366);   /* the other 16-bit way stays what it was */
	quad(3, 2, TW, TH, white);
	hgl_flush(G);
	OK(wrong() == 0 && fence_ok());
	printf("%d checks, %d failed\n", checks, bad);
	return bad != 0;
}
