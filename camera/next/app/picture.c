/* Raw to colours, white balance and exposure for the HD2 camera app. Own code. */
#include "picture.h"
#include <math.h>
#include <string.h>

enum { W = HD2CAM_WIDTH, H = HD2CAM_HEIGHT, ONE = 1024 };
/* place of red in a 2x2 cell; blue lies opposite */
enum { RED_X = PIC_ORDER == 0 || PIC_ORDER == 2, RED_Y = PIC_ORDER == 2 || PIC_ORDER == 3 };

void pic_begin(struct pic_state *s) {
	memset(s, 0, sizeof *s);
	s->red = s->blue = ONE;
	s->lines = 768;                 /* what the kernel's sensor table starts with */
	s->gain = 128;
	for (int i = 0; i < 1024; i++) s->curve[i] = (uint8_t)(255 * powf(i / 1023.f, 1 / 2.2f) + .5f);
}

/* one row: 6 pixels in 8 bytes, lowest bits first */
static void row(const uint8_t *raw, int y, uint16_t *p) {
	const uint32_t *w = (const uint32_t *)(const void *)(raw + y * HD2CAM_ROW);
	for (int x = 0; x < W; x += 6, w += 2, p += 6) {
		uint32_t a = w[0], b = w[1];
		p[0] = a & 1023; p[1] = a >> 10 & 1023; p[2] = a >> 20 & 1023;
		p[3] = (a >> 30 | b << 2) & 1023; p[4] = b >> 8 & 1023; p[5] = b >> 18 & 1023;
	}
}

static uint32_t tone(const struct pic_state *s, int v, uint32_t factor) {
	v -= (int)s->black;
	if (v <= 0) return s->curve[0];
	uint32_t r = (uint32_t)v * factor >> 10;
	r += r * s->black >> 10;                                /* what the black part took away at the bright end */
	return s->curve[r > 1023 ? 1023 : r];
}
static uint32_t colour(const struct pic_state *s, int r, int g, int b) {
	return 0xff000000u | tone(s, r, s->red) << 16 | tone(s, g, ONE) << 8 | tone(s, b, s->blue);
}
/* place of sensor pixel x, y of a w x h picture in the upright one, which is h wide */
static int place(int x, int y, int w, int h) { return PIC_TURN == 1 ? x * h + (h - 1 - y) : (w - 1 - x) * h + y; }

static uint32_t limit(uint32_t v, uint32_t low, uint32_t high) { return v < low ? low : v > high ? high : v; }

void pic_small(struct pic_state *s, const uint8_t *raw, uint32_t *out) {
	uint16_t two[2][W];
	uint32_t count[65] = {0}, used = 0, all = 0;
	uint64_t sr = 0, sg = 0, sb = 0, sum = 0;
	for (int y = 0; y < H; y += 2) {
		row(raw, y, two[0]);
		row(raw, y + 1, two[1]);
		for (int x = 0; x < W; x += 2) {
			int r = two[RED_Y][x + RED_X], b = two[!RED_Y][x + !RED_X];
			int g = (two[RED_Y][x + !RED_X] + two[!RED_Y][x + RED_X]) / 2;
			out[place(x / 2, y / 2, W / 2, H / 2)] = colour(s, r, g, b);
			count[g < 64 ? g : 64]++;
			sum += g;
			all++;
			if (r < 960 && g < 960 && b < 960) { sr += r; sg += g; sb += b; used++; }      /* burnt out places have no colour */
		}
	}
	/* black: the level that only 1 in 500 lies below, 64 at most */
	uint32_t below = 0, level = 0;
	while (level < 64 && (below += count[level]) < all / 500) level++;
	s->black = (s->black * 3 + level) / 4;
	uint32_t mean = (uint32_t)(sum / all);
	s->mean = mean > s->black ? mean - s->black : 0;
	/* on average the world is grey */
	if (used > all / 10) {
		int64_t r = (int64_t)(sr / used) - s->black, g = (int64_t)(sg / used) - s->black, b = (int64_t)(sb / used) - s->black;
		if (r > 8 && g > 8 && b > 8) {
			s->red = (s->red * 3 + limit((uint32_t)(g * ONE / r), ONE / 2, ONE * 4)) / 4;
			s->blue = (s->blue * 3 + limit((uint32_t)(g * ONE / b), ONE / 2, ONE * 4)) / 4;
		}
	}
}

/* missing colours from the nearest neighbours; at the edge the row or column inside is used twice */
void pic_full(const struct pic_state *s, const uint8_t *raw, uint32_t *out) {
	uint16_t line[3][W], *up = line[0], *at = line[1], *down = line[2];
	row(raw, 1, up);
	row(raw, 0, at);
	for (int y = 0; y < H; y++) {
		row(raw, y + 1 < H ? y + 1 : H - 2, down);
		for (int x = 0; x < W; x++) {
			int l = x ? x - 1 : 1, n = x + 1 < W ? x + 1 : W - 2, r, g, b;
			int side = (at[l] + at[n]) / 2, over = (up[x] + down[x]) / 2;
			int redRow = (y & 1) == RED_Y, redColumn = (x & 1) == RED_X;
			if (redRow == redColumn) {                      /* a red or a blue one */
				int cross = (up[l] + up[n] + down[l] + down[n]) / 4;
				g = (side + over) / 2;
				r = redRow ? at[x] : cross;
				b = redRow ? cross : at[x];
			} else {                                        /* green: red beside it in a red row, else above it */
				g = at[x];
				r = redRow ? side : over;
				b = redRow ? over : side;
			}
			out[place(x, y, W, H)] = colour(s, r, g, b);
		}
		uint16_t *old = up;
		up = at; at = down; down = old;
	}
}

/* Longer first (lines, no noise), then more gain. The middle of the brightness should be about 180 of 1023. */
int pic_exposure(struct pic_state *s) {
	uint32_t now = s->lines * s->gain, mean = s->mean ? s->mean : 1;
	if (mean > 140 && mean < 230) return 0;
	uint64_t next = (uint64_t)now * 180 / mean;
	if (next > (uint64_t)now * 2) next = (uint64_t)now * 2;
	if (next < now / 2) next = now / 2;
	next = next < 4 * 32 ? 4 * 32 : next > 986 * 512 ? 986 * 512 : next;
	uint32_t lines = limit((uint32_t)(next / 32), 4, 986), gain = limit((uint32_t)(next / lines), 32, 512);
	if (lines == s->lines && gain == s->gain) return 0;
	s->lines = lines;
	s->gain = gain;
	return 1;
}
