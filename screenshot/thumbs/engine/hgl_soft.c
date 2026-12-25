/*
 * The same lists, drawn by the CPU. Written to be plainly right, not fast: it is the reference for the GPU's pictures, and what is
 * left if the GPU does not finish a list.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "hgl.h"

struct soft {
	struct hd2gl_view v;
	struct hgl_image *const *image;
	const struct hgl_special *special;      /* 0 = a command of a list */
	const struct hgl_values *value;
	const struct hd2gl_unit *how;
	unsigned opaque, pixels;
};
struct corner { float x, y, w, u[HD2GL_UNITS][2], c[8], n[3]; };        /* x, y in pixels; w = 1/w; u, c, n already times 1/w */

static uint32_t resolve(void *who, uint32_t kind, uint32_t id, uint32_t *access)
{
	struct soft *s = (struct soft *) who;
	uint32_t i;
	for (i = 0; i < s->v.list->surfaces; i++)
		if (s->image[i] && s->image[i]->kind == kind && s->image[i]->id == id) {
			*access = HD2GL_READ | HD2GL_WRITE;
			return s->image[i]->bytes;
		}
	return 0;
}

static float clamp1(float f) { return f > 0 ? f < 1 ? f : 1 : 0; }

static void load(uint32_t format, const uint8_t *p, float *c)
{
	unsigned v;
	switch (format) {
	case HD2GL_BGRA8: c[0] = p[2] / 255.f; c[1] = p[1] / 255.f; c[2] = p[0] / 255.f; c[3] = p[3] / 255.f; break;
	case HD2GL_RGBA8: c[0] = p[0] / 255.f; c[1] = p[1] / 255.f; c[2] = p[2] / 255.f; c[3] = p[3] / 255.f; break;
	case HD2GL_RGB565: v = p[0] | p[1] << 8; c[0] = (v >> 11) / 31.f; c[1] = (v >> 5 & 63) / 63.f; c[2] = (v & 31) / 31.f; c[3] = 1; break;
	case HD2GL_ARGB1555: v = p[0] | p[1] << 8; c[0] = (v >> 10 & 31) / 31.f; c[1] = (v >> 5 & 31) / 31.f; c[2] = (v & 31) / 31.f; c[3] = (float) (v >> 15); break;
	case HD2GL_A8: c[0] = c[1] = c[2] = 0; c[3] = p[0] / 255.f; break;
	case HD2GL_L8: c[0] = c[1] = c[2] = p[0] / 255.f; c[3] = 1; break;
	default: c[0] = c[1] = c[2] = p[0] / 255.f; c[3] = p[1] / 255.f; break;
	}
}

static unsigned quant(float f, unsigned max) { return (unsigned) (clamp1(f) * max + .5f); }

static void store(uint32_t format, uint8_t *p, const float *c)
{
	unsigned v;
	switch (format) {
	case HD2GL_BGRA8: p[0] = quant(c[2], 255); p[1] = quant(c[1], 255); p[2] = quant(c[0], 255); p[3] = quant(c[3], 255); break;
	case HD2GL_RGBA8: p[0] = quant(c[0], 255); p[1] = quant(c[1], 255); p[2] = quant(c[2], 255); p[3] = quant(c[3], 255); break;
	default: v = quant(c[0], 31) << 11 | quant(c[1], 63) << 5 | quant(c[2], 31); p[0] = v; p[1] = v >> 8; break;
	}
}

static int wrap(int i, int n, unsigned mode)
{
	int m;
	if (mode == HD2GL_CLAMP) return i < 0 ? 0 : i >= n ? n - 1 : i;
	if (mode == HD2GL_REPEAT) return ((i % n) + n) % n;
	m = ((i % (2 * n)) + 2 * n) % (2 * n);
	return m < n ? m : 2 * n - 1 - m;
}

