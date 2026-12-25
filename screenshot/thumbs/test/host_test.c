/* PC test: calls the engine through the 914-slot table, as QuartzCore does, and compares with values worked out here on their own. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../engine/hgl.h"

static int bad, checks, quiet;
#define OK(x) do { checks++; if (!(x)) { if (bad++ < 40) printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
static char last_log[256];
void hgl_log(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(last_log, sizeof(last_log), fmt, ap);
	va_end(ap);
	if (!quiet) printf("  log: %s\n", last_log);
}
static unsigned reports[8], report_a, report_b;
void hgl_report(unsigned kind, unsigned a, unsigned b) { reports[kind & 7]++; report_a = a; report_b = b; }
static int missing(void) { hgl_stats.missing++; return 0; }
void *hgl_missing(unsigned slot) { (void) slot; return (void *) (size_t) missing; }

static void *T[HGL_SLOTS + 2];
static hgl_context *G;
#define F(slot, ret, ...) ((ret (*)(void *, ##__VA_ARGS__)) (size_t) T[slot])
typedef struct { float pos[4], uv[3][2], normal[3]; uint8_t c0[4], c1[4]; uint8_t pad[4]; } V;       /* CA::OGL::Vertex: 64 bytes */
typedef char v_size[sizeof(V) == 64 && offsetof(V, uv) == 0x10 && offsetof(V, c0) == 0x34 && offsetof(V, c1) == 0x38 ? 1 : -1];

/* ---- shader texts in the shape QuartzCore writes them */
static void vertex_text(char *o, int units, int color)
{
	int i;
	o += sprintf(o, "uniform highp mat4 vertex_matrix;\nuniform highp vec4 texmat0, texmat1, texmat2;\nattribute highp vec4 vertex_position;\n"
	             "attribute lowp vec4 vertex_color0, vertex_color1;\nattribute highp vec2 vertex_texcoord0, vertex_texcoord1, vertex_texcoord2;\n");
	if (color) o += sprintf(o, "varying lowp vec4 color0;\n");
	for (i = 0; i < units; i++) o += sprintf(o, "varying highp vec2 texcoord%d_0;\n", i);
	o += sprintf(o, "\nvoid main() {\n  gl_Position = vertex_matrix * vertex_position;\n");
	if (color) o += sprintf(o, "  color0 = vertex_color0;\n  color1 = vertex_color1;\n");
	for (i = 0; i < units; i++) o += sprintf(o, "  texcoord%d_0 = vertex_texcoord%d * texmat%d.xy + texmat%d.zw;\n", i, i, i, i);
	sprintf(o, "}\n");
}
static void fragment_text(char *o, int units, const char *swz, const char *expr)
{
	int i;
	o += sprintf(o, "uniform lowp vec4 function_arg;\nuniform lowp vec4 color_matrix[5];\n");
	for (i = 0; i < units; i++) o += sprintf(o, "uniform lowp sampler2D texture%d;\n", i);
	o += sprintf(o, "varying lowp vec4 color0;\n");
	for (i = 0; i < units; i++) o += sprintf(o, "varying highp vec2 texcoord%d_0;\n", i);
	o += sprintf(o, "\nvoid main(void) {\n");
	for (i = 0; i < units; i++) {
		o += sprintf(o, "  lowp vec4 %c%d = texture2D(texture%d, texcoord%d_0);\n", swz ? 't' : 's', i, i, i);
		if (swz) { o += sprintf(o, "  lowp vec4 s%d = ", i); o += sprintf(o, swz, i); o += sprintf(o, ";\n"); }
	}
	sprintf(o, "  gl_FragData[0] = %s;\n}\n", expr);
}
static const struct { const char *e; int p, units; } EX[] = {
	{ "color0", 0, 0 }, { "s0", 1, 1 }, { "color0 * s0", 2, 1 }, { "color0 * s0 * s1.a", 3, 2 }, { "color0 * s0 * (1.0 - s1.a)", 4, 2 },
	{ "mix(s1, s0, color0.a)", 5, 2 }, { "mix(color0, s0, function_arg.x)", 6, 1 }, { "mix(color0 * s0.a, s0, function_arg.x)", 7, 1 },
	{ "mix(s1, s0, s2.a)", 8, 3 }, { "color0 * s0.a", 9, 1 }, { "color0 * (1.0 - s0.a)", 10, 1 }, { "scaleAlpha(s0, color0, function_arg.x)", 11, 1 },
	{ "color0 * color1.a", 12, 0 }, { "mix(s1, s2, s0.a)", 13, 3 }, { "mixLin(s1, s2, vec4(s0.a))", -1, 3 }, { "mixLin(s1, s2, s0.rgbg)", -1, 3 },
	{ "vec4(s0.rgb + color0.rgb*s0.a, s0.a)", 19, 1 }, { "vec4(s0.rgb - color0.rgb*s0.a, s0.a)", 20, 1 }, { "colorMonochrome(s0, color0, function_arg)", 21, 1 },
	{ "vec4(vec3(dot(s0.rgb, vec3(.2125, .7154, .0721))), s0.a)", 22, 1 }, { "colorMatrix4x4Bias(s0)", 25, 1 },
	{ "vec4(s0.r * color_matrix[0] + s0.g * color_matrix[1] + s0.b * color_matrix[2], s0.a)", 23, 1 },
	{ "vec4(s0.r * color_matrix[0] + s0.g * color_matrix[1] + s0.b * color_matrix[2] + s0.a * color_matrix[3], s0.a)", 24, 1 }, { "specular(s0)", -1, 1 },
	{ "blendLight(s0*color0, s1*color1)", -1, 2 },
};
#define NEX (int) (sizeof(EX) / sizeof(EX[0]))

static unsigned make_program(int units, const char *swz, const char *expr)
{
	static const char *names[] = { "vertex_position", "vertex_color0", "vertex_color1", "vertex_texcoord0", "vertex_texcoord1", "vertex_texcoord2", "vertex_normal" };
	char v[4000], f[4000];
	const char *part[2];
	int len[2], i;
	unsigned p, s[2];
	vertex_text(v, units, 1);
	fragment_text(f, units, swz, expr);
	s[0] = F(594, unsigned, unsigned)(G, 0x8B31);
	s[1] = F(594, unsigned, unsigned)(G, 0x8B30);
	part[0] = v; F(595, void, unsigned, int, const char **, const int *)(G, s[0], 1, part, 0);
	part[0] = f; part[1] = f + 30; len[0] = 30; len[1] = -1;                                /* in two pieces */
	F(595, void, unsigned, int, const char **, const int *)(G, s[1], 2, part, len);
	F(596, void, unsigned)(G, s[0]); F(596, void, unsigned)(G, s[1]);
	p = F(597, unsigned)(G);
	F(598, void, unsigned, unsigned)(G, p, s[0]); F(598, void, unsigned, unsigned)(G, p, s[1]);
	for (i = 0; i < 7; i++) F(630, void, unsigned, unsigned, const char *)(G, p, (unsigned) i, names[i]);
	F(599, void, unsigned)(G, p);
	F(591, void, unsigned)(G, s[0]); F(591, void, unsigned)(G, s[1]);
	F(600, void, unsigned)(G, p);
	for (i = 0; i < units; i++) {
		char n[20];
		sprintf(n, "texture%d", i);
		F(606, void, int, int)(G, F(625, int, unsigned, const char *)(G, p, n), i);
	}
	return p;
}

