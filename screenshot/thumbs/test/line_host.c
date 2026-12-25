/* For line_test.py: lines through the engine's table, called as CA::OGL::GLContext::draw_lines does (glDrawArrays, 16 bytes a vertex: x, y, color, coverage). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/hgl.h"

#define API __declspec(dllexport)
API unsigned reports;
API char last[300];
void hgl_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(last, sizeof(last), fmt, a); va_end(a); }
void hgl_report(unsigned kind, unsigned a, unsigned b) { (void) a; (void) b; reports += kind == HGL_REPORT_UNKNOWN; }
static int none(void) { return 0; }
void *hgl_missing(unsigned slot) { (void) slot; return (void *) (size_t) none; }
static void *T[HGL_SLOTS];
static hgl_context *G;
static struct hgl_image image;
static void nothing(struct hgl_image *i) { (void) i; }
#define F(slot, ret, ...) ((ret (*)(void *, ##__VA_ARGS__)) (size_t) T[slot])

static uint8_t *saved; static uint32_t saved_bytes, saved_target;
API uint8_t *the_list(uint32_t *n) { *n = saved_bytes; return saved; }
static int keep_and_draw(const void *l, uint32_t n, struct hgl_image *const *im)
{
	free(saved); saved = (uint8_t *) malloc(n); memcpy(saved, l, n); saved_bytes = n; saved_target = 0;
	return hgl_soft_submit(l, n, im);
}
static const struct hgl_backend keeper = { "keeper", keep_and_draw, hgl_soft_image, 0 };

/* pixels: w x h, BGRA, changed in place. texture: 0, or a w x h picture that lies over the whole target. special: a fragment only the CPU can do */
API int lines(unsigned mode, const void *vertices, int n, const uint16_t *index, float width, const float *matrix, uint8_t *pixels, int w, int h, const char *fragment, const uint8_t *texture)
{
	static const char vertex[] = "uniform highp mat4 vertex_matrix;\nuniform highp vec4 texmat0, texmat1, texmat2;\nattribute highp vec4 vertex_position;\n"
		"attribute lowp vec4 vertex_color0, vertex_color1;\nattribute highp vec2 vertex_texcoord0, vertex_texcoord1, vertex_texcoord2;\nvarying lowp vec4 color0;\n%s"
		"\nvoid main() {\n  gl_Position = vertex_matrix * vertex_position;\n  color0 = vertex_color0;\n  color1 = vertex_color1;\n%s}\n";
	static const char head[] = "uniform lowp vec4 function_arg;\nuniform lowp vec4 color_matrix[5];\n%svarying lowp vec4 color0;\n%s\nvoid main(void) {\n%s  gl_FragData[0] = %s;\n}\n";
	static const char *names[6] = { "vertex_position", "vertex_color0", "vertex_color1", "vertex_texcoord0", "vertex_texcoord1", "vertex_texcoord2" };
	char text[2][2000];
	const char *one[1];
	const uint8_t *v = (const uint8_t *) vertices;
	unsigned t[2], f, p, s, i, before = hgl_stats.skipped, three = strstr(fragment, "s2") != 0;
	if (!G) { hgl_fill_table(T); G = hgl_create(hgl_share_create(), &keeper); }
	memset(&image, 0, sizeof(image));
	image.refs = 1; image.kind = HD2GL_IOSURFACE; image.id = 5; image.format = HD2GL_BGRA8; image.w = (uint32_t) w; image.h = (uint32_t) h; image.stride = (uint32_t) w * 4;
	image.base = pixels; image.bytes = (uint32_t) (w * h * 4); image.release = nothing;
	F(342, void, unsigned)(G, 0x84C0);
	F(98, void, int, unsigned *)(G, 2, t);
	F(5, void, unsigned, unsigned)(G, 0x0DE1, t[0]);
	hgl_bind_image(G, 0x0DE1, &image);
	F(674, void, int, unsigned *)(G, 1, &f);
	F(672, void, unsigned, unsigned)(G, 0x8D40, f);
	F(677, void, unsigned, unsigned, unsigned, unsigned, int)(G, 0x8D40, 0x8CE0, 0x0DE1, t[0], 0);
	F(335, void, int, int, int, int)(G, 0, 0, w, h);
	snprintf(text[0], sizeof(text[0]), vertex, !texture ? "" : three ? "varying highp vec2 texcoord0_0;\nvarying highp vec2 texcoord1_0;\nvarying highp vec2 texcoord2_0;\n" : "varying highp vec2 texcoord0_0;\n",
	         !texture ? "" : three ? "  texcoord0_0 = vertex_texcoord0 * texmat0.xy + texmat0.zw;\n  texcoord1_0 = vertex_texcoord1 * texmat1.xy + texmat1.zw;\n  texcoord2_0 = vertex_texcoord2 * texmat2.xy + texmat2.zw;\n" : "  texcoord0_0 = vertex_texcoord0 * texmat0.xy + texmat0.zw;\n");
	snprintf(text[1], sizeof(text[1]), head, !texture ? "" : three ? "uniform lowp sampler2D texture0;\nuniform lowp sampler2D texture1;\nuniform lowp sampler2D texture2;\n" : "uniform lowp sampler2D texture0;\n",
	         !texture ? "" : three ? "varying highp vec2 texcoord0_0;\nvarying highp vec2 texcoord1_0;\nvarying highp vec2 texcoord2_0;\n" : "varying highp vec2 texcoord0_0;\n",
	         !texture ? "" : three ? "  lowp vec4 s0 = texture2D(texture0, texcoord0_0);\n  lowp vec4 s1 = texture2D(texture1, texcoord1_0);\n  lowp vec4 s2 = texture2D(texture2, texcoord2_0);\n" : "  lowp vec4 s0 = texture2D(texture0, texcoord0_0);\n", fragment);
	p = F(597, unsigned)(G);
	for (i = 0; i < 2; i++) {
		s = F(594, unsigned, unsigned)(G, i ? 0x8B30 : 0x8B31);
		one[0] = text[i]; F(595, void, unsigned, int, const char **, const int *)(G, s, 1, one, 0);
		F(598, void, unsigned, unsigned)(G, p, s);
		F(591, void, unsigned)(G, s);
	}
	for (i = 0; i < 6; i++) F(630, void, unsigned, unsigned, const char *)(G, p, i < 3 ? i : 3, names[i]);
	F(599, void, unsigned)(G, p); F(600, void, unsigned)(G, p);
	F(620, void, int, int, unsigned char, const float *)(G, F(625, int, unsigned, const char *)(G, p, "vertex_matrix"), 1, 0, matrix);
	if (texture) {
		float m[4] = { 1.f / (float) w, 1.f / (float) h, 0, 0 };
		F(5, void, unsigned, unsigned)(G, 0x0DE1, t[1]);
		F(195, void, unsigned, int)(G, 0x8A16, 0);
		F(301, void, unsigned, int, int, int, int, int, unsigned, unsigned, const void *)(G, 0x0DE1, 0, 0x1908, w, h, 0, 0x80E1, 0x1401, texture);
		F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2801, 0x2600); F(304, void, unsigned, unsigned, int)(G, 0x0DE1, 0x2800, 0x2600);
		for (i = 0; i <= 2 * three; i++) {      /* all three are the same picture at the same place */
			static const char *const tex[3] = { "texture0", "texture1", "texture2" }, *const mat[3] = { "texmat0", "texmat1", "texmat2" };
			F(606, void, int, int)(G, F(625, int, unsigned, const char *)(G, p, tex[i]), 0);
			F(613, void, int, int, const float *)(G, F(625, int, unsigned, const char *)(G, p, mat[i]), 1, m);
		}
	}
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 0, 2, 0x1406, 0, 16, v);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 1, 4, 0x1401, 1, 16, v + 8);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 2, 4, 0x1401, 1, 16, v + 12);
	F(511, void, unsigned, int, unsigned, unsigned char, int, const void *)(G, 3, 2, 0x1406, 0, 16, v);     /* the place in the picture = the place on the screen */
	for (i = 0; i < 4; i++) if (i < 3 || texture) F(512, void, unsigned)(G, i); else F(513, void, unsigned)(G, i);
	F(72, void, unsigned)(G, 0x0BE2);
	F(7, void, unsigned, unsigned)(G, 1, 0x0303);
	F(155, void, float)(G, width);
	if (index) F(67, void, unsigned, int, unsigned, const void *)(G, mode, n, 0x1403, index); else F(65, void, unsigned, int, int)(G, mode, 0, n);
	hgl_flush(G);
	F(63, void, unsigned)(G, 0x0BE2);
	F(673, void, int, const unsigned *)(G, 1, &f);
	F(59, void, int, const unsigned *)(G, 2, t);
	F(591, void, unsigned)(G, p);
	return (int) (hgl_stats.skipped - before) + 1000 * (int) (F(102, unsigned)(G) != 0);
}