static void sample(struct soft *s, const struct hd2gl_unit *u, float x, float y, int linear, float *c)
{
	const struct hd2gl_surface *t = &s->v.surface[u->surface];
	const uint8_t *base = s->image[u->surface]->base + t->offset;
	unsigned pixel = hd2gl_pixel_bytes(t->format), i, k;
	float fx, fy, q[4], g;
	int x0, y0;
	/* far away texels are all the same one; keeps the conversion to int defined */
	x = fminf(fmaxf(x, -64), 64) * t->width;
	y = fminf(fmaxf(y, -64), 64) * t->height;
	if (!linear) {
		x0 = wrap((int) floorf(x), t->width, u->wrap & 15);
		y0 = wrap((int) floorf(y), t->height, u->wrap >> 4);
		load(t->format, base + (size_t) y0 * t->stride + x0 * pixel, c);
		return;
	}
	x -= .5f; y -= .5f;
	x0 = (int) floorf(x); y0 = (int) floorf(y);
	fx = x - x0; fy = y - y0;
	c[0] = c[1] = c[2] = c[3] = 0;
	for (i = 0; i < 4; i++) {
		load(t->format, base + (size_t) wrap(y0 + (i >> 1), t->height, u->wrap >> 4) * t->stride + wrap(x0 + (i & 1), t->width, u->wrap & 15) * pixel, q);
		g = (i & 1 ? fx : 1 - fx) * (i >> 1 ? fy : 1 - fy);
		for (k = 0; k < 4; k++) c[k] += q[k] * g;
	}
}

static void swizzle(unsigned how, float *c)
{
	float r = c[0], g = c[1], b = c[2], a = c[3];
#define SET(x, y, z, w) do { c[0] = x; c[1] = y; c[2] = z; c[3] = w; } while (0)
	switch (how) {
	case HD2GL_OPAQUE: SET(r, g, b, 1); break;
	case HD2GL_YXWZ: SET(g, r, a, b); break;
	case HD2GL_YXW1: SET(g, r, a, 1); break;
	case HD2GL_ZYXW: SET(b, g, r, a); break;
	case HD2GL_ZYX1: SET(b, g, r, 1); break;
	case HD2GL_ONLY_A: SET(0, 0, 0, a); break;
	case HD2GL_ZERO4: SET(0, 0, 0, 0); break;
	case HD2GL_RRRR: SET(r, r, r, r); break;
	case HD2GL_AAAA: SET(a, a, a, a); break;
	}
#undef SET
}

static float mix(float a, float b, float t) { return a * (1 - t) + b * t; }         /* as GLSL: exact at both ends, also if one is huge */

static void shade(unsigned program, const float *c, float s[3][4], const float (*m)[4], float *o)
{
	const float *s0 = s[0], *s1 = s[1], *s2 = s[2], *arg = m[0];
	float t, q[4], grey = s0[0] * .2125f + s0[1] * .7154f + s0[2] * .0721f;
	int k;
	if (program == HD2GL_P_MATRIX4) {
		for (k = 0; k < 3; k++) q[k] = s0[k] / fmaxf(s0[3], 1e-5f);
		for (k = 0; k < 4; k++) o[k] = q[0] * m[0][k] + q[1] * m[1][k] + q[2] * m[2][k] + s0[3] * m[3][k] + m[4][k];
		for (k = 0; k < 3; k++) o[k] *= o[3];
		return;
	}
	for (k = 0; k < 4; k++) switch (program) {
	case HD2GL_P_COLOR: o[k] = c[k]; break;
	case HD2GL_P_TEX: o[k] = s0[k]; break;
	case HD2GL_P_COLOR_TEX: o[k] = c[k] * s0[k]; break;
	case HD2GL_P_MASK: o[k] = c[k] * s0[k] * s1[3]; break;
	case HD2GL_P_MASK_INV: o[k] = c[k] * s0[k] * (1 - s1[3]); break;
	case HD2GL_P_MIX_COLOR_A: o[k] = mix(s1[k], s0[k], c[3]); break;
	case HD2GL_P_MIX_ARG: o[k] = mix(c[k], s0[k], arg[0]); break;
	case HD2GL_P_MIX_ARG_A: o[k] = mix(c[k] * s0[3], s0[k], arg[0]); break;
	case HD2GL_P_MIX_TEX: o[k] = mix(s1[k], s0[k], s2[3]); break;
	case HD2GL_P_COLOR_TEXA: o[k] = c[k] * s0[3]; break;
	case HD2GL_P_COLOR_TEXA_INV: o[k] = c[k] * (1 - s0[3]); break;
	case HD2GL_P_SCALE_ALPHA:
		t = c[3] * s0[3] * arg[0];
		o[k] = k == 3 ? t : fminf(fmaxf(c[k] * s0[3] * arg[0], 0), t);
		break;
	case HD2GL_P_COLOR_COLORA: o[k] = c[k] * c[7]; break;
	case HD2GL_P_MIX_MASK: o[k] = mix(s1[k], s2[k], s0[3]); break;
	case HD2GL_P_ADD_COLOR: o[k] = k == 3 ? s0[3] : s0[k] + c[k] * s0[3]; break;
	case HD2GL_P_SUB_COLOR: o[k] = k == 3 ? s0[3] : s0[k] - c[k] * s0[3]; break;
	case HD2GL_P_MONOCHROME: o[k] = mix(s0[k], (k == 3 ? s0[3] : grey + arg[0] * s0[3]) * c[k], arg[1]); break;
	case HD2GL_P_MATRIX3: case HD2GL_P_MATRIX34:
		o[k] = k == 3 ? s0[3] : s0[0] * m[0][k] + s0[1] * m[1][k] + s0[2] * m[2][k] + (program == HD2GL_P_MATRIX34 ? s0[3] * m[3][k] : 0);
		break;
	default: o[k] = k == 3 ? s0[3] : grey; break;
	}
}