/* pixel coordinates to clip space, as CoreAnimation's matrix; column by column */
static void ortho(unsigned p, float w, float h)
{
	float m[16] = { 0 };
	m[0] = 2 / w; m[5] = 2 / h; m[10] = 1; m[12] = -1; m[13] = -1; m[15] = 1;
	F(620, void, int, int, unsigned char, const float *)(G, F(625, int, unsigned, const char *)(G, p, "vertex_matrix"), 1, 0, m);
}
static void texmat(unsigned p, int n, float a, float b, float c, float d)
{
	float v[4]; char s[20];
	v[0] = a; v[1] = b; v[2] = c; v[3] = d;
	sprintf(s, "texmat%d", n);
	F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, s), 1, v);
}
static void arrays(const V *v)
{
	int i;
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 0, 4, 0x1406, 0, 64, v->pos);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 1, 4, 0x1401, 1, 64, v->c0);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 2, 4, 0x1401, 1, 64, v->c1);
	for (i = 0; i < 3; i++) F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 3 + (unsigned) i, 2, 0x1406, 0, 64, v->uv[i]);
	for (i = 0; i < 6; i++) F(512, void, unsigned)(G, (unsigned) i);
}
static void quad(float x, float y, float w, float h, const uint8_t *c)
{
	static V v[4];
	static const uint16_t ix[6] = { 0, 1, 2, 2, 3, 0 };
	int i, k;
	memset(v, 0, sizeof(v));
	for (i = 0; i < 4; i++) {
		float a = i == 1 || i == 2, b = i >= 2;
		v[i].pos[0] = x + a * w; v[i].pos[1] = y + b * h; v[i].pos[3] = 1;
		for (k = 0; k < 3; k++) { v[i].uv[k][0] = a * w; v[i].uv[k][1] = b * h; }
		memcpy(v[i].c0, c, 4);
		memcpy(v[i].c1, "\11\22\33\231", 4);          /* its a: 153 */
	}
	arrays(v);
	F(67, void, unsigned, int, unsigned, const void *)(G, 4, 6, 0x1403, ix);
	memset(v, 0xee, sizeof(v));             /* the engine must have taken what it needs */
}

/* ---- a target with a fence around it */
#define W 40
#define H 30
#define STRIDE 256                      /* 64 pixels: hgl_align.c leaves it alone; that file has align_test.c */
#define FENCE 512
static uint8_t memory[FENCE + STRIDE * H + FENCE];
static struct hgl_image screen;
static int released;
static void screen_release(struct hgl_image *i) { (void) i; released++; }
static uint8_t *px(int x, int y) { return memory + FENCE + y * STRIDE + x * 4; }
static void screen_fill(int v)
{
	memset(memory, 0xA5, sizeof(memory));
	for (int y = 0; y < H; y++) for (int x = 0; x < W * 4; x++) px(0, y)[x] = v < 0 ? (uint8_t) (rand() >> 3) : (uint8_t) v;
}
static int fence_ok(void)
{
	int i, y;
	for (i = 0; i < FENCE; i++) if (memory[i] != 0xA5 || memory[sizeof(memory) - 1 - (size_t) i] != 0xA5) return 0;
	for (y = 0; y < H; y++) for (i = W * 4; i < STRIDE; i++) if (px(0, y)[i] != 0xA5) return 0;
	return 1;
}
static unsigned target(void)
{
	unsigned t, f;
	memset(&screen, 0, sizeof(screen));
	screen.refs = 1; screen.kind = HD2GL_IOSURFACE; screen.id = 77; screen.format = HD2GL_BGRA8; screen.w = W; screen.h = H; screen.stride = STRIDE;
	screen.base = memory + FENCE; screen.bytes = STRIDE * H; screen.release = screen_release;
	F(98, void, int, unsigned *)(G, 1, &t);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t);
	OK(hgl_bind_image(G, 0x0DE1, &screen) == 0);
	F(674, void, int, unsigned *)(G, 1, &f);
	F(672, void, unsigned, unsigned)(G, 0x8D40, f);
	F(677, void, unsigned, unsigned, unsigned, unsigned, int)(G, 0x8D40, 0x8CE0, 0x0DE1, t, 0);
	F(335, void, int, int, int, int)(G, 0, 0, W, H);
	return t;
}
static unsigned texture(int unit, int w, int h, unsigned format, const uint8_t *data, int nearest)
{
	unsigned t;
	F(342, void, unsigned)(G, 0x84C0 + (unsigned) unit);
	F(98, void, int, unsigned *)(G, 1, &t);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t);
	F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, w, h, 0, format, 0x1401, data);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2801, nearest ? 0x2600 : 0x2601);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2800, nearest ? 0x2600 : 0x2601);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2802, 0x812F);
	F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2803, 0x812F);
	F(342, void, unsigned)(G, 0x84C0);
	return t;
}
static int near_byte(double want, int have) { want = want < 0 ? 0 : want > 1 ? 1 : want; return fabs(want * 255 - have) <= 1.01; }
static double mixd(double a, double b, double t) { return a * (1 - t) + b * t; }

