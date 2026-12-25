/* PC test of app/picture.c: a drawn scene goes in as raw, the right colours have to come out at the right places. Order and turn are only
 * tested against themselves; which ones the real sensor has, a photo decides. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "picture.h"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t raw[HD2CAM_BYTES];
static uint32_t smallOut[PIC_SMALL_W * PIC_SMALL_H + 1], fullOut[PIC_FULL_W * PIC_FULL_H + 1];

/* Four quarters: red, green / blue, grey. The sensor sees blue half as strongly as red. */
static void scene(int bright) {
	static const int light[4][3] = {{8, 2, 1}, {2, 8, 1}, {2, 2, 4}, {6, 6, 3}};
	int rx = PIC_ORDER == 0 || PIC_ORDER == 2, ry = PIC_ORDER == 2 || PIC_ORDER == 3;
	for (int y = 0; y < HD2CAM_HEIGHT; y++) for (int x = 0; x < HD2CAM_WIDTH; x += 6) {
		uint64_t v = 0;
		for (int i = 0; i < 6; i++) {
			const int *l = light[(y >= HD2CAM_HEIGHT / 2) * 2 + (x + i >= HD2CAM_WIDTH / 2)];
			int c = ((y & 1) == ry && ((x + i) & 1) == rx) ? 0 : ((y & 1) != ry && ((x + i) & 1) != rx) ? 2 : 1, p = 30 + l[c] * bright;
			v |= (uint64_t)(p > 1023 ? 1023 : p) << 10 * i;
		}
		memcpy(raw + y * HD2CAM_ROW + x / 6 * 8, &v, 8);
	}
}
static void look(uint32_t p, int which) {
	int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
	CHECK(p >> 24 == 255);
	if (which == 0) CHECK(r > g + 30 && r > b + 30);
	if (which == 1) CHECK(g > r + 30 && g > b + 30);
	if (which == 2) CHECK(b > r + 30 && b > g + 30);
	if (which == 3) CHECK(abs(r - g) < 60 && abs(g - b) < 60 && r > 60);
}
static void quarters(const uint32_t *out, int w, int h) {
	/* sensor quarters, turned right (1) or left: where sensor left top, right top, left bottom, right bottom have to be */
	static const int at[2][4][2] = {{{3, 1}, {3, 3}, {1, 1}, {1, 3}}, {{1, 3}, {1, 1}, {3, 3}, {3, 1}}};
	for (int q = 0; q < 4; q++) look(out[h * at[PIC_TURN != 1][q][1] / 4 * w + w * at[PIC_TURN != 1][q][0] / 4], q);
}
int main(void) {
	struct pic_state *s = malloc(sizeof *s);
	pic_begin(s);
	smallOut[PIC_SMALL_W * PIC_SMALL_H] = fullOut[PIC_FULL_W * PIC_FULL_H] = 0x12345678;
	scene(40);
	for (int i = 0; i < 12; i++) pic_small(s, raw, smallOut);
	quarters(smallOut, PIC_SMALL_W, PIC_SMALL_H);
	pic_full(s, raw, fullOut);
	quarters(fullOut, PIC_FULL_W, PIC_FULL_H);
	CHECK(smallOut[PIC_SMALL_W * PIC_SMALL_H] == 0x12345678 && fullOut[PIC_FULL_W * PIC_FULL_H] == 0x12345678);
	/* exposure: from far too dark and far too bright to the middle, always inside the sensor's limits */
	for (int start = 1; start <= 4096; start *= 16) {
		pic_begin(s);
		int steps = 0;
		do {
			scene((int)((uint64_t)start * s->lines * s->gain / (768 * 128)));
			for (int i = 0; i < 4; i++) pic_small(s, raw, smallOut);
			CHECK(s->lines >= 4 && s->lines <= 986 && s->gain >= 32 && s->gain <= 512);
		} while (pic_exposure(s) && ++steps < 40);
		printf("exposure from %d: %d steps, lines %u gain %u brightness %u\n", start, steps, s->lines, s->gain, s->mean);
		CHECK(steps < 40);
	}
	free(s);
	puts("PICTURE OK");
	return 0;
}
