/*
 * hd2gltest: the first piece on the phone or in the emulator, away from backboardd. Loads our GLEngine by path, makes a context the
 * way EAGLContext does, draws into an IOSurface of its own (never the screen) and compares every pixel.
 *   HD2_GL=soft hd2gltest /path/to/GLEngine
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#define W 64
#define H 48
static void *T[914], *T2[914];
static void *G;
static int bad;
#define F(slot, ret, ...) ((ret (*)(void *, ##__VA_ARGS__)) T[slot])
#define MUST(x) do { if (!(x)) { printf("FAILED: %s (line %d)\n", #x, __LINE__); return 1; } } while (0)
typedef struct { float pos[4], uv[3][2], normal[3]; uint8_t c0[4], c1[4], pad[4]; } V;

static void *(*cf_dictionary)(void *, const void **, const void **, long, const void *, const void *);
static void *(*cf_number)(void *, long, const void *);
static void *(*surface_create)(void *);
static uint32_t (*surface_id)(void *);
static uint8_t *(*surface_base)(void *);
static size_t (*surface_row)(void *);

static void *surface(void)
{
	static const char *names[4] = { "kIOSurfaceWidth", "kIOSurfaceHeight", "kIOSurfaceBytesPerElement", "kIOSurfacePixelFormat" };
	int v[4] = { W, H, 4, 'BGRA' }, i;
	const void *key[4], *value[4];
	for (i = 0; i < 4; i++) {
		void **k = dlsym(RTLD_DEFAULT, names[i]);
		if (!k) return 0;
		key[i] = *k;
		value[i] = cf_number(0, 3 /* SInt32 */, &v[i]);
	}
	return surface_create(cf_dictionary(0, key, value, 4, dlsym(RTLD_DEFAULT, "kCFTypeDictionaryKeyCallBacks"), dlsym(RTLD_DEFAULT, "kCFTypeDictionaryValueCallBacks")));
}

/* a program from two texts, for CoreAnimation's coordinates; as many textures as units */
static unsigned link_program(const char *v, const char *f, int units)
{
	static const char *names[7] = { "vertex_position", "vertex_color0", "vertex_color1", "vertex_texcoord0", "vertex_texcoord1", "vertex_texcoord2", "vertex_normal" };
	static const float m[16] = { 2.f / W, 0, 0, 0, 0, 2.f / H, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1 }, t[4] = { 1.f / W, 1.f / H, 0, 0 };
	char n[20];
	const char *text;
	unsigned p, s[2];
	int i;
	s[0] = F(594, unsigned, unsigned)(G, 0x8B31);
	s[1] = F(594, unsigned, unsigned)(G, 0x8B30);
	text = v; F(595, void, unsigned, int, const char **, const int *)(G, s[0], 1, &text, 0);
	text = f; F(595, void, unsigned, int, const char **, const int *)(G, s[1], 1, &text, 0);
	p = F(597, unsigned)(G);
	F(598, void, unsigned, unsigned)(G, p, s[0]);
	F(598, void, unsigned, unsigned)(G, p, s[1]);
	for (i = 0; i < 7; i++) F(630, void, unsigned, unsigned, const char *)(G, p, i, names[i]);
	F(599, void, unsigned)(G, p);
	F(600, void, unsigned)(G, p);
	F(620, void, int, int, unsigned char, const float *)(G, F(625, int, unsigned, const char *)(G, p, "vertex_matrix"), 1, 0, m);
	for (i = 0; i < units; i++) {
		snprintf(n, sizeof(n), "texmat%d", i);
		F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, n), 1, t);
		snprintf(n, sizeof(n), "texture%d", i);
		F(606, void, int, int)(G, F(625, int, unsigned, const char *)(G, p, n), i);
	}
	return p;
}