static void test_recognise(void)
{
	struct hgl_shader_info o;
	char v[4000], f[4000];
	static const char *swz[] = { "vec4(t%d.rgb, 1.)", "t%d.yxwz", "vec4(t%d.yxw, 1.)", "t%d.zyxw", "vec4(t%d.zyx, 1.)", "vec4(0., 0., 0., t%d.a)", 0, "vec4(t%d.r)", "vec4(t%d.a)" };
	int i;
	for (i = 0; i < NEX; i++) {
		vertex_text(v, EX[i].units, 1);
		fragment_text(f, EX[i].units, 0, EX[i].e);
		hgl_recognise(v, f, &o);
		OK(o.program == EX[i].p);
		OK(o.program >= 0 || o.why[0]);
		OK(o.special.on == (EX[i].p < 0 && !strstr(EX[i].e, "blendLight")));     /* that one without its function: refused */
	}
	for (i = 0; i < 9; i++) if (swz[i]) {
		vertex_text(v, 2, 1); fragment_text(f, 2, swz[i], "color0 * s0 * s1.a");
		hgl_recognise(v, f, &o);
		OK(o.program == 3 && o.swizzle[0] == i + 1 && o.swizzle[1] == i + 1);
	}
	fragment_text(f, 1, 0, "color0 * s0 * s1.a"); hgl_recognise(v, f, &o); OK(o.program < 0);          /* s1 is not there */
	fragment_text(f, 1, 0, "s0"); strcpy(strrchr(f, '}'), "  gl_FragData[0] = s0 * 0.5;\n}\n"); hgl_recognise(v, f, &o); OK(o.program < 0);
	fragment_text(f, 1, 0, "s0"); hgl_recognise("void main () {\n  gl_Position = vertex_matrix * vertex_position;\n  texcoord0 = t0;\n}\n", f, &o); OK(o.program < 0);
	hgl_recognise(0, f, &o); OK(o.program < 0);
	hgl_recognise("", "", &o); OK(o.program < 0);
}

static void test_clear_and_color(void)
{
	static const uint8_t half[4] = { 100, 50, 0, 128 };
	uint8_t before[H][W][4];
	unsigned p, t = target();
	int x, y, k;
	screen_fill(-1);
	for (y = 0; y < H; y++) memcpy(before[y], px(0, y), W * 4);
	F(12, void, float, float, float, float)(G, 1, 0.5f, 0, 1);
	F(72, void, unsigned)(G, 0x0C11);
	F(251, void, int, int, int, int)(G, 5, 3, 20, 100);             /* larger than the target */
	F(10, void, unsigned)(G, 0x4000);
	OK(memcmp(px(5, 3), before[3][5], 4) == 0);                      /* nothing before the flush */
	F(90, void)(G);
	for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
		static const uint8_t c[4] = { 0, 128, 255, 255 };
		OK(!memcmp(px(x, y), x >= 5 && x < 25 && y >= 3 ? c : before[y][x], 4));
	}
	F(63, void, unsigned)(G, 0x0C11);
	/* half transparent, on every pixel exactly once, also along the diagonal; a second one next to it without a gap */
	p = make_program(0, 0, "color0");
	ortho(p, W, H);
	F(72, void, unsigned)(G, 0x0BE2);
	F(7, void, unsigned, unsigned)(G, 1, 0x0303);
	for (k = 0; k < 6; k++) {
		static const float cut[6] = { 17, 16.5f, 13.25f, 21.999f, 0.5f, 20 };
		screen_fill(-1);
		for (y = 0; y < H; y++) memcpy(before[y], px(0, y), W * 4);
		quad(0, 0, cut[k], H, half);
		quad(cut[k], 0, W - cut[k], H, half);
		F(89, void)(G);
		for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
			double a = 1 - 128 / 255.;
			OK(near_byte(0 + before[y][x][0] / 255. * a, px(x, y)[0]) && near_byte(50 / 255. + before[y][x][1] / 255. * a, px(x, y)[1]) &&
			   near_byte(100 / 255. + before[y][x][2] / 255. * a, px(x, y)[2]) && near_byte(128 / 255. + before[y][x][3] / 255. * a, px(x, y)[3]));
		}
	}
	F(63, void, unsigned)(G, 0x0BE2);
	/* the viewport moves and cuts */
	screen_fill(0);
	F(335, void, int, int, int, int)(G, 10, 5, 20, 10);
	quad(-50, -50, 200, 200, half);
	F(335, void, int, int, int, int)(G, 0, 0, W, H);
	F(90, void)(G);
	for (y = 0; y < H; y++) for (x = 0; x < W; x++) OK((px(x, y)[3] == 128) == (x >= 10 && x < 30 && y >= 5 && y < 15));
	/* strip and fan */
	for (k = 5; k <= 6; k++) {
		V v[4];
		memset(v, 0, sizeof(v));
		for (x = 0; x < 4; x++) {
			int right = k == 5 ? x & 1 : x == 1 || x == 2;
			v[x].pos[0] = right ? 30 : 4; v[x].pos[1] = x >= 2 ? 20 : 2; v[x].pos[3] = 1; v[x].c0[0] = v[x].c0[3] = 255;
		}
		screen_fill(0);
		arrays(v);
		F(65, void, unsigned, int, int)(G, (unsigned) k, 0, 4);
		F(90, void)(G);
		for (y = 0; y < H; y++) for (x = 0; x < W; x++) OK((px(x, y)[2] == 255) == (x >= 4 && x < 30 && y >= 2 && y < 20));
	}
	OK(fence_ok());
	OK(F(102, unsigned)(G) == 0);
	F(59, void, int, unsigned *)(G, 1, &t);
	OK(released == 1);
}