/* ---- what only hgl_special has. The formulas are the texts in QuartzCore, line by line */
static float step1(float edge, float x) { return x < edge ? 0 : 1; }

static void mix_lin(const float *d, const float *s, const float *m, float *o)
{
	float a = mix(d[3], s[3], m[3]), r[3], x, y;
	int k;
	for (k = 0; k < 3; k++) {
		x = d[k] / fmaxf(d[3], 1e-5f); y = s[k] / fmaxf(s[3], 1e-5f);
		r[k] = sqrtf(mix(x * x, y * y, m[k])) * a;
	}
	memcpy(o, r, sizeof(r));
	o[3] = a;
}

static void inline_blend(unsigned f, int least, const float *S, const float *D, const float *color, const float *blend_color, float *R)
{
	float sa = S[3], da = D[3], r[4], q;
	int k;
	if (f == 0x10) { mix_lin(D, blend_color, S, R); return; }
	if (f == 0x11) {
		for (k = 0; k < 4; k++) r[k] = blend_color[k] + D[k] * (1 - blend_color[3]);
		mix_lin(D, r, S, R);
		return;
	}
	if (f == 0x12) {
		for (k = 0; k < 4; k++) r[k] = blend_color[k] * sa * sa;
		for (k = 0; k < 4; k++) R[k] = r[k] + D[k] * (1 - r[3]);
		return;
	}
	for (k = 0; k < 4; k++) {
		float s = S[k], d = D[k];
		if (f >= 0x15 && f < 0x23) {
			r[k] = d * (1 - sa) + s * (1 - da);
			if (k == 3) { r[3] += da * sa; continue; }
			switch (f) {
			case 0x15: q = mix(2 * d * s, 2 * (s * da + d * (sa - s)) - sa * da, step1(.5f * da, d)); break;
			case 0x16: q = fminf(d * sa, s * da); break;
			case 0x17: q = fmaxf(d * sa, s * da); break;
			case 0x18: q = mix(sa, d * sa * sa / fmaxf(sa - s, 1e-5f), step1(1e-5f, sa - s)); break;
			case 0x19: q = step1(1e-5f, s) * (da * sa - sa * sa * (da - d) / fmaxf(s, 1e-5f)); break;
			case 0x1a: q = 2 * d * s - d / fmaxf(da, 1e-5f) * d * (2 * s - sa); break;
			case 0x1b: q = mix(2 * d * s, sa * da - 2 * (da - d) * (sa - s), step1(.5f * sa, s)); break;
			case 0x1c: q = fabsf(d * sa - s * da); break;
			case 0x1d: q = d * sa + s * (da - 2 * d); break;
			case 0x1e: q = s * da - d * sa; break;
			case 0x1f: q = d * sa - da * (sa - s); break;
			case 0x20: q = d * sa + s * da; break;
			case 0x21: q = d * sa - da * (sa - 2 * s); break;
			default: q = mix(fminf(d * sa, 2 * s * da), fmaxf(d * sa, 2 * s * da - da * sa), step1(.5f * sa, s)); break;
			}
			r[k] += q;
			continue;
		}
		switch (f) {
		case 0: r[k] = 0; break;
		case 1: r[k] = s; break;
		case 2: r[k] = s + d * (1 - sa); break;
		case 3: r[k] = s * da; break;
		case 4: r[k] = s * (1 - da); break;
		case 5: r[k] = s * da + d * (1 - sa); break;
		case 6: r[k] = s * (1 - da) + d; break;
		case 7: r[k] = d * sa; break;
		case 8: r[k] = d * (1 - sa); break;
		case 9: r[k] = s * (1 - da) + d * sa; break;
		case 10: r[k] = s * (1 - da) + d * (1 - sa); break;
		case 11: r[k] = s + d; break;
		case 12: r[k] = d - s; break;
		case 13: r[k] = s - d; break;
		case 14: r[k] = s * d; break;
		case 15: r[k] = k == 3 ? clamp1(sa + da) : clamp1(sa + da - s - d); break;
		case 0x13: r[k] = d * (1 - sa) + s * (1 - da) + d * s; break;
		case 0x14: r[k] = d + s - d * s; break;
		default: r[k] = color[k]; break;
		}
	}
	if (f == 15) for (k = 0; k < 3; k++) r[k] = r[3] - r[k];
	if (least) for (k = 0; k < 3; k++) r[k] = fminf(r[k], r[3]);
	memcpy(R, r, sizeof(r));
}