static unsigned program(int units, const char *colour)
{
	char v[1500], f[1500];
	int i, a;
	a = snprintf(v, sizeof(v), "uniform highp mat4 vertex_matrix;\nuniform highp vec4 texmat0, texmat1, texmat2;\n\nvoid main() {\n"
	             "  gl_Position = vertex_matrix * vertex_position;\n  color0 = vertex_color0;\n  color1 = vertex_color1;\n");
	for (i = 0; i < units; i++) a += snprintf(v + a, sizeof(v) - a, "  texcoord%d_0 = vertex_texcoord%d * texmat%d.xy + texmat%d.zw;\n", i, i, i, i);
	snprintf(v + a, sizeof(v) - a, "}\n");
	a = snprintf(f, sizeof(f), "uniform lowp sampler2D texture0;\nuniform lowp sampler2D texture1;\nuniform lowp vec4 color_matrix[5];\n\nvoid main(void) {\n");
	for (i = 0; i < units; i++) a += snprintf(f + a, sizeof(f) - a, "  lowp vec4 s%d = texture2D(texture%d, texcoord%d_0);\n", i, i, i);
	snprintf(f + a, sizeof(f) - a, "  gl_FragData[0] = %s;\n}\n", colour);
	return link_program(v, f, units);
}

static int place(unsigned p, const char *name) { return F(625, int, unsigned, const char *)(G, p, name); }
/* r and b exchanged and halved, a little added: with a division by alpha in it */
static const float matrix[20] = { 0, 0, .5f, 0, 0, .5f, 0, 0, .5f, 0, 0, 0, 0, 0, 0, 1, .1f, .2f, 0, 0 };
static const float offset[4][2] = { { 1, 0 }, { 0, 2 }, { 3, 1 }, { 2, 3 } }, weight[4] = { .4f, .3f, .2f, .1f };
/* the program for making smaller: four places in one texture */
static unsigned four_taps(void)
{
	char v[900], f[700], n[10];
	int i, a = snprintf(v, sizeof(v), "uniform highp vec4 texmat0;\nuniform highp vec2 offset0, offset1, offset2, offset3;\nvoid main () {\n"
	                    "highp vec2 t0 = vertex_texcoord0 * texmat0.xy + texmat0.zw;\ngl_Position = vertex_matrix * vertex_position;\n");
	unsigned p;
	for (i = 0; i < 4; i++) a += snprintf(v + a, sizeof(v) - a, "texcoord%d = t0 + offset%d * texmat0.xy;\n", i, i);
	snprintf(v + a, sizeof(v) - a, "}\n");
	a = snprintf(f, sizeof(f), "uniform lowp sampler2D texture0;\nuniform mediump vec4 weight;\nvoid main () {\nlowp vec4 q0, q1, q2, q3;\nmediump vec4 acc;\n");
	for (i = 0; i < 4; i++) a += snprintf(f + a, sizeof(f) - a, "q%d = texture2D(texture0, texcoord%d);\n", i, i);
	for (i = 0; i < 4; i++) a += snprintf(f + a, sizeof(f) - a, "acc %s= q%d * weight.%c;\n", i ? "+" : "", i, "xyzw"[i]);
	snprintf(f + a, sizeof(f) - a, "gl_FragData[0] = acc;\n}\n");
	p = link_program(v, f, 1);
	for (i = 0; i < 4; i++) { snprintf(n, sizeof(n), "offset%d", i); F(611, void, int, int, const float *)(G, place(p, n), 1, offset[i]); }
	F(613, void, int, int, const float *)(G, place(p, "weight"), 1, weight);
	return p;
}

static void quad(const uint8_t *c)
{
	static V v[4];
	static const uint16_t ix[6] = { 0, 1, 2, 2, 3, 0 };
	int i, k;
	memset(v, 0, sizeof(v));
	for (i = 0; i < 4; i++) {
		v[i].pos[0] = i == 1 || i == 2 ? W : 0;
		v[i].pos[1] = i >= 2 ? H : 0;
		v[i].pos[3] = 1;
		for (k = 0; k < 3; k++) { v[i].uv[k][0] = v[i].pos[0]; v[i].uv[k][1] = v[i].pos[1]; }
		memcpy(v[i].c0, c, 4);
		v[i].c1[3] = 153;
	}
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 0, 4, 0x1406, 0, 64, v->pos);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 1, 4, 0x1401, 1, 64, v->c0);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 2, 4, 0x1401, 1, 64, v->c1);
	for (i = 0; i < 3; i++) F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 3 + i, 2, 0x1406, 0, 64, v->uv[i]);
	for (i = 0; i < 6; i++) F(512, void, unsigned)(G, i);
	F(67, void, unsigned, int, unsigned, const void *)(G, 4, 6, 0x1403, ix);
}

