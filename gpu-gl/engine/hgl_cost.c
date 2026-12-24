/*
 * What a frame costs on this side of the kernel, added up over 64 frames. The line goes to the kernel, which keeps the last one for the
 * serial command "gpu opt"; an older kernel prints it, 40 times at most. Plain C; runs on the PC as well.
 */
#include <stdio.h>
#include <string.h>
#include "hgl.h"
#ifdef __APPLE__
#include <mach/mach_time.h>
#else
#include <time.h>
#endif

#define FRAMES 64u
#define PAUSE 250000u                   /* us without a frame: nothing moves */

int (*hgl_cost_line)(const char *text, unsigned bytes);
static uint32_t part[HGL_T_PARTS], count[HGL_N_COUNTS], frames, timed, sum, longest;
static uint64_t begun, last;            /* first drawing of this frame, end of the one before; 0 = none */

uint64_t hgl_now(void)
{
#ifdef __APPLE__
	static mach_timebase_info_data_t t;
	if (!t.denom) mach_timebase_info(&t);
	return mach_absolute_time() * t.numer / t.denom / 1000u;
#else
	return (uint64_t) clock() * 1000000u / CLOCKS_PER_SEC;
#endif
}

void hgl_cost_time(int what, uint64_t since) { part[what] += (uint32_t) (hgl_now() - since); }
void hgl_cost_count(int what, uint32_t n) { count[what] += n; }
void hgl_cost_begin(void) { if (!begun) begun = hgl_now(); }

void hgl_cost_list(const struct hd2gl_list *h, const struct hd2gl_command *c)
{
	uint32_t i;
	count[HGL_N_LISTS]++;
	count[HGL_N_DRAWS] += h->commands;
	count[HGL_N_SURFACES] += h->surfaces;
	for (i = 0; i < h->commands; i++) {
		count[HGL_N_KPIXELS] += ((uint32_t) c[i].w * c[i].h + 512u) >> 10;
		count[HGL_N_TARGETS] += !i || c[i].target != c[i - 1].target;           /* each one: old picture in, new picture out */
	}
}

void hgl_cost_frame(void)
{
	static unsigned lines;
	uint64_t now;
	uint32_t us;
	char s[160];
	int n;
	if (!begun) return;             /* nothing was drawn */
	now = hgl_now();
	part[HGL_T_ALL] += (uint32_t) (now - begun);
	begun = 0;
	if (last && now - last < PAUSE) {
		us = (uint32_t) (now - last);
		timed++; sum += us;
		if (us > longest) longest = us;
	}
	last = now;
	if (++frames < FRAMES) return;
#define US(k) ((unsigned) (part[k] / frames))
#define TENTH(k) ((unsigned) (count[k] * 10u / frames / 10u)), ((unsigned) (count[k] * 10u / frames % 10u))
	n = snprintf(s, sizeof(s), "frame us %u max %u, GL %u: kernel %u copy %u cpu %u; lists %u.%u in/out %u.%u draws %u surf %u kpix %u cpu %u.%u up %uK copied %uK",
	             timed ? (unsigned) (sum / timed) : 0, (unsigned) longest, US(HGL_T_ALL), US(HGL_T_KERNEL), US(HGL_T_COPY), US(HGL_T_CPU),
	             TENTH(HGL_N_LISTS), TENTH(HGL_N_TARGETS), (unsigned) (count[HGL_N_DRAWS] / frames), (unsigned) (count[HGL_N_SURFACES] / frames),
	             (unsigned) (count[HGL_N_KPIXELS] / frames), TENTH(HGL_N_CPU), (unsigned) (count[HGL_N_UPLOAD] / frames >> 10), (unsigned) (count[HGL_N_COPIED] / frames >> 10));
	if (n >= (int) sizeof(s)) n = sizeof(s) - 1;
	if (hgl_cost_line) hgl_cost_line(s, (unsigned) n);
	else if (lines++ < 40) hgl_log("%s", s);
	memset(part, 0, sizeof(part));
	memset(count, 0, sizeof(count));
	frames = timed = sum = longest = 0;
}
