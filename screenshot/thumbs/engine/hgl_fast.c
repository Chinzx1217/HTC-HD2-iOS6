/*
 * hgl_soft_special() for the usual cases, in whole numbers: flat pictures (no perspective), 8888 targets, the simple drawing functions and
 * the blend functions without a division. Everything else is given back untouched. The covered pixels are exactly those of hgl_soft.c,
 * because the ends of every row are found with the same test; the colours may differ by rounding (test/fast_test.c).
 */
#include <math.h>
#include <string.h>
#include "hgl_fast.h"

struct point { double x, y; };
struct plane { float start, dx, dy; };                  /* a value at x, y (pixel centres) */
struct tex {
	const uint8_t *base;
	uint32_t format, stride, pixel;
	int w, h, linear, opaque, how, ws, wt;
	struct plane u, v;                              /* in texels */
	int32_t x, y, dx, dy;                           /* 16.16, for this row */
};

static double edge(const struct point *a, const struct point *b, double x, double y) { return (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x); }
static int inside(const struct point *a, const struct point *b, double x, double y)
{
	double e = edge(a, b, x, y);
	if (e != 0) return e > 0;
	return a->y == b->y ? b->x > a->x : b->y < a->y;
}
static int covered(const struct point *p, int x, int y)
{
	return inside(&p[1], &p[2], x + .5, y + .5) && inside(&p[2], &p[0], x + .5, y + .5) && inside(&p[0], &p[1], x + .5, y + .5);
}

/* v0..v2 are the values at the three corners */
static struct plane plane_of(const struct point *p, double area, double v0, double v1, double v2)
{
	struct plane o;
	double dx = ((v1 - v0) * (p[2].y - p[0].y) - (v2 - v0) * (p[1].y - p[0].y)) / area;
	double dy = ((v2 - v0) * (p[1].x - p[0].x) - (v1 - v0) * (p[2].x - p[0].x)) / area;
	o.dx = (float) dx; o.dy = (float) dy;
	o.start = (float) (v0 + (.5 - p[0].x) * dx + (.5 - p[0].y) * dy);
	return o;
}
static float at(const struct plane *p, int x, int y) { return p->start + p->dx * (float) x + p->dy * (float) y; }

static int wrap(int i, int n, int mode)
{
	int m;
	if ((unsigned) i < (unsigned) n) return i;
	if (mode == HD2GL_CLAMP) return i < 0 ? 0 : n - 1;
	if (mode == HD2GL_REPEAT) return ((i % n) + n) % n;
	m = ((i % (2 * n)) + 2 * n) % (2 * n);
	return m < n ? m : 2 * n - 1 - m;
}

static inline void load(uint32_t format, const uint8_t *p, int *c)
{
	switch (format) {
	case HD2GL_BGRA8: c[0] = p[2]; c[1] = p[1]; c[2] = p[0]; c[3] = p[3]; break;
	case HD2GL_RGBA8: c[0] = p[0]; c[1] = p[1]; c[2] = p[2]; c[3] = p[3]; break;
	case HD2GL_A8: c[0] = c[1] = c[2] = 0; c[3] = p[0]; break;
	case HD2GL_L8: c[0] = c[1] = c[2] = p[0]; c[3] = 255; break;
	default: c[0] = c[1] = c[2] = p[0]; c[3] = p[1]; break;         /* LA8 */
	}
}

static inline void texel(struct tex *t, int *c)
{
	int k;
	if (!t->linear) {
		load(t->format, t->base + (size_t) wrap(t->y >> 16, t->h, t->wt) * t->stride + wrap(t->x >> 16, t->w, t->ws) * t->pixel, c);
	} else {
		int x = t->x - 0x8000, y = t->y - 0x8000, fx = (x >> 8 & 255), fy = (y >> 8 & 255);
		int x0 = wrap(x >> 16, t->w, t->ws), y0 = wrap(y >> 16, t->h, t->wt);
		const uint8_t *row = t->base + (size_t) y0 * t->stride;
		load(t->format, row + x0 * t->pixel, c);
		if (fx | fy) {
			int x1 = wrap((x >> 16) + 1, t->w, t->ws), b[4], d[4], e[4];
			const uint8_t *next = t->base + (size_t) wrap((y >> 16) + 1, t->h, t->wt) * t->stride;
			load(t->format, row + x1 * t->pixel, b);
			load(t->format, next + x0 * t->pixel, d);
			load(t->format, next + x1 * t->pixel, e);
			for (k = 0; k < 4; k++) c[k] = ((c[k] * (256 - fx) + b[k] * fx) * (256 - fy) + (d[k] * (256 - fx) + e[k] * fx) * fy + 0x8000) >> 16;
		}
	}
	t->x += t->dx; t->y += t->dy;
	if (t->opaque) c[3] = 255;
	switch (t->how) {
	case HD2GL_OPAQUE: c[3] = 255; break;
	case HD2GL_AAAA: c[0] = c[1] = c[2] = c[3]; break;
	case HD2GL_ONLY_A: c[0] = c[1] = c[2] = 0; break;
	}
}