static void test_textures(void)
{
	enum { TW = 13, TH = 9 };
	uint8_t src[TH][64], rgba[TH][TW][4], white[4] = { 255, 255, 255, 255 };
	unsigned p, t0;
	int x, y, k;
	target();
	p = make_program(1, 0, "s0");
	ortho(p, W, H);
	texmat(p, 0, 1.f / TW, 1.f / TH, 0, 0);
	for (y = 0; y < TH; y++) for (x = 0; x < 64; x++) src[y][x] = (uint8_t) (rand() >> 4);
	for (k = 0; k < 2; k++) {               /* nearest, then linear: 1 : 1 both must copy */
		F(195, void, unsigned, int)(G, 0x8A16, 64);
		t0 = texture(0, TW, TH, 0x80E1, src[0], !k);
		screen_fill(0);
		quad(7, 11, TW, TH, white);
		F(90, void)(G);
		for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
			int in = x >= 7 && x < 7 + TW && y >= 11 && y < 11 + TH;
			OK(!memcmp(px(x, y), in ? &src[y - 11][(x - 7) * 4] : (const uint8_t *) "\0\0\0\0", 4));
		}
		/* a change after the draw must not reach the earlier draw */
		screen_fill(0);
		quad(0, 0, TW, TH, white);
		F(195, void, unsigned, int)(G, 0x8A16, 4);
		F(307, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 2, 3, 1, 1, 0x80E1, 0x1401, "\1\2\3\4");
		quad(20, 0, TW, TH, white);
		F(59, void, int, unsigned *)(G, 1, &t0);                   /* gone, but still to be drawn */
		F(90, void)(G);
		OK(!memcmp(px(2, 3), &src[3][8], 4) && !memcmp(px(22, 3), "\1\2\3\4", 4) && !memcmp(px(23, 3), &src[3][12], 4));
	}
	/* the other order of colours, rows without a gap */
	F(195, void, unsigned, int)(G, 0x8A16, 0);
	for (y = 0; y < TH; y++) for (x = 0; x < TW * 4; x++) rgba[y][x / 4][x % 4] = (uint8_t) (rand() >> 4);
	texture(0, TW, TH, 0x1908, rgba[0][0], 1);
	quad(0, 0, TW, TH, white);
	F(90, void)(G);
	for (y = 0; y < TH; y++) for (x = 0; x < TW; x++) OK(px(x, y)[2] == rgba[y][x][0] && px(x, y)[1] == rgba[y][x][1] && px(x, y)[0] == rgba[y][x][2] && px(x, y)[3] == rgba[y][x][3]);
	/* twice as large, linear: against the formula */
	texture(0, TW, TH, 0x1908, rgba[0][0], 0);
	texmat(p, 0, .5f / TW, .5f / TH, 0, 0);
	quad(0, 0, 2 * TW, 2 * TH, white);
	F(90, void)(G);
	for (y = 0; y < 2 * TH; y++) for (x = 0; x < 2 * TW; x++) for (k = 0; k < 4; k++) {
		double u = (x + .5) / 2 - .5, v = (y + .5) / 2 - .5;
		int a = (int) floor(u), b = (int) floor(v), a0 = a < 0 ? 0 : a, a1 = a + 1 < TW ? a + 1 : TW - 1, b0 = b < 0 ? 0 : b, b1 = b + 1 < TH ? b + 1 : TH - 1;
		double w = mixd(mixd(rgba[b0][a0][k], rgba[b0][a1][k], u - a), mixd(rgba[b1][a0][k], rgba[b1][a1][k], u - a), v - b);
		OK(near_byte(w / 255, px(x, y)[k == 3 ? 3 : 2 - k]));
	}
	/* drawing from the target itself is refused and does no harm */
	OK(F(102, unsigned)(G) == 0);
	OK(fence_ok());
}

/* the smaller copies of a picture: each level has its own colour */
static void test_levels(void)
{
	static uint8_t one[64 * 64 * 4];
	static const uint8_t white[4] = { 255, 255, 255, 255 };
	static const struct { float w; int level; } SIZE[] = { { 64, 0 }, { 32, 1 }, { 16, 2 }, { 8, 3 }, { 4, 4 }, { 2, 5 }, { 1, 6 }, { 24, 1 }, { 20, 2 }, { 6, 3 } };
	static const uint16_t ix[18] = { 0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4, 8, 9, 10, 10, 11, 8 };
	static V v[12];
	unsigned p, t0, before;
	int i, k, pass;
	target();
	p = make_program(1, 0, "s0");
	ortho(p, W, H);
	memset(one, 10, sizeof(one));
	F(195, void, unsigned, int)(G, 0x8A16, 0);
	t0 = texture(0, 64, 64, 0x80E1, one, 0);
	for (i = 1; i < 7; i++) {
		memset(one, 10 + 30 * i, sizeof(one));
		F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, i, 0x1908, 64 >> i, 64 >> i, 0, 0x80E1, 0x1401, one);
	}
	/* one of a wrong size changes nothing */
	F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 2, 0x1908, 17, 16, 0, 0x80E1, 0x1401, one);
	for (pass = 0; pass < 2; pass++) {      /* without mipmaps asked for: always the big one */
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2801, pass ? 0x2703 : 0x2601);
		for (i = 0; i < (int) (sizeof(SIZE) / sizeof(SIZE[0])); i++) {
			screen_fill(0);
			texmat(p, 0, 1 / SIZE[i].w, 1 / SIZE[i].w, 0, 0);
			quad(0, 0, SIZE[i].w, SIZE[i].w, white);
			F(90, void)(G);
			OK(px(0, 0)[0] == 10 + 30 * (pass ? SIZE[i].level : 0));
		}
	}
	/* one call: a strip whose picture is squeezed one way only, a piece from a single place, and one of another size: two commands */
	memset(v, 0, sizeof(v));
	for (i = 0; i < 12; i++) {
		int a = i % 4 == 1 || i % 4 == 2, b = i % 4 >= 2, q = i / 4;
		v[i].pos[0] = (float) (q * 12 + a * (q == 0 ? 8 : 10)); v[i].pos[1] = (float) (b * (q == 2 ? 16 : 20)); v[i].pos[3] = 1;
		v[i].uv[0][0] = q == 0 ? (float) a : q == 1 ? .5f : a * 10 / 16.f; v[i].uv[0][1] = q == 2 ? (float) b : .5f;
		memcpy(v[i].c0, white, 4);
	}
	screen_fill(0);
	texmat(p, 0, 1, 1, 0, 0);
	arrays(v);
	before = hgl_stats.draws;
	F(67, void, unsigned, int, unsigned, const void *)(G, 4, 18, 0x1403, ix);
	OK(hgl_stats.draws == before + 2);
	F(90, void)(G);
	for (k = 0; k < 4; k++) OK(px(3, 3)[k] == 100 && px(15, 10)[k] == 100 && px(27, 10)[k] == 70);
	/* a new big picture: the old small ones are gone; deleted while still to be drawn */
	memset(one, 200, sizeof(one));
	texmat(p, 0, 1 / 8.f, 1 / 8.f, 0, 0);
	quad(0, 0, 8, 8, white);
	F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, 64, 64, 0, 0x80E1, 0x1401, one);
	quad(10, 0, 8, 8, white);
	F(59, void, int, unsigned *)(G, 1, &t0);
	F(90, void)(G);
	OK(px(3, 3)[0] == 100 && px(13, 3)[0] == 200);
	OK(F(102, unsigned)(G) == 0);
	OK(fence_ok());
}