static uint8_t tex[2][H][W][4];         /* b g r a */
static const uint8_t col[4] = { 200, 100, 50, 128 };     /* r g b a */
static float want(int step, int x, int y, int k)        /* k: b g r a; the target was 40 (of 255) everywhere */
{
	float c = col[k == 3 ? 3 : 2 - k] / 255.f, s = tex[0][y][x][k] / 255.f, sa = tex[0][y][x][3] / 255.f, m = tex[1][y][x][3] / 255.f, d = 40 / 255.f;
	switch (step) {
	case 0: { static const float clear[4] = { 0, .5f, 1, 1 }; return clear[k]; }
	case 1: return c;
	case 2: return s;
	case 3: return s + d * (1 - sa) > 1 ? 1 : s + d * (1 - sa);
	case 5: return c * 153 / 255.f;
	case 6: {
		float r = tex[0][y][x][k == 3 ? 3 : 2 - k] / 255.f, by = sa > 1e-5f ? sa : 1e-5f;      /* b and r have changed places */
		if (k == 3) return sa;
		r = (r / by * .5f + (k == 2 ? .1f : k == 1 ? .2f : 0)) * sa;
		return r > 1 ? 1 : r;
	}
	case 7: {
		float sum = 0;
		int i;
		for (i = 0; i < 4; i++) {
			int xx = x + (int) offset[i][0], yy = y + (int) offset[i][1];
			sum += tex[0][yy < H ? yy : H - 1][xx < W ? xx : W - 1][k] / 255.f * weight[i];
		}
		return sum;
	}
	default: return c * s * m + d * (1 - c * 0 - (128 / 255.f) * sa * m);
	}
}

static int compare(int step, void *s, double ms)
{
	static const char *const what[] = { "clear", "one colour", "texture", "texture, blended", "colour x texture x mask, blended",
		"colour x second alpha", "colour matrix", "four taps" };
	uint8_t *p = surface_base(s);
	size_t row = surface_row(s);
	int x, y, k, wrong = 0;
	for (y = 0; y < H; y++) for (x = 0; x < W; x++) for (k = 0; k < 4; k++) {
		float d = want(step, x, y, k) * 255 - p[y * row + x * 4 + k];
		if ((d > 1.05f || d < -1.05f) && !wrong++) printf("  first at %d,%d colour %d: %d, not %d\n", x, y, k, p[y * row + x * 4 + k], (int) (want(step, x, y, k) * 255 + .5f));
	}
	printf("%s: %s (%d wrong values), %.1f ms\n", wrong ? "FAILED" : "ok", what[step], wrong, ms);
	return wrong != 0;
}

