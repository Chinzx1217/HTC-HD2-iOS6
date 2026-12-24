/* Walks the commands the kernel's builder makes for a row of pictures: which constants are written while a drawing may still run? */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "hd2gl_check.inc"
#include "hd2gl_program.inc"
#include "hd2gl_pm4.inc"
static uint32_t cmd[100000];
static struct hd2gl_vertex corner[HD2GL_VTX_MAX];
int main(void)
{
	static const uint32_t value[] = { 0, 2, 4, 16, 20, 22 };
	static struct hd2gl_list list; static struct hd2gl_surface s[7]; static struct hd2gl_command c[6]; static struct hd2gl_vertex v[36]; static float argument[4][4];
	uint32_t base[7], i, k, t, used;
	int bad = 0;
	for (i = 0; i < 7; i++) { s[i].width = i ? 64 : 320; s[i].height = i ? 64 : 480; s[i].stride = s[i].width * 4; s[i].format = HD2GL_BGRA8; base[i] = 0x01300000 + i * 0x100000; }
	for (i = 0; i < 6; i++) { c[i].op = HD2GL_DRAW; c[i].program = HD2GL_P_TEX; c[i].first = i * 6; c[i].count = 6; c[i].x = i * 50; c[i].w = 48; c[i].y = 8; c[i].h = 48; c[i].unit[0].surface = i + 1; c[i].blend = 1; c[i].src = HD2GL_F_ONE; c[i].dst = HD2GL_F_1_SRCA; }
	list.surfaces = 7; list.commands = 6; list.vertices = 36;
	struct hd2gl_view view; memset(&view, 0, sizeof view);
	view.list = &list; view.surface = s; view.command = c; view.vertex = v; view.argument = (void *) argument;
	for (t = 0; t < sizeof value / 4; t++) {
		uint32_t running = 0, texture = 0, vertex = 0, other = 0, waits = 0, draws = 0;
		hd2gl_try = value[t];
		int r = hd2gl_pm4_build(&view, base, HD2GL_VTX_VA, corner, cmd, 100000, &used);
		if (r) { printf("builder says %d\n", r); return 1; }
		for (i = 0; i < used;) {
			uint32_t h = cmd[i], n = (h >> 16 & 0x3fff) + 1, op = h >> 8 & 0xff;
			if (h >> 30 == 3) {
				if (op == OP_WAIT_IDLE) { running = 0; waits++; }
				else if (op == OP_DRAW_INDX) { running = 1; draws++; }
				else if (op == OP_SET_CONSTANT && running) {
					uint32_t where = cmd[i + 1];
					if (where >> 16 == 1) { if ((where & 0xffff) >= 0x9c) vertex++; else texture++; }
					else if (where >> 16 == 0) other++;
				}
			}
			i += 1 + n;
		}
		k = texture + vertex + other;
		printf("gpu opt %2u: %u drawings, %2u waits; written while the drawing before may run: texture %u, vertex %u, arguments %u\n", value[t], draws, waits, texture, vertex, other);
		if (!(value[t] & 2) && k) bad = 1;
		if ((value[t] & 2) && !k) bad = 1;
	}
	puts(bad ? "NOT AS SAID" : "only with bit 2");
	return bad;
}