/* every program, with every way of blending QuartzCore's ten factors allow, on random pictures */
static void test_programs(void)
{
	static const unsigned gl[10] = { 0, 1, 0x300, 0x301, 0x306, 0x307, 0x302, 0x303, 0x304, 0x305 };
	uint8_t tex[3][H][W][4], before[H][W][4], c[4];
	float arg[4] = { .3f, .6f, 0, 0 }, m[20], mm[5][4];
	int e, x, y, k, i, round = 0;
	target();
	for (i = 0; i < 3; i++) {
		for (y = 0; y < H; y++) for (x = 0; x < W * 4; x++) tex[i][y][x / 4][x % 4] = (uint8_t) (rand() >> 4);
		texture(i, W, H, 0x1908, tex[i][0][0], 1);
	}
	for (e = 0; e < NEX; e++) {
		unsigned p;
		if (EX[e].p < 0) continue;
		p = make_program(EX[e].units, 0, EX[e].e);
		ortho(p, W, H);
		for (i = 0; i < EX[e].units; i++) texmat(p, i, 1.f / W, 1.f / H, 0, 0);
		F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, "function_arg"), 1, arg);
		for (i = 0; i < 20; i++) m[i] = (float) (rand() % 1000) / 600 - .5f;
		memset(mm, 0, sizeof(mm));
		if (EX[e].p == 25) { memcpy(mm, m, 80); F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, "color_matrix"), 5, m); }
		else {
			for (i = 0; i < 12; i++) mm[i / 3][i % 3] = m[i];
			F(612, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, "color_matrix"), EX[e].p == 23 ? 3 : 4, m);
		}
		for (round = 0; round < 12; round++) {
			int sf = round < 10 ? round : rand() % 10, df = rand() % 10;
			screen_fill(-1);
			for (y = 0; y < H; y++) memcpy(before[y], px(0, y), W * 4);
			for (k = 0; k < 4; k++) c[k] = (uint8_t) (rand() >> 4);
			F(72, void, unsigned)(G, 0x0BE2);
			F(7, void, unsigned, unsigned)(G, gl[sf], gl[df]);
			quad(0, 0, W, H, c);
			F(90, void)(G);
			for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
				double s[3][4], col[4], o[4], d[4], g[2], l;
				for (k = 0; k < 4; k++) { for (i = 0; i < 3; i++) s[i][k] = tex[i][y][x][k] / 255.; col[k] = c[k] / 255.; d[k] = before[y][x][k == 3 ? 3 : 2 - k] / 255.; }
				l = .2125 * s[0][0] + .7154 * s[0][1] + .0721 * s[0][2];
				for (k = 0; k < 4; k++) {
					switch (EX[e].p) {
					case 0: o[k] = col[k]; break;
					case 1: o[k] = s[0][k]; break;
					case 2: o[k] = col[k] * s[0][k]; break;
					case 3: o[k] = col[k] * s[0][k] * s[1][3]; break;
					case 4: o[k] = col[k] * s[0][k] * (1 - s[1][3]); break;
					case 5: o[k] = mixd(s[1][k], s[0][k], col[3]); break;
					case 6: o[k] = mixd(col[k], s[0][k], arg[0]); break;
					case 7: o[k] = mixd(col[k] * s[0][3], s[0][k], arg[0]); break;
					case 8: o[k] = mixd(s[1][k], s[0][k], s[2][3]); break;
					case 9: o[k] = col[k] * s[0][3]; break;
					case 10: o[k] = col[k] * (1 - s[0][3]); break;
					case 11: o[k] = fmin(col[k], col[3]) * s[0][3] * arg[0]; break;
					case 12: o[k] = col[k] * 153 / 255.; break;
					case 21: o[k] = mixd(s[0][k], (k == 3 ? s[0][3] : l + arg[0] * s[0][3]) * col[k], arg[1]); break;
					case 23: o[k] = k == 3 ? s[0][3] : s[0][0] * mm[0][k] + s[0][1] * mm[1][k] + s[0][2] * mm[2][k]; break;
					case 24: o[k] = k == 3 ? s[0][3] : s[0][0] * mm[0][k] + s[0][1] * mm[1][k] + s[0][2] * mm[2][k] + s[0][3] * mm[3][k]; break;
					case 25: {
						double z = fmax(s[0][3], 1e-5), all[4];
						for (i = 0; i < 4; i++) all[i] = s[0][0] / z * mm[0][i] + s[0][1] / z * mm[1][i] + s[0][2] / z * mm[2][i] + s[0][3] * mm[3][i] + mm[4][i];
						o[k] = k == 3 ? all[3] : all[k] * all[3]; break;
					}
					case 13: o[k] = mixd(s[1][k], s[2][k], s[0][3]); break;
					case 19: o[k] = k == 3 ? s[0][3] : s[0][k] + col[k] * s[0][3]; break;
					case 20: o[k] = k == 3 ? s[0][3] : s[0][k] - col[k] * s[0][3]; break;
					default: o[k] = k == 3 ? s[0][3] : l;
					}
					o[k] = o[k] < 0 ? 0 : o[k] > 1 ? 1 : o[k];
				}
				for (k = 0; k < 4; k++) {
					for (i = 0; i < 2; i++) switch (i ? df : sf) {
					case 0: g[i] = 0; break;
					case 1: g[i] = 1; break;
					case 2: g[i] = o[k]; break;
					case 3: g[i] = 1 - o[k]; break;
					case 4: g[i] = d[k]; break;
					case 5: g[i] = 1 - d[k]; break;
					case 6: g[i] = o[3]; break;
					case 7: g[i] = 1 - o[3]; break;
					case 8: g[i] = d[3]; break;
					default: g[i] = 1 - d[3];
					}
					OK(near_byte(o[k] * g[0] + d[k] * g[1], px(x, y)[k == 3 ? 3 : 2 - k]));
				}
			}
		}
		F(63, void, unsigned)(G, 0x0BE2);
		F(591, void, unsigned)(G, p);
	}
	OK(F(102, unsigned)(G) == 0);
	OK(fence_ok());
}

/* The fixed programs for making smaller and blurring. Their texts are put together here from what the disassembled files say; the engine
   knows them by a sum, so a wrong letter here shows up as "not recognised". Values: the sum over the taps, worked out on its own */
