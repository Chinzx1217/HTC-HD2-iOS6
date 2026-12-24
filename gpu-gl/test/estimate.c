/*
 * How much work is one frame of a home screen swipe? Lists as QuartzCore would send them, through the real builder; no timing.
 * The layers are an assumption (measured sizes of the parts are not in here): wallpaper, status bar, dock, icons with labels, page dots.
 *   estimate            to be compared with the time the phone needs for its fills ("gpu show")
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../kernel/hd2gl_pm4.h"
static uint32_t words[HD2GL_CMD_BYTES / 4], buffer[HD2GL_MAX_BYTES / 4];
static struct hd2gl_vertex out[HD2GL_VTX_MAX];
static struct hd2gl_command C[200];
static struct hd2gl_vertex V[1200];
static unsigned nc, nv;
static uint32_t give(void *w, uint32_t k, uint32_t i, uint32_t *a) { (void) w; (void) k; (void) i; *a = 3; return 0x1000000; }
static long texels, plain, blended;
static void layer(unsigned top, unsigned height, int x, int y, int w, int h, unsigned program, int blend)
{
	static const uint8_t at[6] = { 0, 1, 3, 0, 3, 2 };
	int x0 = x < 0 ? 0 : x, x1 = x + w > 320 ? 320 : x + w, y0 = y < (int) top ? (int) top : y, y1 = y + h > (int) (top + height) ? (int) (top + height) : y + h, i;
	struct hd2gl_command *c = &C[nc];
	if (x1 <= x0 || y1 <= y0) return;
	nc++;
	memset(c, 0, sizeof(*c));
	c->op = HD2GL_DRAW; c->program = (uint8_t) program; c->blend = (uint8_t) blend; c->src = HD2GL_F_ONE; c->dst = HD2GL_F_1_SRCA;
	c->y = (uint16_t) top; c->w = 320; c->h = (uint16_t) height; c->unit[0].surface = 1; c->first = nv; c->count = 6;
	for (i = 0; i < 6; i++, nv++) {
		memset(&V[nv], 0, sizeof(V[0])); V[nv].pos[3] = 1;
		V[nv].pos[0] = (float) (x + (at[i] & 1) * w) / 160 - 1; V[nv].pos[1] = (float) (y + (at[i] >> 1) * h) / 240 - 1;
	}
	texels += (long) (x1 - x0) * (y1 - y0);
	if (blend) blended += (long) (x1 - x0) * (y1 - y0); else plain += (long) (x1 - x0) * (y1 - y0);
}
static void frame(const char *name, unsigned top, unsigned height, int one)
{
	struct hd2gl_list l; struct hd2gl_surface s[2]; struct hd2gl_view v;
	uint32_t used, at, base[2] = { 0x01300000, 0x01400000 }, strips = 0, y, restored, outside = 0;
	char *p = (char *) buffer;
	int page, r, i, x = -140, k;
	nc = nv = 0; texels = plain = blended = 0;
	layer(top, height, 0, 0, 320, 480, HD2GL_P_TEX, 0);                          /* wallpaper */
	if (top < 20) layer(top, height, 0, 0, 320, 20, HD2GL_P_COLOR_TEX, 1);
	layer(top, height, 0, 389, 320, 91, HD2GL_P_TEX, 1);                         /* dock */
	for (i = 0; i < 4; i++) { layer(top, height, 17 + 76 * i, 397, 59, 62, HD2GL_P_TEX, 1); layer(top, height, 9 + 76 * i, 460, 75, 15, HD2GL_P_TEX, 1); }
	for (page = 0; page < 2; page++) {
		if (one) layer(top, height, x + 320 * page, 20, 320, 352, HD2GL_P_TEX, 1);
		else for (r = 0; r < 4; r++) for (k = 0; k < 4; k++) {
			layer(top, height, x + 320 * page + 17 + 76 * k, 31 + 88 * r, 59, 62, HD2GL_P_TEX, 1);
			layer(top, height, x + 320 * page + 9 + 76 * k, 94 + 88 * r, 75, 15, HD2GL_P_TEX, 1);
		}
	}
	for (i = 0; i < 4; i++) layer(top, height, 130 + 16 * i, 375, 7, 7, HD2GL_P_TEX, 1);
	memset(&l, 0, sizeof(l)); memset(s, 0, sizeof(s));
	l.magic = HD2GL_MAGIC; l.version = HD2GL_VERSION; l.surfaces = 2; l.commands = nc; l.vertices = nv;
	for (i = 0; i < 2; i++) { s[i].kind = HD2GL_BUFFER; s[i].id = (uint32_t) i + 1; s[i].format = HD2GL_BGRA8; s[i].width = 320; s[i].height = 480; s[i].stride = 1280; }
	l.bytes = (uint32_t) (sizeof(l) + sizeof(s) + nc * sizeof(C[0]) + nv * sizeof(V[0]));
	memcpy(p, &l, sizeof(l)); p += sizeof(l); memcpy(p, s, sizeof(s)); p += sizeof(s); memcpy(p, C, nc * sizeof(C[0])); p += nc * sizeof(C[0]); memcpy(p, V, nv * sizeof(V[0]));
	r = hd2gl_check(buffer, l.bytes, give, 0, &v, &at);
	if (!r) r = hd2gl_pm4_build(&v, base, HD2GL_VTX_VA, out, words, HD2GL_CMD_BYTES / 4, &used);
	if (r) { printf("%s: %d\n", name, r); exit(1); }
	for (y = top & ~31u; y < top + height; y += 192) { strips++; outside += 320 * (top + height - y < 192 ? top + height - y : 192); }
	restored = height == 480 ? 0 : outside;              /* a wallpaper over everything: the builder leaves the old picture where it is */
	printf("%-44s %3u layers, %u strips; pixels: layers %ld (%ld plain, %ld blended) + old picture in %u = %ld, out %u; %.2f screens; %u command words\n", name, nc, strips,
	       texels, plain, blended, restored, texels + restored, outside, (double) (texels + restored) / (320 * 480), used);
}
int main(void)
{
	frame("whole screen, icons one by one", 0, 480, 0);
	frame("whole screen, pages as one picture each", 0, 480, 1);
	frame("lines 20-389 only, icons one by one", 20, 369, 0);
	frame("lines 20-389 only, pages as one picture each", 20, 369, 1);
	return 0;
}
