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
	pic_meaning(s, NULL);
	for (int i = 0; i < 1024; i++) s->curve[i] = (uint8_t)(255 * powf(i / 1023.f, 1 / 2.2f) + .5f);
}

/* one row: 6 pixels in 8 bytes, lowest bits first */
static void row(const uint8_t *raw, int y, int wide, int bytes, uint16_t *p) {
	const uint32_t *w = (const uint32_t *)(const void *)(raw + y * bytes);
	for (int x = 0; x < wide; x += 6, w += 2, p += 6) {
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
/* place of sensor pixel x, y of a w x h picture in the upright one, which is h wide */
static int place(int x, int y, int w, int h) { return PIC_TURN == 1 ? x * h + (h - 1 - y) : (w - 1 - x) * h + y; }

static uint32_t limit(uint32_t v, uint32_t low, uint32_t high) { return v < low ? low : v > high ? high : v; }

/* sums over a picture -> black, brightness and balance for the next one */
struct sums { uint32_t count[65], used, all, sr, sg, sb, sum; };
static void settle(struct pic_state *s, const struct sums *m) {
	if (!m->all) return;
	/* black: the level that only 1 in 500 lies below, 64 at most */
	uint32_t below = 0, level = 0;
	while (level < 64 && (below += m->count[level]) < m->all / 500) level++;
	s->black = (s->black * 3 + level) / 4;
	uint32_t mean = m->sum / m->all;
	s->mean = mean > s->black ? mean - s->black : 0;
	/* on average the world is grey */
	if (m->used > m->all / 10) {
		int64_t r = (int64_t)(m->sr / m->used) - s->black, g = (int64_t)(m->sg / m->used) - s->black, b = (int64_t)(m->sb / m->used) - s->black;
		if (r > 8 && g > 8 && b > 8) {
			s->red = (s->red * 3 + limit((uint32_t)(g * ONE / r), ONE / 2, ONE * 4)) / 4;
			s->blue = (s->blue * 3 + limit((uint32_t)(g * ONE / b), ONE / 2, ONE * 4)) / 4;
		}
	}
}

void pic_small(struct pic_state *s, const uint8_t *raw, uint32_t *out) {
	uint8_t tr[1024], tg[1024], tb[1024];                   /* tone() of every value, once per picture instead of three times per point */
	struct sums m = {{0}, 0, 0, 0, 0, 0, 0};                /* 38880 points of 1023 fit */
	for (int i = 0; i < 1024; i++) { tr[i] = (uint8_t)tone(s, i, s->red); tg[i] = (uint8_t)tone(s, i, ONE); tb[i] = (uint8_t)tone(s, i, s->blue); }
	const int step = PIC_TURN == 1 ? H / 2 : -(H / 2);
	for (int y = 0; y < H; y += 2) {
		const uint32_t *w = (const uint32_t *)(const void *)(raw + y * HD2CAM_ROW), *v = w + HD2CAM_ROW / 4;
		const int measure = !(y & 2);                   /* every other row is enough for black, brightness and balance */
		uint32_t *to = out + place(0, y / 2, W / 2, H / 2);
		for (int x = 0; x < W; x += 6, w += 2, v += 2) {
			const uint32_t a = w[0], b = w[1], c = v[0], d = v[1];
			/* the six points above and below as three pairs, 10 bits each */
			const uint32_t up[3] = {a, a >> 20 | b << 12, b >> 8}, down[3] = {c, c >> 20 | d << 12, d >> 8};
			for (int i = 0; i < 3; i++, to += step) {
				const uint32_t cell[2][2] = {{up[i] & 1023, up[i] >> 10 & 1023}, {down[i] & 1023, down[i] >> 10 & 1023}};
				const uint32_t red = cell[RED_Y][RED_X], blue = cell[!RED_Y][!RED_X], green = (cell[RED_Y][!RED_X] + cell[!RED_Y][RED_X]) / 2;
				*to = 0xff000000u | (uint32_t)tr[red] << 16 | (uint32_t)tg[green] << 8 | tb[blue];
				if (!measure) continue;
				m.count[green < 64 ? green : 64]++;
				m.sum += green;
				m.all++;
				if (red < 960 && green < 960 && blue < 960) { m.sr += red; m.sg += green; m.sb += blue; m.used++; }     /* burnt out places have no colour */
			}
		}
	}
	settle(s, &m);
}

/* The chip was told: Cb = 128 (b-g) - 43 (r-g), Cr = 128 (r-g) - 21 (b-g), both / 256 (vfe_colours in the kernel). Not proved before a phone has said it:
 * which of the two comes first in memory, and whether the second factor is multiplied with the first one. */
int pic_meaning(struct pic_state *s, const int64_t *proof) {
	static const double known[4][4] = {                     /* first byte: of b-g, of r-g; second byte: the same */
		{-21 / 256., .5, .5, -43 / 256.}, {.5, -43 / 256., -21 / 256., .5}, {-21 / 512., .5, .5, -43 / 512.}, {.5, -43 / 512., -21 / 512., .5}};
	double m[4];
	int which = 0;
	memcpy(m, known[0], sizeof m);
	if (proof && proof[0] == 1) {
		const double xx = proof[2], xy = proof[3], yy = proof[4], xc = proof[5], yc = proof[6], xd = proof[7], yd = proof[8], det = xx * yy - xy * xy;
		double best = 0;
		for (int i = 0; i < 4; i++) {
			const double *k = known[i];
			double wrong = k[0] * k[0] * xx + 2 * k[0] * k[1] * xy + k[1] * k[1] * yy - 2 * (k[0] * xc + k[1] * yc)
				+ k[2] * k[2] * xx + 2 * k[2] * k[3] * xy + k[3] * k[3] * yy - 2 * (k[2] * xd + k[3] * yd);
			if (!i || wrong < best) { best = wrong; which = i; }
		}
		memcpy(m, known[which], sizeof m);
		if (xx > 48 * 48 && yy > 48 * 48 && det > .03 * xx * yy) {      /* enough different colours in the scene: measured */
			const double f[4] = {(xc * yy - yc * xy) / det, (yc * xx - xc * xy) / det, (xd * yy - yd * xy) / det, (yd * xx - xd * xy) / det};
			if (fabs(f[0] * f[3] - f[1] * f[2]) > .05) { memcpy(m, f, sizeof m); which = 4; }
		}
	}
	const double d = m[0] * m[3] - m[1] * m[2], back[4] = {m[3] / d, -m[1] / d, -m[2] / d, m[0] / d};
	for (int i = 0; i < 2; i++) {
		s->bg[i] = (int32_t)lrint(fmax(-2048, fmin(2048, back[i] * 256)));
		s->rg[i] = (int32_t)lrint(fmax(-2048, fmin(2048, back[2 + i] * 256)));
	}
	return which;
}

void pic_chip(struct pic_state *s, const uint8_t *planes, int w, int h, uint32_t *out) {
	enum { MID = 384 };                                     /* brightness 0..255 and a colour part of -380..380 stay inside 1024 */
	uint8_t tr[1024], tg[1024], tb[1024];
	struct sums m = {{0}, 0, 0, 0, 0, 0, 0};
	for (int i = 0; i < 1024; i++) {
		int v = i < MID ? 0 : i > MID + 255 ? 1023 : (i - MID) * 4 + 2;
		tr[i] = (uint8_t)tone(s, v, s->red); tg[i] = (uint8_t)tone(s, v, ONE); tb[i] = (uint8_t)tone(s, v, s->blue);
	}
	const int step = PIC_TURN == 1 ? h : -h, below = PIC_TURN == 1 ? -1 : 1;        /* one point to the right, one line down in the sensor's picture */
	for (int y = 0; y < h; y += 2) {
		const uint8_t *a = planes + y * w, *b = a + w, *c = planes + w * h + y / 2 * w;
		uint32_t *to = out + place(0, y, w, h);
		const int measure = !(y & 2);
		for (int x = 0; x < w; x += 2, a += 2, b += 2, c += 2, to += 2 * step) {
			const int p = c[0] - 128, q = c[1] - 128, bg = (s->bg[0] * p + s->bg[1] * q) >> 8, rg = (s->rg[0] * p + s->rg[1] * q) >> 8;
			int g = -((77 * rg + 29 * bg) >> 8), r = g + rg, u = g + bg;
			g = g < -380 ? -380 : g > 380 ? 380 : g; r = r < -380 ? -380 : r > 380 ? 380 : r; u = u < -380 ? -380 : u > 380 ? 380 : u;
			const uint8_t *R = tr + MID + r, *G = tg + MID + g, *B = tb + MID + u;
#define POINT(v) (0xff000000u | (uint32_t)R[v] << 16 | (uint32_t)G[v] << 8 | B[v])
			to[0] = POINT(a[0]);
			to[below] = POINT(b[0]);
			to[step] = POINT(a[1]);
			to[step + below] = POINT(b[1]);
#undef POINT
			if (!measure) continue;
			const int light = a[0] + a[1] + b[0] + b[1];            /* times 4: the 0..1023 of the raw way */
			const int green = light + g * 4, red = light + r * 4, blue = light + u * 4;
			const uint32_t v = green < 0 ? 0 : green > 1023 ? 1023 : (uint32_t)green;
			m.count[v < 64 ? v : 64]++;
			m.sum += v;
			m.all++;
			if (red >= 0 && red < 960 && green >= 0 && green < 960 && blue >= 0 && blue < 960) { m.sr += (uint32_t)red; m.sg += (uint32_t)green; m.sb += (uint32_t)blue; m.used++; }
		}
	}
	settle(s, &m);
}

/* missing colours from the nearest neighbours; at the edge the row or column inside is used twice */
void pic_photo(const struct pic_state *s, const uint8_t *raw, int w, int h, int bytes, int same, uint32_t *out) {
	uint16_t line[3][PIC_MOST_W], *up = line[0], *at = line[1], *down = line[2];
	uint8_t tr[1024], tg[1024], tb[1024];
	uint32_t more = ONE;
	if (same) {                                             /* the sensor adds lines together in the preview; a photo has every line by itself */
		uint32_t sum = 0, n = 0;
		for (int y = h / 32; y < h; y += h / 16) {
			row(raw, y, w, bytes, at);
			for (int x = !RED_X ^ (y & 1) ^ RED_Y; x < w; x += 32) { sum += at[x]; n++; }
		}
		sum = n ? sum / n : 0;
		if (sum > s->black + 4 && s->mean) more = limit(s->mean * ONE / (sum - s->black), ONE / 2, ONE * 2);
	}
	for (int i = 0; i < 1024; i++) {
		tr[i] = (uint8_t)tone(s, i, s->red * more / ONE); tg[i] = (uint8_t)tone(s, i, more); tb[i] = (uint8_t)tone(s, i, s->blue * more / ONE);
	}
	const int step = PIC_TURN == 1 ? h : -h;
	row(raw, 1, w, bytes, up);
	row(raw, 0, w, bytes, at);
	for (int y = 0; y < h; y++) {
		uint32_t *to = out + place(0, y, w, h);
		row(raw, y + 1 < h ? y + 1 : h - 2, w, bytes, down);
		for (int x = 0; x < w; x++, to += step) {
			int l = x ? x - 1 : 1, n = x + 1 < w ? x + 1 : w - 2, r, g, b;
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
			*to = 0xff000000u | (uint32_t)tr[r] << 16 | (uint32_t)tg[g] << 8 | tb[b];
		}
		uint16_t *old = up;
		up = at; at = down; down = old;
	}
}
void pic_full(const struct pic_state *s, const uint8_t *raw, uint32_t *out) { pic_photo(s, raw, W, H, HD2CAM_ROW, 0, out); }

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