static const struct { int kind, taps, names; int tap[8][2]; } TAPS[] = {
	{ 0, 4, 4, { { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } }, { 1, 6, 6, { { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 } } },
	{ 2, 7, 7, { { -4, 3 }, { -3, 2 }, { -2, 1 }, { 0, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } },
	{ 3, 4, 8, { { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 } } }, { 3, 6, 8, { { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 } } },
	{ 3, 8, 8, { { -4, 3 }, { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } },
};
static void taps_text(char *v, char *f, int n)
{
	int k = TAPS[n].kind, i, j, from = (TAPS[n].names - TAPS[n].taps) / 2;
	v += sprintf(v, "uniform highp mat4 vertex_matrix;\nuniform highp vec4 texmat0;\nuniform highp vec2 offset0, offset1, offset2, offset3;\nvoid main() {\n"
	             "highp vec2 t0 = vertex_texcoord0 * texmat0.xy + texmat0.zw;\ngl_Position = vertex_matrix * vertex_position;\n");
	for (i = 0; i < TAPS[n].names; i++) {
		int at = k == 0 ? i + 1 : k == 1 ? (i < 3 ? i - 3 : i - 2) : k == 2 ? (i == 3 ? 0 : i < 3 ? i - 4 : i - 2) : (i < 4 ? i - 4 : i - 3);
		if (at) v += sprintf(v, "texcoord%d = t0 %c offset%d * texmat0.xy;\n", i, at < 0 ? '-' : '+', abs(at) - 1); else v += sprintf(v, "texcoord%d = t0;\n", i);
	}
	sprintf(v, "}\n");
	f += sprintf(f, "uniform lowp sampler2D texture0;\nuniform mediump vec4 weight;\nvoid main () {\nlowp vec4 ");
	for (i = 0; i < TAPS[n].taps; i++) f += sprintf(f, "q%d%s", i + from, i + 1 < TAPS[n].taps ? ", " : ";\n");
	if (k < 2) f += sprintf(f, "mediump vec4 acc;\n");
	for (i = 0; i < TAPS[n].taps; i++) f += sprintf(f, "q%d = texture2D(texture0, texcoord%d);\n", i + from, i + from);
	if (k >= 2) f += sprintf(f, "mediump vec4 acc;\n");
	if (k == 0) for (i = 0; i < 4; i++) f += sprintf(f, "acc %s= q%d * weight.%c;\n", i ? "+" : "", i, "xyzw"[i]);
	if (k == 1) for (i = 0; i < 3; i++) f += sprintf(f, "acc %s= (q%d + q%d) * weight.%c;\n", i ? "+" : "", 2 - i, 3 + i, "xyz"[i]);
	if (k == 2) { f += sprintf(f, "acc = q3 * weight.x;\n"); for (i = 0; i < 6; i++) f += sprintf(f, "acc += q%d * weight.%c;\n", i & 1 ? 4 + i / 2 : 2 - i / 2, "yzw"[i / 2]); }
	if (k == 3) for (j = 0; j < TAPS[n].taps; j++) f += sprintf(f, "acc %s= q%d * weight.%c;\n", j ? "+" : "", j & 1 ? 4 + j / 2 : 3 - j / 2, "xyzw"[j / 2]);
	sprintf(f, "gl_FragData[0] = acc;\n}\n");
}
static void test_taps(void)
{
	static const char *names[2] = { "vertex_position", "vertex_texcoord0" };
	uint8_t tex[H][W][4], c[4] = { 255, 255, 255, 255 };
	int n, x, y, k, i;
	target();
	for (y = 0; y < H; y++) for (x = 0; x < W * 4; x++) tex[y][x / 4][x % 4] = (uint8_t) (rand() >> 4);
	texture(0, W, H, 0x1908, tex[0][0], 1);
	for (n = 0; n < 6; n++) {
		char v[2000], f[2000], s[20];
		const char *t[1];
		float w[4], o[4][2];
		unsigned p = F(597, unsigned)(G), q;
		struct hgl_shader_info info;
		taps_text(v, f, n);
		hgl_recognise(v, f, &info);
		OK(info.program == (TAPS[n].taps == 4 ? 28 : TAPS[n].taps == 6 ? 29 : TAPS[n].taps == 7 ? 31 : 34));
		q = F(594, unsigned, unsigned)(G, 0x8B31); t[0] = v; F(595, void, unsigned, int, const char **, const int *)(G, q, 1, t, 0); F(598, void, unsigned, unsigned)(G, p, q);
		q = F(594, unsigned, unsigned)(G, 0x8B30); t[0] = f; F(595, void, unsigned, int, const char **, const int *)(G, q, 1, t, 0); F(598, void, unsigned, unsigned)(G, p, q);
		F(630, void, unsigned, unsigned, const char *)(G, p, 0, names[0]); F(630, void, unsigned, unsigned, const char *)(G, p, 3, names[1]);
		F(599, void, unsigned)(G, p); F(600, void, unsigned)(G, p);
		ortho(p, W, H); texmat(p, 0, 1.f / W, 1.f / H, 0, 0);
		for (i = 0; i < 4; i++) {
			w[i] = (float) (rand() % 100) / 400; o[i][0] = (float) (rand() % 5); o[i][1] = (float) (rand() % 5);      /* whole texels */
			sprintf(s, "offset%d", i);
			F(611, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, s), 1, o[i]);
		}
		if (TAPS[n].kind == 1) F(612, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, "weight"), 1, w);
		else F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, "weight"), 1, w);
		screen_fill(0);
		quad(0, 0, W, H, c);
		F(90, void)(G);
		for (y = 0; y < H; y++) for (x = 0; x < W; x++) for (k = 0; k < 4; k++) {
			double sum = 0;
			for (i = 0; i < TAPS[n].taps; i++) {
				int a = TAPS[n].tap[i][0], g = a < 0 ? -1 : 1, b = a ? abs(a) - 1 : 0, xx = x + (a ? g * (int) o[b][0] : 0), yy = y + (a ? g * (int) o[b][1] : 0);
				xx = xx < 0 ? 0 : xx >= W ? W - 1 : xx; yy = yy < 0 ? 0 : yy >= H ? H - 1 : yy;
				sum += tex[yy][xx][k] / 255. * w[TAPS[n].tap[i][1]];
			}
			OK(near_byte(sum, px(x, y)[k == 3 ? 3 : 2 - k]));
		}
		f[strlen(f) - 5] = '!';
		hgl_recognise(v, f, &info); OK(info.program < 0);
	}
	OK(F(102, unsigned)(G) == 0);
	OK(fence_ok());
}