static void texel(struct soft *s, int i, float x, float y, const float *big, float *o)
{
	sample(s, &s->how[i], x, y, big[i] > 1.0001f ? s->how[i].filter & 15 : s->how[i].filter >> 4, o);
	if (s->opaque >> i & 1) o[3] = 1;
}

/* one pixel: c = both colours, u = the places of the three images, n = normal, under = the picture so far, clip = the pixel's x and y, -1..1 */
static void special_pixel(struct soft *s, const float *c, const float (*u)[2], const float *n, const float *under, const float *big, const float *clip, float *o)
{
	const struct hgl_special *q = s->special;
	const struct hgl_values *v = s->value;
	float t[HGL_TEXTURES][4], x[3][4] = { { 0 } }, d[4] = { 0, 0, 0, 0 }, a, b;
	int k, i;
	switch (q->function) {
	case HGL_F_LANCZOS: {
		static const float at[4] = { -.5f, .5f, 1.5f, 2.5f }, p[4][2] = { { -.29216512f, -.41086841f }, { 1.02524562f, .78286595f }, { -.52422910f, 1.04059357f }, { -.20885140f, -2.41189213f } };
		int side = v->axis[1] > v->axis[0];     /* 1 = up and down */
		float place = u[0][side], f[2], w;
		memset(o, 0, 16);
		a = floorf(place) - place + 1;
		for (k = 0; k < 4; k++) {
			b = k & 1 ? 1 - a : a;
			i = k == 1 || k == 2;
			w = (((p[0][i] * b + p[1][i]) * b + p[2][i]) * b + p[3][i]) * b * b + i;
			f[0] = u[0][0]; f[1] = u[0][1];
			f[side] = floorf(place) + at[k];
			texel(s, 0, f[0] * v->texmat[0][0] + v->texmat[0][2], f[1] * v->texmat[0][1] + v->texmat[0][3], big, t[0]);
			for (i = 0; i < 4; i++) o[i] += t[0][i] * w;
		}
		return;
	}
	case HGL_F_THRESHOLD: {
		float most = 0;
		texel(s, 0, u[0][0], u[0][1], big, t[0]);
		a = t[0][3];
		for (i = 0; i < 4; i++) {
			b = i & 1 ? 1 : -1;
			texel(s, 0, u[0][0] + (i < 2 ? b * v->texmat[0][0] : 0), u[0][1] + (i < 2 ? 0 : b * v->texmat[0][1]), big, t[0]);
			most = fmaxf(most, t[0][3]);
		}
		for (k = 0; k < 4; k++) o[k] = a < v->threshold[0] ? step1(v->threshold[0], most) : 0;
		return;
	}
	case HGL_F_GRADIENT: case HGL_F_RADIAL_GRADIENT:
		a = u[0][0]; b = u[0][1];
		if (q->function == HGL_F_RADIAL_GRADIENT) {
			a = a * a + b * b;
			a = a / sqrtf(a + 1e-6f) * v->map[0] + v->map[1];
			b = v->map[2];
		}
		texel(s, 0, a, b, big, t[0]);
		for (k = 0; k < 4; k++) o[k] = (a < v->minmax[0] || a > v->minmax[1] ? v->bgcolor[k] : t[0][k]) * c[k];
		return;
	}
	for (i = 0; i < HGL_TEXTURES; i++) if (q->t[i].used) {
		int m = q->t[i].image;
		a = u[m][0]; b = u[m][1];
		if (q->coord[m] == HGL_ENV_MAP) {
			if (n[2] > 0) { a = (-n[0] / n[2] + 1) * v->texmat[m][0] * .5f + v->texmat[m][2]; b = (n[1] / n[2] + 1) * v->texmat[m][1] * .5f + v->texmat[m][3]; }
			else a = b = -1;
		} else {
			if (q->t[i].sub && q->scaled[m]) { a = a * v->chroma[m][0] + v->chroma[m][2]; b = b * v->chroma[m][1] + v->chroma[m][3]; }
			if (q->coord[m] == HGL_RADIAL) { a = sqrtf(a * a + b * b + 1e-6f); b = .5f; }
		}
		texel(s, i, a, b, big, t[i]);
	}
	if (q->dest == HGL_D_TARGET) memcpy(d, under, 16);
	else if (q->dest == HGL_D_TEXTURE) texel(s, HGL_TEXTURES, clip[0] * v->texmatD[0] + v->texmatD[2], clip[1] * v->texmatD[1] + v->texmatD[3], big, d);
	for (i = 0; i < (int) HD2GL_UNITS; i++) if (q->s[i].used) {
		if (q->s[i].how == HGL_ONE_COLOR) memcpy(x[i], c, 16);
		else if (q->s[i].how == HGL_YCBCR) {
			const float *m = v->ycbcr[q->s[i].matrix], y0 = t[q->s[i].a][0], y1 = t[q->s[i].b][2], y2 = t[q->s[i].b][3];
			for (k = 0; k < 3; k++) x[i][k] = clamp1(y0 * m[3 * k] + y1 * m[3 * k + 1] + y2 * m[3 * k + 2] + m[9 + k]);
			x[i][3] = 1;
		} else if (q->s[i].how != HD2GL_ZERO4) { memcpy(x[i], t[q->s[i].a], 16); swizzle(q->s[i].how, x[i]); }
	}
	if (q->over) { inline_blend(q->blend, q->least, x[1], d, c, v->blend_color, x[2]); memcpy(x[1], d, 16); }
	switch (q->function) {
	case 14: for (k = 0; k < 4; k++) t[0][k] = x[0][3]; mix_lin(x[1], x[2], t[0], o); break;
	case 15: memcpy(t[0], x[0], 12); t[0][3] = x[0][1]; mix_lin(x[1], x[2], t[0], o); break;
	case 26:
		a = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		a = a > 0 ? fabsf(v->light_H[0] * n[0] + v->light_H[1] * n[1] + v->light_H[2] * n[2]) / a : 0;
		b = v->mat_n[0] - v->mat_n[0] * a + a;
		b = b != 0 ? a / b : 0;
		for (k = 0; k < 4; k++) o[k] = (k == 3 ? x[0][3] : fminf(x[0][k] * c[k] + b * v->i_specular[0] * (x[0][k] * v->mat_m[0] + v->c_specular[k]), x[0][3])) * v->c_modulation[k];
		break;
	case 27:
		for (k = 0; k < 4; k++) { x[0][k] *= c[k]; x[1][k] *= c[4 + k]; }
		inline_blend(q->light, q->light_least, x[1], x[0], c, v->blend_color, o);
		for (k = 0; k < 4; k++) o[k] = fminf(o[k], x[0][3]);
		break;
	default: shade(q->function, c, x, q->function >= HD2GL_P_MATRIX3 ? v->colors : &v->arg, o); break;
	}
	if (q->blend != HGL_NO_BLEND && !q->over) inline_blend(q->blend, q->least, o, d, c, v->blend_color, o);
}