static inline int limit(int v) { return v < 0 ? 0 : v > 65025 ? 65025 : v; }
static inline int div255(int v) { v += 128; return (v + (v >> 8)) >> 8; }       /* 0..65025, rounded */
static inline int mul(int a, int b) { return div255(a * b); }
static inline int mul3(int a, int b, int c) { return (int) (((unsigned) (a * b) * (unsigned) c + 32512u) / 65025u); }
static inline int least_of(int a, int b) { return a < b ? a : b; }
static inline int most_of(int a, int b) { return a > b ? a : b; }

static int blend_known(int f) { return f == HGL_NO_BLEND || (f < 0x15 && (f < 0x10 || f > 0x12)) || f == 0x15 || f == 0x16 || f == 0x17 || (f >= 0x1b && f <= 0x22); }

/* everything here is 0..255; the products are 255 times as large. The formulas are those of inline_blend() in hgl_soft.c */
static inline void mix_in(int f, int least, const int *S, const int *D, int *R)
{
	int sa = S[3], da = D[3], r[4], q, k;
	for (k = 0; k < 4; k++) {
		int s = S[k], d = D[k], v;
		if (f >= 0x15) {
			v = d * (255 - sa) + s * (255 - da);
			if (k == 3) { r[3] = v + da * sa; continue; }
			switch (f) {
			case 0x15: q = 2 * d < da ? 2 * d * s : 2 * (s * da + d * (sa - s)) - sa * da; break;
			case 0x16: q = least_of(d * sa, s * da); break;
			case 0x17: q = most_of(d * sa, s * da); break;
			case 0x1b: q = 2 * s < sa ? 2 * d * s : sa * da - 2 * (da - d) * (sa - s); break;
			case 0x1c: q = d * sa - s * da; if (q < 0) q = -q; break;
			case 0x1d: q = d * sa + s * (da - 2 * d); break;
			case 0x1e: q = s * da - d * sa; break;
			case 0x1f: q = d * sa - da * (sa - s); break;
			case 0x20: q = d * sa + s * da; break;
			case 0x21: q = d * sa - da * (sa - 2 * s); break;
			default: q = 2 * s < sa ? least_of(d * sa, 2 * s * da) : most_of(d * sa, 2 * s * da - da * sa); break;
			}
			r[k] = v + q;
			continue;
		}
		switch (f) {
		case 0: v = 0; break;
		case 1: v = s * 255; break;
		case 2: v = s * 255 + d * (255 - sa); break;
		case 3: v = s * da; break;
		case 4: v = s * (255 - da); break;
		case 5: v = s * da + d * (255 - sa); break;
		case 6: v = s * (255 - da) + d * 255; break;
		case 7: v = d * sa; break;
		case 8: v = d * (255 - sa); break;
		case 9: v = s * (255 - da) + d * sa; break;
		case 10: v = s * (255 - da) + d * (255 - sa); break;
		case 11: v = (s + d) * 255; break;
		case 12: v = (d - s) * 255; break;
		case 13: v = (s - d) * 255; break;
		case 14: v = s * d; break;
		case 15: v = limit((k == 3 ? sa + da : sa + da - s - d) * 255); break;
		case 0x13: v = d * (255 - sa) + s * (255 - da) + d * s; break;
		default: v = (d + s) * 255 - d * s; break;                      /* 0x14 */
		}
		r[k] = v;
	}
	if (f == 15) for (k = 0; k < 3; k++) r[k] = r[3] - r[k];
	for (k = 0; k < 4; k++) R[k] = div255(limit(r[k]));
	if (least) for (k = 0; k < 3; k++) R[k] = least_of(R[k], R[3]);
}

