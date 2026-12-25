/* does the short clearing (16) leave the table as empty as the long one, list after list? */
#include <stdio.h>
#include <stdlib.h>
#include "../kernel/hd2gl_pm4.h"
static uint32_t pte[HD2GL_VA_PAGES];
int main(void)
{
	int round, bad = 0; uint32_t i, full = 0;
	srand(5);
	for (round = 0; round < 20000; round++) {
		struct hd2gl_space s = { pte, HD2GL_SURFACE_VA }; int n = rand() % 128;
		hd2gl_try = round < 10 ? 0 : rand() % 8 ? 16 : 0;
		hd2gl_space_reset(&s);
		if (s.next != HD2GL_SURFACE_VA) bad++;
		while (n--) { uint32_t b = 1 + rand() % (rand() % 4 ? 20000 : 1800000), va = hd2gl_space_take(&s, b), at; if (!va) { full++; break; }
			for (at = 0; at < b; at += 4096) bad += hd2gl_space_page(&s, va + at, 0x20000000u + at, HD2GL_READ) != 0; }
		hd2gl_try = rand() % 8 ? 16 : 0;
		hd2gl_space_reset(&s);
		for (i = (HD2GL_SURFACE_VA - HD2GL_VA_BASE) >> 12; i < HD2GL_VA_PAGES; i++) if (pte[i]) { bad++; break; }
	}
	printf("20000 lists, %u of them until the table was full, %d wrong\n", full, bad); return bad != 0;
}
