/* chip_test [FILE.pic]   FILE = a picture of the block's model (check.py): are the colours those of the scene? Without: the big photo's way and the time it takes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "picture.h"

static const int field[6][3] = {{700, 620, 520}, {560, 180, 160}, {170, 420, 200}, {150, 200, 600}, {620, 560, 150}, {240, 240, 250}};
static int fails;
static uint32_t at(const uint32_t *out, int x, int y, int w, int h) { return out[PIC_TURN == 1 ? x * h + (h - 1 - y) : (w - 1 - x) * h + y]; }
static int near_(int a, int b, int by) { int ok = abs(a - b) <= by; fails += !ok; return ok; }
static struct pic_state s;
static int tone(int v) { return s.curve[v < 0 ? 0 : v > 1023 ? 1023 : v]; }

static int chip(const char *name) {
	int32_t head[3 + HD2CAM_PROOF_VALUES];
	int64_t proof[HD2CAM_PROOF_VALUES];
	FILE *f = fopen(name, "rb");
	if (!f || fread(head, 4, 3 + HD2CAM_PROOF_VALUES, f) != 3 + HD2CAM_PROOF_VALUES) return 2;
	const int w = head[0], h = head[1];
	uint8_t *p = malloc(w * h * 3 / 2);
	uint32_t *out = malloc(w * h * 4);
	if (fread(p, 1, w * h * 3 / 2, f) != (size_t)(w * h * 3 / 2)) return 2;
	fclose(f);
	for (int i = 0; i < HD2CAM_PROOF_VALUES; i++) proof[i] = head[3 + i];
	pic_begin(&s);
	const int which = pic_meaning(&s, proof);
	printf("%dx%d proof %d, meaning %d: b-g = %d %d, r-g = %d %d\n", w, h, head[3], which, s.bg[0], s.bg[1], s.rg[0], s.rg[1]);
	pic_chip(&s, p, w, h, out);                      /* no black and no balance yet: plain curve */
	for (int i = 0; i < 6; i++) {
		const int x = (i % 3 * 2 + 1) * w / 6, y = (i / 3 * 2 + 1) * h / 4;
		const double X = 8 + (x + .5) * 1280 / w, Y = 6 + (y + .5) * 1280 / w, k = .55 + .4 * X / 1296 + .05 * Y / 972;
		const uint32_t c = at(out, x, y, w, h);
		const int got[3] = {c >> 16 & 255, c >> 8 & 255, c & 255};
		for (int j = 0; j < 3; j++) if (!near_(got[j], tone(64 + (int)(field[i][j] * k)), 14)) printf("field %d colour %d: %d, not %d\n", i, j, got[j], tone(64 + (int)(field[i][j] * k)));
	}
	return fails;
}

static int photo(void) {
	const int w = 2592, h = 1944, row = 3456;
	uint8_t *raw = calloc(1, row * h + 64);
	uint32_t *out = malloc(w * h * 4 + 64);
	memset(out + w * h, 0x5a, 64);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		const int c = y & 1 ? (x & 1 ? 1 : 2) : (x & 1 ? 0 : 1);
		uint64_t v;
		memcpy(&v, raw + y * row + x / 6 * 8, 8);
		v |= (uint64_t)(field[x * 3 / w + y * 2 / h * 3][c] / 2 + 64) << 10 * (x % 6);
		memcpy(raw + y * row + x / 6 * 8, &v, 8);
	}
	pic_begin(&s);
	clock_t from = clock();
	pic_photo(&s, raw, w, h, row, 0, out);
	printf("photo 2592x1944: %.0f ms on this PC\n", (clock() - from) * 1000. / CLOCKS_PER_SEC);
	for (int i = 0; i < 6; i++) {
		const uint32_t c = at(out, (i % 3 * 2 + 1) * w / 6, (i / 3 * 2 + 1) * h / 4, w, h);
		const int got[3] = {c >> 16 & 255, c >> 8 & 255, c & 255};
		for (int j = 0; j < 3; j++) if (!near_(got[j], tone(field[i][j] / 2 + 64), 2)) printf("field %d colour %d: %d, not %d\n", i, j, got[j], tone(field[i][j] / 2 + 64));
	}
	for (int i = 0; i < 16; i++) if (out[w * h + i] != 0x5a5a5a5a) { fails++; puts("written behind the photo"); break; }
	/* the same light must give the same brightness as the preview had */
	s.mean = 340; s.black = 64;
	pic_photo(&s, raw, w, h, row, 1, out);
	uint64_t sum = 0;
	for (int i = 0; i < w * h; i += 101) sum += out[i] >> 8 & 255;
	printf("mean green with same=1: %d\n", (int)(sum / ((w * h + 100) / 101)));
	uint8_t *planes = malloc(512 * 384 * 3 / 2);
	memset(planes, 128, 512 * 384 * 3 / 2);
	from = clock();
	for (int i = 0; i < 100; i++) pic_chip(&s, planes, 512, 384, out);
	printf("chip picture 512x384: %.2f ms on this PC", (clock() - from) * 10. / CLOCKS_PER_SEC);
	from = clock();
	for (int i = 0; i < 100; i++) pic_small(&s, raw, out);
	printf(", the B25 way 324x240: %.2f ms\n", (clock() - from) * 10. / CLOCKS_PER_SEC);
	return fails;
}

int main(int n, char **a) { return n > 1 ? chip(a[1]) : photo(); }