/* One row. Inlined with constants for the two places where the pixels of iOS are, so that the choices are made outside of the loop */
static inline __attribute__((always_inline)) void row(uint8_t *p, int count, int bgra, int function, int f, int least, int over, struct tex *t, const int *flat, int32_t *c, const int32_t *dc)
{
	int red = bgra ? 2 : 0;
	while (count--) {
		int C[8], s[4], m[4], S[4], D[4], k;
		if (flat) for (k = 0; k < 8; k++) C[k] = flat[k];
		else for (k = 0; k < 8; k++) { int v = c[k] >> 16; C[k] = v < 0 ? 0 : v > 255 ? 255 : v; c[k] += dc[k]; }
		if (function != HD2GL_P_COLOR && function != HD2GL_P_COLOR_COLORA) texel(&t[0], s);
		switch (function) {
		case HD2GL_P_COLOR: for (k = 0; k < 4; k++) S[k] = C[k]; break;
		case HD2GL_P_TEX: for (k = 0; k < 4; k++) S[k] = s[k]; break;
		case HD2GL_P_COLOR_TEX: for (k = 0; k < 4; k++) S[k] = mul(C[k], s[k]); break;
		case HD2GL_P_MASK: texel(&t[1], m); for (k = 0; k < 4; k++) S[k] = mul3(C[k], s[k], m[3]); break;
		case HD2GL_P_MASK_INV: texel(&t[1], m); for (k = 0; k < 4; k++) S[k] = mul3(C[k], s[k], 255 - m[3]); break;
		case HD2GL_P_COLOR_TEXA: for (k = 0; k < 4; k++) S[k] = mul(C[k], s[3]); break;
		case HD2GL_P_COLOR_TEXA_INV: for (k = 0; k < 4; k++) S[k] = mul(C[k], 255 - s[3]); break;
		default: for (k = 0; k < 4; k++) S[k] = mul(C[k], C[7]); break;
		}
		D[0] = p[red]; D[1] = p[1]; D[2] = p[2 - red]; D[3] = p[3];
		if (f != HGL_NO_BLEND) mix_in(f, least, S, D, S);
		if (over) for (k = 0; k < 4; k++) S[k] = least_of(255, S[k] + mul(D[k], 255 - S[3]));
		p[red] = (uint8_t) S[0]; p[1] = (uint8_t) S[1]; p[2 - red] = (uint8_t) S[2]; p[3] = (uint8_t) S[3];
		p += 4;
	}
}