int main(int argc, char **argv)
{
	int (*choose)(void **, const int *), (*create)(void **, void *, char *, void **, void **, unsigned), (*set)(void *, int, const uint32_t *), (*destroy)(void *);
	int (*version)(int *, int *, int *);
	void (*init)(void *, void *, int, void *, unsigned);
	char *(*shared_state)(const uint32_t *, int, int);
	void *e, *s, *format = 0;
	char *shared;
	uint32_t v[9] = { 0, 0x0DE1, 0x1908, W, H, 0x80E1, 0x8367, 0, 0 }, inverted[2] = { 0x0DE1, 0 };
	unsigned t[3], f;
	int a, b, c, i, x, y, step;
	struct timeval t0, t1;
	setvbuf(stdout, 0, _IONBF, 0);
	if (argc != 2) { printf("usage: HD2_GL=soft hd2gltest <GLEngine>\n"); return 2; }
	MUST(dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_NOW));
	MUST(dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_NOW));
	MUST(dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES", RTLD_NOW));      /* brings libGFXShared */
	if (!(e = dlopen(argv[1], RTLD_NOW))) { printf("FAILED: %s\n", dlerror()); return 1; }
#define SYM(var, h, name) do { *(void **) &var = dlsym(h, name); MUST(var); } while (0)
	SYM(cf_dictionary, RTLD_DEFAULT, "CFDictionaryCreate"); SYM(cf_number, RTLD_DEFAULT, "CFNumberCreate");
	SYM(surface_create, RTLD_DEFAULT, "IOSurfaceCreate"); SYM(surface_id, RTLD_DEFAULT, "IOSurfaceGetID");
	SYM(surface_base, RTLD_DEFAULT, "IOSurfaceGetBaseAddress"); SYM(surface_row, RTLD_DEFAULT, "IOSurfaceGetBytesPerRow");
	SYM(shared_state, RTLD_DEFAULT, "gfxCreateSharedState");
	SYM(init, e, "gliInitializeLibrary"); SYM(version, e, "gliGetVersion"); SYM(choose, e, "gliChoosePixelFormat");
	SYM(create, e, "gliCreateContextWithShared"); SYM(set, e, "gliSetInteger"); SYM(destroy, e, "gliDestroyContext");
	init(0, 0, 0, 0, 0);
	MUST(version(&a, &b, &c));
	MUST(choose(&format, 0) == 0 && format);
	shared = shared_state((uint32_t *) format + 1, 1, 0);
	MUST(shared);
	MUST(create(&G, format, shared, T, T2, 8) == 0 && G);
	printf("context made\n");
	MUST((s = surface()) != 0);
	F(98, void, int, unsigned *)(G, 3, t);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t[0]);
	v[0] = surface_id(s);
	MUST(set(G, 910, v) == 0 && set(G, 921, inverted) == 0);
	F(674, void, int, unsigned *)(G, 1, &f);
	F(672, void, unsigned, unsigned)(G, 0x8D40, f);
	F(677, void, unsigned, unsigned, unsigned, unsigned, int)(G, 0x8D40, 0x8CE0, 0x0DE1, t[0], 0);
	F(335, void, int, int, int, int)(G, 0, 0, W, H);
	srand(1);
	for (i = 0; i < 2; i++) {
		for (y = 0; y < H; y++) for (x = 0; x < W * 4; x++) tex[i][y][x / 4][x % 4] = rand() >> 4;
		F(342, void, unsigned)(G, 0x84C0 + i);
		F(5, void, unsigned, unsigned)(G, 0x0DE1, t[1 + i]);
		F(195, void, unsigned, int)(G, 0x8A16, W * 4);
		F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, W, H, 0, 0x80E1, 0x8367, tex[i]);
		for (x = 0x2800; x < 0x2802; x++) F(304, void, unsigned, unsigned, int)(G, 0x0DE1, x, 0x2600);
		for (x = 0x2802; x < 0x2804; x++) F(304, void, unsigned, unsigned, int)(G, 0x0DE1, x, 0x812F);
	}
	for (step = 0; step < 8; step++) {
		for (y = 0; y < H; y++) memset(surface_base(s) + y * surface_row(s), 40, W * 4);
		gettimeofday(&t0, 0);
		if (step >= 5) F(63, void, unsigned)(G, 0x0BE2);
		else if (step >= 3) { F(72, void, unsigned)(G, 0x0BE2); F(7, void, unsigned, unsigned)(G, 1, 0x0303); }
		if (step == 0) { F(12, void, float, float, float, float)(G, 1, .5f, 0, 1); F(10, void, unsigned)(G, 0x4000); }
		else {
			static const char *const text[] = { 0, "color0", "s0", "s0", "color0 * s0 * s1.a", "color0 * color1.a", "colorMatrix4x4Bias(s0)" };
			if (step == 7) four_taps();
			else {
				unsigned p = program(step == 1 || step == 5 ? 0 : step == 4 ? 2 : 1, text[step]);
				if (step == 6) F(613, void, int, int, const float *)(G, place(p, "color_matrix"), 5, matrix);
			}
			quad(col);
		}
		set(G, 705, inverted);
		gettimeofday(&t1, 0);
		bad += compare(step, s, (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_usec - t0.tv_usec) / 1e3);
	}
	F(902, int, unsigned, unsigned, int)(G, 0, 0, 0);    /* a slot without a function must come back */
	if (F(102, unsigned)(G)) { printf("FAILED: glGetError\n"); bad++; }
	destroy(G);
	printf("%s\n", bad ? "hd2gltest: FAILED" : "hd2gltest: all passed");
	return bad != 0;
}