static float factor(unsigned f, const float *s, const float *d, int k)
{
	switch (f) {
	case HD2GL_F_ZERO: return 0;
	case HD2GL_F_ONE: return 1;
	case HD2GL_F_SRC: return s[k];
	case HD2GL_F_1_SRC: return 1 - s[k];
	case HD2GL_F_DST: return d[k];
	case HD2GL_F_1_DST: return 1 - d[k];
	case HD2GL_F_SRCA: return s[3];
	case HD2GL_F_1_SRCA: return 1 - s[3];
	case HD2GL_F_DSTA: return d[3];
	default: return 1 - d[3];
	}
}

static void blend(const struct hd2gl_command *c, const float *s, const float *d, float *o)
{
	int k;
	for (k = 0; k < 4; k++) {
		float a = s[k] * factor(c->src, s, d, k), b = d[k] * factor(c->dst, s, d, k);
		switch (c->equation) {
		case HD2GL_E_ADD: o[k] = a + b; break;
		case HD2GL_E_SUB: o[k] = a - b; break;
		case HD2GL_E_REVSUB: o[k] = b - a; break;
		case HD2GL_E_MIN: o[k] = fminf(s[k], d[k]); break;
		default: o[k] = fmaxf(s[k], d[k]); break;
		}
	}
}

static double edge(const struct corner *a, const struct corner *b, double x, double y)
{
	return ((double) b->x - a->x) * (y - a->y) - ((double) b->y - a->y) * (x - a->x);
}