unsigned hgl_fast_special(const struct hd2gl_command *c, struct hgl_image *target, struct hgl_image *const *texture, const struct hd2gl_unit *how, unsigned opaque,
                          const struct hgl_special_vertex *v, const struct hgl_special *q)
{
	static const uint8_t units[13] = { 0, 1, 1, 2, 2, 9, 9, 9, 9, 1, 1, 9, 0 };
	struct point p[3];
	struct plane colour[8];
	struct tex t[2];
	int flat[8], one = 1, over = 0, i, k, x, y, x0, x1, y0, y1, order[3] = { 0, 1, 2 };
	double area, lo, hi;
	float w = v[0].v.pos[3];
	unsigned pixels = 0;

	if (q->function >= 13 || units[q->function] > 2 || q->over || !blend_known(q->blend) || (q->blend != HGL_NO_BLEND && q->dest != HGL_D_TARGET)) return HGL_NOT_FAST;
	if (target->format != HD2GL_BGRA8 && target->format != HD2GL_RGBA8) return HGL_NOT_FAST;
	if (c->blend) {
		if (c->equation != HD2GL_E_ADD || c->src != HD2GL_F_ONE) return HGL_NOT_FAST;
		if (c->dst == HD2GL_F_1_SRCA) over = 1;
		else if (c->dst != HD2GL_F_ZERO) return HGL_NOT_FAST;
	}
	if (!(w >= 1e-5f) || v[1].v.pos[3] != w || v[2].v.pos[3] != w) return HGL_NOT_FAST;
	for (i = 0; i < 3; i++) {                               /* the same roundings as to_corner() */
		float iw = 1 / w;
		p[i].x = (v[i].v.pos[0] * iw + 1) * .5f * target->w;
		p[i].y = (v[i].v.pos[1] * iw + 1) * .5f * target->h;
		if (!(fabs(p[i].x) < 16000 && fabs(p[i].y) < 16000)) return HGL_NOT_FAST;
	}
	area = edge(&p[0], &p[1], p[2].x, p[2].y);
	if (!(area > 0 || area < 0)) return 0;
	if (area < 0) { struct point m = p[1]; p[1] = p[2]; p[2] = m; order[1] = 2; order[2] = 1; area = -area; }
	for (i = 0; i < units[q->function]; i++) {
		const struct hgl_image *m;
		int n, un;
		double a[3], b[3];
		if (!q->s[i].used || q->s[i].how == HGL_ONE_COLOR || q->s[i].how == HGL_YCBCR) return HGL_NOT_FAST;
		if (q->s[i].how != HD2GL_TEXEL && q->s[i].how != HD2GL_OPAQUE && q->s[i].how != HD2GL_AAAA && q->s[i].how != HD2GL_ONLY_A) return HGL_NOT_FAST;
		n = q->s[i].a;
		if (n >= HGL_TEXTURES || !q->t[n].used || !(m = texture[n])) return HGL_NOT_FAST;
		un = q->t[n].image;
		if (q->coord[un] != HGL_UV || (q->t[n].sub && q->scaled[un])) return HGL_NOT_FAST;
		if (m->format != HD2GL_BGRA8 && m->format != HD2GL_RGBA8 && m->format != HD2GL_A8 && m->format != HD2GL_L8 && m->format != HD2GL_LA8) return HGL_NOT_FAST;
		for (k = 0; k < 3; k++) {
			a[k] = (double) v[order[k]].v.uv[un][0] * m->w; b[k] = (double) v[order[k]].v.uv[un][1] * m->h;
			if (!(fabs(a[k]) < 16000 && fabs(b[k]) < 16000)) return HGL_NOT_FAST;
		}
		t[i].base = m->base + m->offset; t[i].format = m->format; t[i].stride = m->stride; t[i].pixel = hd2gl_pixel_bytes(m->format);
		t[i].w = (int) m->w; t[i].h = (int) m->h; t[i].how = q->s[i].how; t[i].opaque = opaque >> n & 1;
		t[i].ws = how[n].wrap & 15; t[i].wt = how[n].wrap >> 4;
		t[i].linear = fabs((a[1] - a[0]) * (b[2] - b[0]) - (b[1] - b[0]) * (a[2] - a[0])) / area > 1.0001 ? how[n].filter & 15 : how[n].filter >> 4;
		t[i].u = plane_of(p, area, a[0], a[1], a[2]);
		t[i].v = plane_of(p, area, b[0], b[1], b[2]);
		if (!(fabsf(t[i].u.dx) < 8000 && fabsf(t[i].v.dx) < 8000)) return HGL_NOT_FAST;
		t[i].dx = (int32_t) lrintf(t[i].u.dx * 65536); t[i].dy = (int32_t) lrintf(t[i].v.dx * 65536);
	}
	for (k = 0; k < 8; k++) {
		int a = v[0].v.color[k >> 2][k & 3], b = v[1].v.color[k >> 2][k & 3], d = v[2].v.color[k >> 2][k & 3];
		flat[k] = a;
		if (a != b || a != d) one = 0;
	}
	if (!one) for (k = 0; k < 8; k++) colour[k] = plane_of(p, area, v[order[0]].v.color[k >> 2][k & 3], v[order[1]].v.color[k >> 2][k & 3], v[order[2]].v.color[k >> 2][k & 3]);

	lo = fmin(p[0].y, fmin(p[1].y, p[2].y)); hi = fmax(p[0].y, fmax(p[1].y, p[2].y));
	y0 = most_of((int) floor(lo), c->y); y1 = least_of((int) ceil(hi), c->y + c->h);
	for (y = y0; y < y1; y++) {
		uint8_t *line;
		int32_t col[8], step[8];
		/* where the row's middle line crosses the edges; then the exact test at both ends */
		double cy = y + .5, l = 1e9, r = -1e9;
		for (i = 0; i < 3; i++) {
			const struct point *a = &p[i], *b = &p[(i + 1) % 3];
			double e;
			if ((a->y < cy) == (b->y < cy)) continue;
			e = a->x + (b->x - a->x) * (cy - a->y) / (b->y - a->y);
			if (e < l) l = e;
			if (e > r) r = e;
		}
		if (l > r) {                                    /* only touched: a corner or a level edge exactly in the middle of the row */
			l = fmin(p[0].x, fmin(p[1].x, p[2].x)); r = fmax(p[0].x, fmax(p[1].x, p[2].x));
		}
		x0 = most_of((int) floor(l) - 1, c->x); x1 = least_of((int) ceil(r) + 1, c->x + c->w);
		while (x0 < x1 && !covered(p, x0, y)) x0++;
		while (x1 > x0 && !covered(p, x1 - 1, y)) x1--;
		if (x0 >= x1) continue;
		for (i = 0; i < units[q->function]; i++) {
			t[i].x = (int32_t) lrintf(at(&t[i].u, x0, y) * 65536.f);
			t[i].y = (int32_t) lrintf(at(&t[i].v, x0, y) * 65536.f);
		}
		if (!one) for (k = 0; k < 8; k++) { col[k] = (int32_t) lrintf(at(&colour[k], x0, y) * 65536.f) + 0x8000; step[k] = (int32_t) lrintf(colour[k].dx * 65536.f); }
		line = target->base + target->offset + (size_t) y * target->stride + x0 * 4;
		x = x1 - x0;
		pixels += (unsigned) x;
#define ROW(function, f) row(line, x, target->format == HD2GL_BGRA8, function, f, q->least, over, t, one ? flat : 0, col, step)
		if (one && q->blend == 0x15) switch (q->function) {     /* overlay: the bars and texts over the wallpaper */
		case HD2GL_P_COLOR: ROW(HD2GL_P_COLOR, 0x15); continue;
		case HD2GL_P_TEX: ROW(HD2GL_P_TEX, 0x15); continue;
		case HD2GL_P_COLOR_TEX: ROW(HD2GL_P_COLOR_TEX, 0x15); continue;
		}
		ROW(q->function, q->blend);
#undef ROW
	}
	return pixels;
}
