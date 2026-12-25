/* For special_test.py: the engine as a DLL, called through its table. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../engine/hgl.h"
#include "../engine/hgl_fast.h"

#define API __declspec(dllexport)
API char last[400];
API unsigned unknown;
void hgl_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(last, sizeof(last), fmt, a); va_end(a); }
void hgl_report(unsigned kind, unsigned a, unsigned b) { (void) a; (void) b; unknown += kind == HGL_REPORT_UNKNOWN; }
static int none(void) { return 0; }
void *hgl_missing(unsigned slot) { (void) slot; return (void *) (size_t) none; }

static void *T[HGL_SLOTS];
static hgl_context *G;
static struct hgl_image target;
static void keep(struct hgl_image *i) { (void) i; }
#define F(slot, ret, ...) ((ret (*)(void *, ##__VA_ARGS__)) (size_t) T[slot])

#ifdef PLAIN                            /* without hgl_fast.c: the formulas alone */
unsigned hgl_fast_special(const struct hd2gl_command *c, struct hgl_image *t, struct hgl_image *const *x, const struct hd2gl_unit *h, unsigned o, const struct hgl_special_vertex *v, const struct hgl_special *s)
{ (void) c; (void) t; (void) x; (void) h; (void) o; (void) v; (void) s; return HGL_NOT_FAST; }
API int plain = 1;
#else
API int plain = 0;
#endif

API void start(void) { hgl_fill_table(T); G = hgl_create(hgl_share_create(), &hgl_soft); }

/* 0 = the list can draw it, 1 = the CPU, -1 = not understood (last says why) */
API int kind(const char *v, const char *f)
{
	struct hgl_shader_info o;
	hgl_recognise(v, f, &o);
	snprintf(last, sizeof(last), "%s", o.why);
	return o.program >= 0 ? 0 : o.special.on ? 1 : -1;
}

struct uniform { const char *name; int size, count; const float *v; };
struct picture { int w, h; unsigned format; const unsigned char *data; };
typedef struct { float pos[4], uv[3][2], normal[3]; unsigned char c0[4], c1[4], pad[4]; } V;

/* draws two triangles over a w x h target, BGRA, whose pixels are changed in place */
API int run(const char *v, const char *f, const struct uniform *u, int uniforms, const struct picture *p, int pictures, const V *corner, unsigned char *pixels, int w, int h)
{
	static const char *names[] = { "vertex_position", "vertex_color0", "vertex_color1", "vertex_texcoord0", "vertex_texcoord1", "vertex_texcoord2", "vertex_normal" };
	static const unsigned short ix[6] = { 0, 1, 2, 2, 3, 0 };
	unsigned t[8], fb, prog, s[2];
	const char *text[2] = { v, f };
	int i;
	unknown = 0;
	memset(&target, 0, sizeof(target));
	target.refs = 100; target.kind = HD2GL_IOSURFACE; target.id = 7; target.format = HD2GL_BGRA8; target.w = (uint32_t) w; target.h = (uint32_t) h; target.stride = (uint32_t) w * 4;
	target.base = pixels; target.bytes = (uint32_t) (w * h * 4); target.release = keep;
	F(98, void, int, unsigned *)(G, 1 + pictures, t);
	F(342, void, unsigned)(G, 0x84C0);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t[0]);
	hgl_bind_image(G, 0x0DE1, &target);
	F(674, void, int, unsigned *)(G, 1, &fb);
	F(672, void, unsigned, unsigned)(G, 0x8D40, fb);
	F(677, void, unsigned, unsigned, unsigned, unsigned, int)(G, 0x8D40, 0x8CE0, 0x0DE1, t[0], 0);
	F(335, void, int, int, int, int)(G, 0, 0, w, h);
	F(195, void, unsigned, int)(G, 0x0CF5, 1);
	for (i = 0; i < pictures; i++) {
		F(342, void, unsigned)(G, 0x84C0 + (unsigned) i);
		F(5, void, unsigned, unsigned)(G, 0x0DE1, t[1 + i]);
		F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, p[i].w, p[i].h, 0, p[i].format, 0x1401, p[i].data);
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2801, 0x2600);
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2800, 0x2600);
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2802, 0x812F);
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2803, 0x812F);
	}
	prog = F(597, unsigned)(G);
	for (i = 0; i < 2; i++) {
		s[i] = F(594, unsigned, unsigned)(G, i ? 0x8B30 : 0x8B31);
		F(595, void, unsigned, int, const char *const *, const int *)(G, s[i], 1, &text[i], 0);
		F(598, void, unsigned, unsigned)(G, prog, s[i]);
	}
	for (i = 0; i < 7; i++) F(630, void, unsigned, unsigned, const char *)(G, prog, (unsigned) i, names[i]);
	F(599, void, unsigned)(G, prog);
	F(600, void, unsigned)(G, prog);
	for (i = 0; i < pictures; i++) {
		char n[20];
		sprintf(n, "texture%d", i);
		F(606, void, int, int)(G, F(625, int, unsigned, const char *)(G, prog, n), i);
	}
	for (i = 0; i < uniforms; i++) {
		int at = F(625, int, unsigned, const char *)(G, prog, u[i].name);
		if (u[i].size == 16) F(620, void, int, int, unsigned char, const float *)(G, at, 1, 0, u[i].v);
		else F(609 + u[i].size, void, int, int, const float *)(G, at, u[i].count, u[i].v);
	}
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 0, 4, 0x1406, 0, sizeof(V), corner->pos);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 1, 4, 0x1401, 1, sizeof(V), corner->c0);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 2, 4, 0x1401, 1, sizeof(V), corner->c1);
	for (i = 0; i < 3; i++) F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 3 + (unsigned) i, 2, 0x1406, 0, sizeof(V), corner->uv[i]);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 6, 3, 0x1406, 0, sizeof(V), corner->normal);
	for (i = 0; i < 7; i++) F(512, void, unsigned)(G, (unsigned) i);
	F(63, void, unsigned)(G, 0x0BE2);
	F(67, void, unsigned, int, unsigned, const void *)(G, 4, 6, 0x1403, ix);
	F(90, void)(G);
	F(591, void, unsigned)(G, prog);
	F(591, void, unsigned)(G, s[0]);
	F(591, void, unsigned)(G, s[1]);
	F(673, void, int, const unsigned *)(G, 1, &fb);
	F(59, void, int, const unsigned *)(G, 1 + pictures, t);
	return (int) unknown;
}