/* A pixel whose centre lies exactly on an edge belongs to one of the two triangles only: to the one that has it as a left or top edge */
static int inside(double e, const struct corner *a, const struct corner *b)
{
	if (e != 0) return e > 0;
	return a->y == b->y ? b->x > a->x : b->y < a->y;
}

static void triangle(struct soft *s, const struct hd2gl_command *c, const struct corner *a, const struct corner *b, const struct corner *d)
{
	static const uint8_t units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS;
	static const float none[1][4];
	const struct hd2gl_surface *t = &s->v.surface[c->target];
	const struct corner *v[3];
	unsigned pixel = hd2gl_pixel_bytes(t->format), i, k, n = s->special ? 0 : units[c->program];
	double area = edge(a, b, d->x, d->y), e[3];
	float lo[2], hi[2], big[HGL_TEXTURES + 1] = { 0 };
	int x, y, x0, x1, y0, y1;
	if (!(area > 0 || area < 0)) return;            /* no size, or not a number */
	v[0] = a; v[1] = area > 0 ? b : d; v[2] = area > 0 ? d : b;
	area = fabs(area);
	lo[0] = fminf(a->x, fminf(b->x, d->x)); hi[0] = fmaxf(a->x, fmaxf(b->x, d->x));
	lo[1] = fminf(a->y, fminf(b->y, d->y)); hi[1] = fmaxf(a->y, fmaxf(b->y, d->y));
	/* first into the box, then to int: a corner may be endlessly far away */
	x0 = (int) floorf(fminf(fmaxf(lo[0], c->x), (float) (c->x + c->w))); x1 = (int) ceilf(fmaxf(fminf(hi[0], (float) (c->x + c->w)), c->x));
	y0 = (int) floorf(fminf(fmaxf(lo[1], c->y), (float) (c->y + c->h))); y1 = (int) ceilf(fmaxf(fminf(hi[1], (float) (c->y + c->h)), c->y));
	/* larger or smaller than it is? texels per pixel, from the areas; one answer for the whole triangle */
	for (k = 0; k < n; k++) {
		const struct hd2gl_surface *q = &s->v.surface[c->unit[k].surface];
		float ua = a->u[k][0] / a->w, va = a->u[k][1] / a->w, ub = b->u[k][0] / b->w, vb = b->u[k][1] / b->w, ud = d->u[k][0] / d->w, vd = d->u[k][1] / d->w;
		big[k] = (float) (fabsf((ub - ua) * (vd - va) - (vb - va) * (ud - ua)) * q->width * q->height / area);
	}
	for (k = 0; s->special && k < HGL_TEXTURES; k++) if (s->special->t[k].used) {
		const struct hd2gl_surface *q = &s->v.surface[1 + k];
		unsigned m = s->special->t[k].image;
		float ua = a->u[m][0] / a->w, va = a->u[m][1] / a->w, ub = b->u[m][0] / b->w, vb = b->u[m][1] / b->w, ud = d->u[m][0] / d->w, vd = d->u[m][1] / d->w;
		big[k] = (float) (fabsf((ub - ua) * (vd - va) - (vb - va) * (ud - ua)) * q->width * q->height / area);
	}
	for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) {
		float w, col[8], tex[HD2GL_UNITS][4], out[4], old[4], res[4], g[3];
		uint8_t *p;
		for (i = 0; i < 3; i++) {
			const struct corner *f = v[(i + 1) % 3], *h = v[(i + 2) % 3];
			e[i] = edge(f, h, x + .5, y + .5);
			if (!inside(e[i], f, h)) break;
			g[i] = (float) (e[i] / area);
		}
		if (i < 3) continue;
		w = g[0] * v[0]->w + g[1] * v[1]->w + g[2] * v[2]->w;
		for (k = 0; k < 8; k++) col[k] = clamp1((g[0] * v[0]->c[k] + g[1] * v[1]->c[k] + g[2] * v[2]->c[k]) / w);
		p = s->image[c->target]->base + t->offset + (size_t) y * t->stride + x * pixel;
		for (k = 0; k < n && c->program < HD2GL_P_TAPS4; k++) {
			float tu = (g[0] * v[0]->u[k][0] + g[1] * v[1]->u[k][0] + g[2] * v[2]->u[k][0]) / w;
			float tv = (g[0] * v[0]->u[k][1] + g[1] * v[1]->u[k][1] + g[2] * v[2]->u[k][1]) / w;
			sample(s, &c->unit[k], tu, tv, big[k] > 1.0001f ? c->unit[k].filter & 15 : c->unit[k].filter >> 4, tex[k]);
			swizzle(c->unit[k].swizzle, tex[k]);
		}
		if (s->special) {
			float place[HD2GL_UNITS][2], normal[3], clip[2];
			for (k = 0; k < HD2GL_UNITS; k++) for (i = 0; i < 2; i++) place[k][i] = (g[0] * v[0]->u[k][i] + g[1] * v[1]->u[k][i] + g[2] * v[2]->u[k][i]) / w;
			for (k = 0; k < 3; k++) normal[k] = (g[0] * v[0]->n[k] + g[1] * v[1]->n[k] + g[2] * v[2]->n[k]) / w;
			clip[0] = (x + .5f) * 2 / t->width - 1; clip[1] = (y + .5f) * 2 / t->height - 1;
			load(t->format, p, old);
			special_pixel(s, col, (const float (*)[2]) place, normal, old, big, clip, out);
			s->pixels++;
		} else if (c->program >= HD2GL_P_TAPS4) {
			float tu = (g[0] * v[0]->u[0][0] + g[1] * v[1]->u[0][0] + g[2] * v[2]->u[0][0]) / w;
			float tv = (g[0] * v[0]->u[0][1] + g[1] * v[1]->u[0][1] + g[2] * v[2]->u[0][1]) / w;
			memset(out, 0, sizeof(out));
			for (i = 0; i < c->arguments; i++) {
				const float *tap = s->v.argument[c->argument + i];
				sample(s, &c->unit[0], tu + tap[0], tv + tap[1], big[0] > 1.0001f ? c->unit[0].filter & 15 : c->unit[0].filter >> 4, tex[0]);
				swizzle(c->unit[0].swizzle, tex[0]);
				for (k = 0; k < 4; k++) out[k] += tex[0][k] * tap[2];
			}
		} else shade(c->program, col, tex, c->arguments ? &s->v.argument[c->argument] : none, out);
		for (k = 0; k < 4; k++) out[k] = clamp1(out[k]);
		if (c->blend) {
			load(t->format, p, old);
			blend(c, out, old, res);
			store(t->format, p, res);
		} else store(t->format, p, out);
	}
}