/* what a hostile caller could send: changed lists must be refused, or be drawn without leaving the surfaces */
static uint8_t *kept; static uint32_t kept_bytes; static struct hgl_image *kept_image[HD2GL_MAX_SURFACES];
static int keep(const void *l, uint32_t n, struct hgl_image *const *im)
{
	free(kept);
	kept = (uint8_t *) malloc(n); memcpy(kept, l, n); kept_bytes = n;
	memcpy(kept_image, im, ((const struct hd2gl_list *) l)->surfaces * sizeof(*im));
	return 5;                               /* "the GPU did not finish": the engine has to draw it itself */
}
static uint32_t access_of; static uint32_t size_of;
static uint32_t give(void *who, uint32_t kind, uint32_t id, uint32_t *a) { (void) who; (void) kind; (void) id; *a = access_of; return size_of; }
static void test_check(void)
{
	static const struct hgl_backend broken = { "test", keep, hgl_soft_image };
	uint8_t c[4] = { 255, 0, 0, 255 }, pic[16 * 16 * 4], *m;
	struct hd2gl_view v;
	uint32_t at;
	int i, r, refused = 0, drawn = 0;
	hgl_share *s = hgl_share_create();
	hgl_context *old = G;
	unsigned p;
	quiet = 1;
	G = hgl_create(s, &broken);
	target();
	memset(pic, 0x80, sizeof(pic));
	texture(0, 16, 16, 0x80E1, pic, 0);
	p = make_program(1, 0, "color0 * s0");
	ortho(p, W, H);
	texmat(p, 0, 1 / 16.f, 1 / 16.f, 0, 0);
	screen_fill(0);
	F(12, void, float, float, float, float)(G, 0, 0, 1, 1);
	F(10, void, unsigned)(G, 0x4000);
	quad(3, 3, 16, 16, c);
	F(90, void)(G);
	OK(px(4, 4)[2] == 0x80 && px(0, 0)[0] == 255);                 /* drawn by the CPU after the GPU's failure */
	OK(hgl_stats.failed == 1);
	access_of = 3; size_of = STRIDE * H;
	OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 0);
	access_of = 1; OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 22);
	access_of = 2; OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 28);
	access_of = 3; size_of = STRIDE * (H - 1) + W * 4 - 1; OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 13);
	size_of++; OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 0);
	size_of = 0; OK(hd2gl_check(kept, kept_bytes, give, 0, &v, &at) == 13);
	OK(hd2gl_check(kept, kept_bytes - 1, give, 0, &v, &at) == 4);
	OK(hd2gl_check(kept, 8, give, 0, &v, &at) == 1);
	for (i = 0; i < 40000; i++) {
		/* exactly as large as the list, so that a read behind its end has a chance to be noticed */
		uint32_t n = kept_bytes, k, changes = 1 + (uint32_t) rand() % 3;
		static const uint32_t odd[] = { 0, 1, 0xff, 0x7fffffff, 0x80000000u, 0xffffffffu, 0x7f800000, 2048, 65535, 64 };
		m = (uint8_t *) malloc(n);
		memcpy(m, kept, n);
		for (k = 0; k < changes; k++) {
			uint32_t w = ((uint32_t) rand() * 32768u + (uint32_t) rand()) % (i & 1 ? 250 : n);
			if (rand() & 1) m[w] = (uint8_t) rand(); else { w &= ~3u; if (w + 4 <= n) memcpy(m + w, &odd[rand() % 10], 4); }
		}
		r = hgl_soft_submit(m, n, kept_image);
		if (r) refused++; else drawn++;
		free(m);
	}
	/* a changed stride may use the gap at the end of the rows, which belongs to the surface; nothing in front of it or behind it */
	for (i = 0; i < FENCE; i++) OK(memory[i] == 0xA5 && memory[sizeof(memory) - 1 - (size_t) i] == 0xA5);
	OK(refused > 1000 && drawn > 1000);
	printf("changed lists: %d refused, %d drawn, nothing outside the surface\n", refused, drawn);
	hgl_destroy(G);
	hgl_share_destroy(s);
	G = old;
	quiet = 0;
}

static void test_odd_calls(void)
{
	uint8_t c[4] = { 1, 2, 3, 4 };
	unsigned before = hgl_stats.skipped, p, t;
	int i, v[2] = { 0, 0 };
	V bad_v[3];
	quiet = 1;
	t = target();
	p = make_program(1, 0, "sin(s0)");              /* not one of ours: skipped, and said so */
	quad(0, 0, 5, 5, c);
	OK(hgl_stats.skipped == before + 1 && strstr(last_log, "sin(s0)"));
	p = make_program(1, 0, "s0");
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t);    /* its own target as texture */
	quad(0, 0, 5, 5, c);
	OK(hgl_stats.skipped == before + 2);
	OK(F(625, int, unsigned, const char *)(G, p, "blend_color") == -1 && F(625, int, unsigned, const char *)(G, p, "texmat") == -1);
	F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, 100000, 5, 0, 0x80E1, 0x1401, 0);
	OK(F(102, unsigned)(G) == 0x501 && F(102, unsigned)(G) == 0);
	F(307, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, W - 1, 0, 2, 1, 0x80E1, 0x1401, c);
	OK(F(102, unsigned)(G) == 0x501);
	F(56, void, unsigned, int, int, int, int, int, int, int)(G, 0x0DE1, 0, 0, 0, 0, 0, 5, 5);
	OK(F(102, unsigned)(G) == 0x502);
	/* corners behind the eye, not a number, endless: no crash, nothing outside */
	p = make_program(0, 0, "color0");
	ortho(p, W, H);
	for (i = 0; i < 20000; i++) {
		static const float odd[] = { 0, -1, 1, 1e30f, -1e30f, 1e-30f, 20, 1e7f };
		int a, k;
		memset(bad_v, 0, sizeof(bad_v));
		for (a = 0; a < 3; a++) for (k = 0; k < 4; k++) bad_v[a].pos[k] = rand() % 3 ? (float) (rand() % 80 - 40) : odd[rand() % 8];
		if (i % 100 == 0) bad_v[i / 100 % 3].pos[i / 300 % 4] = i & 1 ? NAN : INFINITY;
		arrays(bad_v);
		F(65, void, unsigned, int, int)(G, 4, 0, 3);
	}
	F(90, void)(G);
	OK(fence_ok());
	/* more draws than a list holds */
	screen_fill(0);
	for (i = 0; i < 3000; i++) { c[0] = 255; quad((float) (i % W), (float) (i / W % H), 1, 1, c); }
	F(90, void)(G);
	for (i = 0; i < W * H; i++) OK(px(i % W, i / W)[2] == 255);
	F(104, void, unsigned, int *)(G, 0x0D3A, v); OK(v[0] == 2048 && v[1] == 2048);
	OK(strstr(F(117, const char *, unsigned)(G, 0x1F03), "npot") && strstr(F(117, const char *, unsigned)(G, 0x1F03), "fetch") && F(117, const char *, unsigned)(G, 0x8A1E));
	i = (int) hgl_stats.missing;
	F(902, int, int, int)(G, 0, 0); F(0, int)(G);
	OK((int) hgl_stats.missing == i + 2);
	quiet = 0;
}

