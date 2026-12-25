#include "hd2s_camera.h"

int hd2s_camera_edge(const struct leo_camtest_state *s)
{
	unsigned int good = s->good & 15, set = s->whole & good & ~s->tried;
	if (!set) set = good & ~s->tried;
	if (!set) set = s->whole & good;
	if (!set) set = good;
	for (int e = 0; e < 4; ++e) if (set >> e & 1) return e;
	return -1;
}

int hd2s_camera_next(const struct leo_camtest_state *s, int first, int sure, unsigned int *value)
{
	unsigned int step = LEO_CS_ID;
	int edge = 0;
	*value = 0;
	if (s->result == LEO_CR_RUNS) return CAM_DO_WAIT;
	if (!s->have || s->restart) return CAM_DO_END;
	if (!first) {
		if (s->result != LEO_CR_PASSED) return CAM_DO_END;
		while (step <= LEO_CS_RAW && (s->passed >> step & 1)) ++step;
		if (step > LEO_CS_RAW) return s->sum ? CAM_DO_PICTURE : CAM_DO_DONE;
	}
	if (!sure && (step >= LEO_CS_COUNT || step == s->stopped)) { *value = step; return CAM_DO_ASK; }
	if (step == LEO_CS_RAW && (edge = hd2s_camera_edge(s)) < 0) return CAM_DO_END;
	*value = step | (unsigned int)edge << 4 | (step == s->stopped ? LEO_CK_AGAIN : 0);
	return CAM_DO_START;
}

int hd2s_camera_word(const struct leo_camtest_state *s, unsigned int step)
{
	if (s->step == step) {
		if (s->result == LEO_CR_RUNS) return CAM_W_RUNS;
		if (s->result == LEO_CR_FAILED) return CAM_W_FAILED;
		if (s->result == LEO_CR_LEFT) return CAM_W_LEFT;
	}
	if (s->passed >> step & 1) return CAM_W_GOOD;
	return s->stopped == step ? CAM_W_STOPPED : CAM_W_NOTHING;
}

int hd2s_camera_ready(const struct leo_camtest_state *s) { return s->have && !s->restart && s->card != LEO_CARD_NO && s->result != LEO_CR_RUNS; }

unsigned int hd2s_camera_sum(const unsigned char *raw, unsigned int bytes)
{
	unsigned int h = 2166136261u, i;
	for (i = 0; i < bytes; ++i) h = (h ^ raw[i]) * 16777619u;
	return h;
}

/* ---- the picture: 648 x 480, 6 points of 10 bits in 8 bytes, lowest bits first ---- */
enum { W = 648, H = 480, ROW = 864 };
static int point(const unsigned char *raw, int x, int y)
{
	const unsigned char *p = raw + y * ROW + x / 6 * 8;
	int bit = x % 6 * 10;
	if (bit >= 30) { p += 4; bit = bit == 30 ? -2 : bit - 32; }     /* the fourth one lies across both words */
	if (bit < 0) return (p[-1] >> 6 | p[0] << 2) & 1023;
	return (p[bit / 8] | p[bit / 8 + 1] << 8) >> bit % 8 & 1023;
}
static unsigned int root(unsigned int v)
{
	unsigned int r = 0, b = 1u << 15;
	for (; b; b >>= 1) if ((r | b) * (unsigned long long)(r | b) <= v) r |= b;
	return r;
}
static void put(unsigned char *p, unsigned int v) { for (int i = 0; i < 4; ++i) p[i] = (unsigned char)(v >> 8 * i); }

void hd2s_camera_picture(const unsigned char *raw, unsigned char *bmp)
{
	unsigned long long sum[3] = { 0, 0, 0 };
	unsigned int count[65] = { 0 }, factor[3], used = 0, below = 0, black = 0, max = 0;
	int c[3], x, y, i;
	for (i = 0; i < 54; ++i) bmp[i] = 0;
	bmp[0] = 'B'; bmp[1] = 'M';
	put(bmp + 2, CAM_BMP_BYTES); put(bmp + 10, 54); put(bmp + 14, 40); put(bmp + 18, CAM_BMP_W); put(bmp + 22, CAM_BMP_H);
	bmp[26] = 1; bmp[28] = 24;
	put(bmp + 34, CAM_BMP_BYTES - 54);
	for (int pass = 0; pass < 2; ++pass) {
		for (y = 0; y < H; y += 2) for (x = 0; x < W; x += 2) {
			/* green red / blue green */
			c[0] = point(raw, x, y + 1);
			c[1] = (point(raw, x, y) + point(raw, x + 1, y + 1)) / 2;
			c[2] = point(raw, x + 1, y);
			if (!pass) {
				count[c[1] < 64 ? c[1] : 64]++;
				if (c[0] < 960 && c[1] < 960 && c[2] < 960) { for (i = 0; i < 3; ++i) sum[i] += (unsigned int)c[i]; ++used; }
				for (i = 0; i < 3; ++i) if ((unsigned int)c[i] > max) max = (unsigned int)c[i];
				continue;
			}
			/* turned right by 90 degrees; a BMP has its lowest row first */
			unsigned char *out = bmp + 54 + ((CAM_BMP_H - 1 - x / 2) * CAM_BMP_W + (CAM_BMP_W - 1 - y / 2)) * 3;
			for (i = 0; i < 3; ++i) {
				unsigned int v = (unsigned int)c[i] > black ? ((unsigned int)c[i] - black) * factor[i] >> 10 : 0, span = max > black ? max - black : 1;
				out[i] = (unsigned char)root((v > span ? span : v) * 65025u / span);
			}
		}
		if (pass) break;
		/* black: the level that 1 of 500 lies below, 64 at most; on average the world is grey */
		while (black < 64 && (below += count[black]) < W * H / 4 / 500) ++black;
		for (i = 0; i < 3; ++i) {
			unsigned long long mine = used ? sum[i] / used : 0, green = used ? sum[1] / used : 0;
			factor[i] = mine > black + 8 && green > black + 8 ? (unsigned int)((green - black) * 1024 / (mine - black)) : 1024;
			if (factor[i] < 512) factor[i] = 512;
			if (factor[i] > 4096) factor[i] = 4096;
		}
	}
}
