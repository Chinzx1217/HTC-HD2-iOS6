/* hgl_fast.c against hgl_soft_special(): the same random drawings with both, on the PC. usage: fast_test [ROUNDS] */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../engine/hgl_fast.h"

void hgl_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); puts(""); }
static uint32_t seed = 12345;
static uint32_t rnd(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }
static float rf(void) { return rnd(65536) / 65535.f; }

static struct hgl_image *picture(uint32_t format, uint32_t w, uint32_t h)
{
	struct hgl_image *i = hgl_soft_image(format, w, h);
	uint32_t k, x, y, pixel = hd2gl_pixel_bytes(format);
	for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
		uint8_t *p = i->base + y * i->stride + x * pixel;
		unsigned a = rnd(4) ? rnd(256) : 255;
		for (k = 0; k < pixel; k++) p[k] = (uint8_t) (pixel == 4 ? k == 3 ? a : rnd(a + 1) : rnd(256));        /* premultiplied, as iOS has them */
	}
	return i;
}

int main(int argc, char **argv)
{
	static const uint8_t functions[] = { 0, 1, 2, 3, 4, 9, 10, 12 }, hows[] = { HD2GL_TEXEL, HD2GL_OPAQUE, HD2GL_AAAA, HD2GL_ONLY_A };
	static const uint32_t formats[] = { HD2GL_BGRA8, HD2GL_RGBA8, HD2GL_A8, HD2GL_L8, HD2GL_LA8 };
	static unsigned worst[64], much[64], by[64];
	unsigned rounds = argc > 1 ? (unsigned) atoi(argv[1]) : 40000, n, k, mine = 0, bad = 0, places = 0, unexplained = 0, histogram[5] = { 0 };
	for (n = 0; n < rounds; n++) {
		uint32_t f = rnd(2) ? HD2GL_BGRA8 : HD2GL_RGBA8, w = 1 + rnd(70), h = 1 + rnd(50), x, y;
		struct hgl_image *t = picture(f, w, h), *image[HGL_TEXTURES + 1] = { 0 };
		uint8_t *before = malloc(t->bytes), *fast = malloc(t->bytes);
		struct hd2gl_command c;
		struct hd2gl_unit how[HGL_TEXTURES + 1];
		struct hgl_special q;
		struct hgl_special_vertex v[3];
		static struct hgl_values val;
		unsigned opaque = rnd(4) ? 0 : rnd(4), r1, r2, bl, here = 0;
		int straight = rnd(2), flat = rnd(3);
		float W = rnd(2) ? 1 : .25f + 4 * rf();
		memset(&c, 0, sizeof(c)); memset(how, 0, sizeof(how)); memset(&q, 0, sizeof(q)); memset(v, 0, sizeof(v));
		memcpy(before, t->base, t->bytes);
		c.x = (uint16_t) rnd(w); c.y = (uint16_t) rnd(h); if (rnd(2)) c.x = c.y = 0;
		c.w = (uint16_t) (1 + rnd(w - c.x)); c.h = (uint16_t) (1 + rnd(h - c.y));
		if (rnd(2)) { c.w = (uint16_t) (w - c.x); c.h = (uint16_t) (h - c.y); }
		c.blend = (uint8_t) !rnd(3); c.src = HD2GL_F_ONE; c.dst = rnd(3) ? HD2GL_F_1_SRCA : HD2GL_F_ZERO;
		q.on = 1; q.function = functions[rnd(8)];
		bl = rnd(0x24);
		q.blend = (uint8_t) bl; q.dest = HGL_D_TARGET; q.least = (uint8_t) !rnd(4);
		for (k = 0; k < 2; k++) {
			image[k] = picture(formats[rnd(5)], 1 + rnd(40), 1 + rnd(40));
			q.t[k].used = 1; q.t[k].unit = q.t[k].image = (uint8_t) k;
			q.s[k].used = 1; q.s[k].how = hows[rnd(4)]; q.s[k].a = (uint8_t) k;
			how[k].filter = (uint8_t) (rnd(2) | rnd(2) << 4); how[k].wrap = (uint8_t) (rnd(3) | rnd(3) << 4);
		}
		for (k = 0; k < 3; k++) {
			float px, py;
			if (straight) { px = (float) (k == 1 ? (int) w : 0); py = (float) (k == 2 ? (int) h : 0); if (rnd(8) == 0) px += .5f; }
			else { px = (rf() * 1.6f - .3f) * w; py = (rf() * 1.6f - .3f) * h; if (rnd(2)) { px = (float) (int) px + .5f * rnd(2); py = (float) (int) py + .5f * rnd(2); } }
			v[k].v.pos[0] = (px * 2 / w - 1) * W; v[k].v.pos[1] = (py * 2 / h - 1) * W; v[k].v.pos[3] = W;
			for (x = 0; x < 2; x++) {
				if (straight) { v[k].v.uv[x][0] = px / image[x]->w; v[k].v.uv[x][1] = py / image[x]->h; }       /* texel on pixel */
				else { v[k].v.uv[x][0] = rf() * 3 - 1; v[k].v.uv[x][1] = rf() * 3 - 1; }
			}
			for (x = 0; x < 8; x++) v[k].v.color[x >> 2][x & 3] = flat && k ? v[0].v.color[x >> 2][x & 3] : (uint8_t) rnd(256);
		}
		r1 = hgl_fast_special(&c, t, image, how, opaque, v, &q);
		memcpy(fast, t->base, t->bytes);
		if (r1 == HGL_NOT_FAST) {
			if (memcmp(fast, before, t->bytes)) { printf("round %u: given back but touched\n", n); bad++; }
		} else {
			mine++;
			memcpy(t->base, before, t->bytes);
			r2 = hgl_soft_special(&c, t, image, how, opaque, v, &q, &val);
			if (r1 != r2) { if (places++ < 5) printf("round %u: %u pixels, reference %u\n", n, r1, r2); }
			for (y = 0; y < h; y++) for (x = 0; x < w * 4; x++) {
				int d = abs((int) fast[y * t->stride + x] - (int) t->base[y * t->stride + x]);
				if ((unsigned) d > here) here = (unsigned) d;
				histogram[d > 4 ? 4 : d]++;
			}
			/* a texture read without filter exactly between two texels may take either one; everything else may only be rounded */
			by[q.blend]++;
			if (here > worst[q.blend]) worst[q.blend] = here;
			if (here > 4) { much[q.blend]++; if ((how[0].filter & how[1].filter) == 0x11) unexplained++; }
		}
		for (k = 0; k < 2; k++) image[k]->release(image[k]);
		t->release(t); free(before); free(fast);
	}
	printf("%u of %u drawings are for the fast way; other number of pixels: %u; touched though given back: %u\n", mine, rounds, places, bad);
	printf("more than 4 off although nothing was read without filter: %u\n", unexplained);
	printf("bytes equal %u, off by 1: %u, 2: %u, 3: %u, more: %u\n", histogram[0], histogram[1], histogram[2], histogram[3], histogram[4]);
	for (k = 0; k < 64; k++) if (by[k]) printf("  blend %#x: %u drawings, worst difference %u, with more than 4: %u\n", k, by[k], worst[k], much[k]);
	{       /* speed: a status bar */
		struct hgl_image *t = picture(HD2GL_BGRA8, 480, 100), *image[HGL_TEXTURES + 1] = { picture(HD2GL_BGRA8, 480, 100) };
		struct hd2gl_command c; struct hd2gl_unit how[HGL_TEXTURES + 1]; struct hgl_special q; struct hgl_special_vertex v[3]; static struct hgl_values val;
		clock_t a, b, d;
		memset(&c, 0, sizeof(c)); memset(how, 0, sizeof(how)); memset(&q, 0, sizeof(q)); memset(v, 0, sizeof(v));
		c.w = 480; c.h = 100; q.function = HD2GL_P_COLOR_TEX; q.blend = 0x15; q.dest = HGL_D_TARGET;
		q.t[0].used = q.s[0].used = 1; how[0].filter = 0x11;
		for (k = 0; k < 3; k++) { v[k].v.pos[0] = k == 1 ? 3.f : -1.f; v[k].v.pos[1] = k == 2 ? 3.f : -1.f; v[k].v.pos[3] = 1; v[k].v.uv[0][0] = k == 1 ? 2.f : 0; v[k].v.uv[0][1] = k == 2 ? 2.f : 0; memset(v[k].v.color, 200, 8); }
		a = clock(); for (n = 0; n < 100; n++) hgl_soft_special(&c, t, image, how, 0, v, &q, &val);
		b = clock(); for (n = 0; n < 100; n++) hgl_fast_special(&c, t, image, how, 0, v, &q);
		d = clock();
		printf("this PC, 480 x 100 overlay: plain %.0f us, fast %.0f us\n", (b - a) * 1e6 / CLOCKS_PER_SEC / 100, (d - b) * 1e6 / CLOCKS_PER_SEC / 100);
	}
	return bad || places || unexplained ? 1 : 0;
}