/* a "GPU" that draws as the CPU does, or wrongly, or not at all */
static int odd, odd_calls;
static int odd_submit(const void *list, uint32_t bytes, struct hgl_image *const *im)
{
	uint32_t i;
	odd_calls++;
	if (odd == 1) return -5;
	i = (uint32_t) hgl_soft_submit(list, bytes, im);
	if (!i && odd > 1) for (i = 0; i < (uint32_t) odd; i++) ((uint8_t *) im[0]->base)[i * 1280 + 40] ^= 0x7f;
	return 0;
}
static const struct hgl_backend odd_gpu = { "odd", odd_submit, hgl_soft_image };
static void test_watch(void)
{
	static uint8_t big[1280 * 480] __attribute__((aligned(4096))), should[1280 * 480];   /* a screen begins a page */
	static struct hgl_image im;
	struct hgl_image *was = &screen;
	uint8_t c[4] = { 10, 200, 90, 255 };
	hgl_context *g = G;
	hgl_share *s = hgl_share_create();
	unsigned t, f, p;
	int i, pass;
	(void) was;
	quiet = 1;
	for (pass = 0; pass < 6; pass++) {      /* right; some pixels off; every line; black; wrong; not drawn */
		hgl_watch_reset();
		memset(reports, 0, sizeof(reports));
		odd = pass == 1 ? 20 : pass == 5 ? 1 : 0; odd_calls = 0;
		hgl_break = pass == 3 ? HGL_BREAK_BLACK : pass == 4 ? HGL_BREAK_WRONG : 0;
		G = hgl_create(s, &odd_gpu);
		memset(&im, 0, sizeof(im));
		im.refs = 2; im.kind = HD2GL_IOSURFACE; im.id = 9; im.format = HD2GL_BGRA8; im.w = 320; im.h = 480; im.stride = 1280; im.base = big; im.bytes = sizeof(big); im.release = screen_release;
		F(98, void, int, unsigned *)(G, 1, &t);
		F(5, void, unsigned, unsigned)(G, 0x0DE1, t);
		OK(hgl_bind_image(G, 0x0DE1, &im) == 0);
		F(674, void, int, unsigned *)(G, 1, &f);
		F(672, void, unsigned, unsigned)(G, 0x8D40, f);
		F(677, void, unsigned, unsigned, unsigned, unsigned, int)(G, 0x8D40, 0x8CE0, 0x0DE1, t, 0);
		F(335, void, int, int, int, int)(G, 0, 0, 320, 480);
		p = make_program(0, 0, "color0");
		ortho(p, 320, 480);
		memset(big, 0, sizeof(big));
		for (i = 0; i < 3; i++) { quad(0, 0, 320, 480, c); hgl_flush(G); }
		OK(pass > 2 || (reports[HGL_REPORT_GOOD] == 3 && report_a == 0));         /* one colour only: right, but nothing on the screen yet */
		for (i = 0; i < (pass ? 20 : 130); i++) { quad(0, 0, 320, 480, c); quad(10, 10, 100, 100, (const uint8_t *) "\377\0\0\377"); hgl_flush(G); }
		if (pass < 2) OK(reports[HGL_REPORT_GOOD] >= 6 && report_a == 1 && !reports[HGL_REPORT_WRONG] && odd_calls == (pass ? 23 : 133));
		if (pass == 0) memcpy(should, big, sizeof(big));
		if (pass == 3 || pass == 4) OK(reports[HGL_REPORT_WRONG] == 1 && !reports[HGL_REPORT_GOOD] && odd_calls == 1);
		if (pass == 5) OK(reports[HGL_REPORT_FAILED] == 1 && !reports[HGL_REPORT_GOOD] && odd_calls == 3);
		if (pass != 1) OK(!memcmp(big, should, sizeof(big)));
		hgl_destroy(G);
	}
	/* something the engine does not know */
	memset(reports, 0, sizeof(reports));
	hgl_break = odd = 0;
	G = g;
	target();
	p = make_program(1, 0, "s0 * s0");
	texture(0, 4, 4, 0x1908, should, 0);
	quad(0, 0, 4, 4, c);
	hgl_flush(G);
	OK(reports[HGL_REPORT_UNKNOWN] == 0);           /* left out and said so; the engine goes on */
	for (i = 0; i < 200; i++) {                     /* one missing among others that are drawn, for as long as it likes */
		F(600, void, unsigned)(G, p); quad(0, 0, 4, 4, c);
		if (!i) t = make_program(0, 0, "color0"); else F(600, void, unsigned)(G, t);
		quad(0, 0, 4, 4, c); hgl_flush(G);
	}
	OK(reports[HGL_REPORT_UNKNOWN] == 0);
	F(600, void, unsigned)(G, p);
	for (i = 0; i < 59; i++) { quad(0, 0, 4, 4, c); hgl_flush(G); }
	OK(reports[HGL_REPORT_UNKNOWN] == 0);
	for (i = 0; i < 100; i++) { quad(0, 0, 4, 4, c); hgl_flush(G); }
	OK(reports[HGL_REPORT_UNKNOWN] == 1);           /* most of the picture is missing, 60 frames long: told once */
	hgl_share_destroy(s);
	quiet = 0;
}

static void test_guard(void)
{
	const char *f = "guard.tmp";
	int i;
	FILE *q;
	quiet = 1;
	remove(f);
	OK(hgl_guard_begin("no/such/folder/x") == 0);
	OK((q = fopen(f, "wb")) != 0); if (q) { fputc('1', q); fclose(q); }
	OK(hgl_guard_begin(f) == 0);            /* left behind by a start that did not get through */
	OK((q = fopen(f, "wb")) != 0); if (q) fclose(q);
	OK(hgl_guard_begin(f) == 0);            /* empty: died while writing */
	remove(f);
	OK(hgl_guard_begin(f) == 1);
	OK((q = fopen(f, "rb")) != 0); if (q) fclose(q);
	for (i = 0; i < HGL_GUARD_FRAMES - 1; i++) hgl_guard_frame();
	OK((q = fopen(f, "rb")) != 0); if (q) fclose(q);
	hgl_guard_frame();
	OK((q = fopen(f, "rb")) == 0); if (q) fclose(q);
	hgl_guard_frame();
	quiet = 0;
}

#define RUN(f) do { clock_t t0 = clock(); f(); printf("%-22s %6.2f s\n", #f, (double) (clock() - t0) / CLOCKS_PER_SEC); fflush(stdout); } while (0)
int main(void)
{
	hgl_share *s;
	srand(1);
	T[HGL_SLOTS] = T[HGL_SLOTS + 1] = (void *) 0x1234;
	hgl_fill_table(T);
	OK(T[HGL_SLOTS] == (void *) 0x1234);
	s = hgl_share_create();
	G = hgl_create(s, &hgl_soft);
	RUN(test_recognise);
	RUN(test_clear_and_color);
	RUN(test_textures);
	RUN(test_levels);
	RUN(test_programs);
	RUN(test_taps);
	RUN(test_odd_calls);
	RUN(test_check);
	RUN(test_watch);
	RUN(test_guard);
	hgl_destroy(G);
	hgl_share_destroy(s);
	printf("%d checks, %d failed; %u draws, %u lists\n", checks, bad, hgl_stats.draws, hgl_stats.flushes);
	return bad != 0;
}