#define NEAR_W 1e-5f
static struct corner to_corner(const struct hd2gl_surface *t, const struct hd2gl_vertex *v)
{
	struct corner c;
	int k;
	c.w = 1 / v->pos[3];
	c.x = (v->pos[0] * c.w + 1) * .5f * t->width;
	c.y = (v->pos[1] * c.w + 1) * .5f * t->height;
	for (k = 0; k < (int) HD2GL_UNITS; k++) { c.u[k][0] = v->uv[k][0] * c.w; c.u[k][1] = v->uv[k][1] * c.w; }
	for (k = 0; k < 8; k++) c.c[k] = v->color[k >> 2][k & 3] / 255.f * c.w;
	c.n[0] = c.n[1] = c.n[2] = 0;
	return c;
}

static struct corner cut(const struct hd2gl_surface *t, const struct hd2gl_vertex *a, const struct hd2gl_vertex *b)
{
	struct hd2gl_vertex m;
	struct corner c;
	float f = (NEAR_W - a->pos[3]) / (b->pos[3] - a->pos[3]);
	int k;
	m = *a;
	for (k = 0; k < 4; k++) m.pos[k] = mix(a->pos[k], b->pos[k], f);
	m.pos[3] = NEAR_W;
	for (k = 0; k < (int) HD2GL_UNITS; k++) { m.uv[k][0] = mix(a->uv[k][0], b->uv[k][0], f); m.uv[k][1] = mix(a->uv[k][1], b->uv[k][1], f); }
	c = to_corner(t, &m);
	for (k = 0; k < 8; k++) c.c[k] = mix(a->color[k >> 2][k & 3], b->color[k >> 2][k & 3], f) / 255.f * c.w;
	return c;
}

unsigned hgl_soft_special(const struct hd2gl_command *c, struct hgl_image *target, struct hgl_image *const *texture, const struct hd2gl_unit *how, unsigned opaque,
                          const struct hgl_special_vertex *v, const struct hgl_special *sp, const struct hgl_values *val)
{
	struct soft s;
	struct hd2gl_surface surface[2 + HGL_TEXTURES];
	struct hgl_image *image[2 + HGL_TEXTURES];
	struct hd2gl_unit unit[1 + HGL_TEXTURES];
	struct hd2gl_command own = *c;
	struct corner q[4];
	int n = 0, k, i;
	memset(&s, 0, sizeof(s));
	memset(surface, 0, sizeof(surface));
	for (k = 0; k < 2 + HGL_TEXTURES; k++) if ((image[k] = k ? texture[k - 1] : target)) {
		surface[k].format = image[k]->format; surface[k].offset = image[k]->offset; surface[k].stride = image[k]->stride;
		surface[k].width = (uint16_t) image[k]->w; surface[k].height = (uint16_t) image[k]->h;
	}
	for (k = 0; k < 1 + HGL_TEXTURES; k++) { unit[k] = how[k]; unit[k].surface = (uint8_t) (1 + k); }
	own.target = 0;
	s.v.surface = surface; s.image = image; s.how = unit; s.opaque = opaque; s.special = sp; s.value = val;
	for (k = 0; k < 3; k++) {
		const struct hgl_special_vertex *a = &v[k], *b = &v[(k + 1) % 3];
		if (a->v.pos[3] >= NEAR_W) {
			q[n] = to_corner(surface, &a->v);
			for (i = 0; i < 3; i++) q[n].n[i] = a->normal[i] * q[n].w;
			n++;
		}
		if ((a->v.pos[3] >= NEAR_W) != (b->v.pos[3] >= NEAR_W)) {
			q[n] = cut(surface, &a->v, &b->v);
			for (i = 0; i < 3; i++) q[n].n[i] = mix(a->normal[i], b->normal[i], (NEAR_W - a->v.pos[3]) / (b->v.pos[3] - a->v.pos[3])) * q[n].w;
			n++;
		}
	}
	if (n >= 3) triangle(&s, &own, &q[0], &q[1], &q[2]);
	if (n == 4) triangle(&s, &own, &q[0], &q[2], &q[3]);
	return s.pixels;
}

int hgl_soft_submit(const void *list, uint32_t bytes, struct hgl_image *const *images)
{
	struct soft s;
	uint32_t at, i, j;
	int r;
	memset(&s, 0, sizeof(s));
	s.image = images;
	r = hd2gl_check(list, bytes, resolve, &s, &s.v, &at);
	if (r) { hgl_log("soft: list refused, rule %d at %u", r, at); return r; }
	for (i = 0; i < s.v.list->commands; i++) {
		const struct hd2gl_command *c = &s.v.command[i];
		const struct hd2gl_surface *t = &s.v.surface[c->target];
		if (c->op == HD2GL_CLEAR) {
			unsigned pixel = hd2gl_pixel_bytes(t->format), x, y;
			float f[4];
			for (x = 0; x < 4; x++) f[x] = c->color[x] / 255.f;
			for (y = c->y; y < (unsigned) c->y + c->h; y++) for (x = c->x; x < (unsigned) c->x + c->w; x++)
				store(t->format, images[c->target]->base + t->offset + (size_t) y * t->stride + x * pixel, f);
			continue;
		}
		for (j = c->first; j < c->first + c->count; j += 3) {
			struct corner q[4];
			int n = 0, k;
			for (k = 0; k < 3; k++) {       /* what is behind the eye is cut off */
				const struct hd2gl_vertex *a = &s.v.vertex[j + k], *b = &s.v.vertex[j + (k + 1) % 3];
				if (a->pos[3] >= NEAR_W) q[n++] = to_corner(t, a);
				if ((a->pos[3] >= NEAR_W) != (b->pos[3] >= NEAR_W)) q[n++] = cut(t, a, b);
			}
			if (n >= 3) triangle(&s, c, &q[0], &q[1], &q[2]);
			if (n == 4) triangle(&s, c, &q[0], &q[2], &q[3]);
		}
	}
	return 0;
}

static void soft_release(struct hgl_image *i) { free(i->base); free(i); }

struct hgl_image *hgl_soft_image(uint32_t format, uint32_t w, uint32_t h)
{
	static uint32_t number;
	uint32_t pixel = hd2gl_pixel_bytes(format);
	struct hgl_image *i;
	if (!pixel || !w || !h || w > HD2GL_MAX_SIZE || h > HD2GL_MAX_SIZE || !(i = (struct hgl_image *) calloc(1, sizeof(*i)))) return 0;
	i->refs = 1;
	i->kind = HD2GL_BUFFER;
	i->id = ++number;
	i->format = format;
	i->w = w;
	i->h = h;
	i->stride = ((w + 31) & ~31u) * pixel;      /* what the Adreno wants of a linear texture */
	i->bytes = i->stride * h;
	i->release = soft_release;
	if (!(i->base = (uint8_t *) calloc(1, i->bytes))) { free(i); return 0; }
	return i;
}

const struct hgl_backend hgl_soft = { "software", hgl_soft_submit, hgl_soft_image, 0 };
