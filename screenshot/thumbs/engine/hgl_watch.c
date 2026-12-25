/*
 * Is the picture right? While backboardd starts with the GPU, some of its lists are drawn a second time by the CPU, into copies of
 * the same surfaces, and the two are compared before anybody sees the result. If they differ too much, the CPU's picture is put in
 * place, the GPU is not used again by this process, and the kernel's switch is told: it goes back to Apple's renderer.
 * Plain C; runs on the PC as well.
 */
#include <stdlib.h>
#include <string.h>
#include "hgl.h"

#define EVERY 6u                        /* the first lists: all of them; then each 8th */
#define UNTIL 120u
#define FAR 32                          /* steps of 255; what differs less is rounding */
#define TOO_MANY 30u                    /* pixels of a thousand. On the GPU model random lists had up to 47 that differ by more than 2 */

int hgl_break;
static unsigned lists, distrust, screen_told, had_other;

void hgl_watch_reset(void) { lists = distrust = screen_told = had_other = 0; }

static uint32_t differ(const struct hgl_image *a, const struct hgl_image *b)
{
	uint32_t pixel = hd2gl_pixel_bytes(a->format), x, y, k, n = 0;
	for (y = 0; y < a->h; y++) {
		const uint8_t *p = a->base + a->offset + (size_t) y * a->stride, *q = b->base + b->offset + (size_t) y * b->stride;
		if (!memcmp(p, q, (size_t) a->w * pixel)) continue;
		for (x = 0; x < a->w; x++, p += pixel, q += pixel) {
			for (k = 0; k < pixel && abs(p[k] - q[k]) <= FAR; k++) ;
			n += k < pixel;
		}
	}
	return (uint32_t) ((uint64_t) n * 1000 / ((uint64_t) a->w * a->h));
}

/* a target as large as the screen, with more than one colour on it */
static int shows_something(const struct hgl_image *i)
{
	uint32_t x, y;
	const uint8_t *first = i->base + i->offset;
	if (i->kind != HD2GL_IOSURFACE || hd2gl_pixel_bytes(i->format) != 4 || i->w < 320 || i->h < 480) return 0;
	for (y = 0; y < i->h; y += 5) for (x = 0; x < i->w; x += 5) if (memcmp(first + (size_t) y * i->stride + x * 4, first, 3)) return 1;
	return 0;
}

/* only for the tests of the way back (HD2_GL_BREAK) */
static void spoil(const struct hgl_image *i)
{
	uint32_t y, x, n = i->w * hd2gl_pixel_bytes(i->format);
	for (y = 0; y < i->h; y++) {
		uint8_t *p = i->base + i->offset + (size_t) y * i->stride;
		if (hgl_break == HGL_BREAK_BLACK) memset(p, 0, n);
		else for (x = 0; x < n; x++) p[x] ^= 0x80;
	}
}

int hgl_watched_submit(const struct hgl_backend *b, const void *list, uint32_t bytes, struct hgl_image *const *images)
{
	const struct hd2gl_list *h = (const struct hd2gl_list *) list;
	const struct hd2gl_command *c = (const struct hd2gl_command *) ((const uint8_t *) list + sizeof(*h) + h->surfaces * sizeof(struct hd2gl_surface));
	struct hgl_image copy[HD2GL_MAX_SURFACES], *with[HD2GL_MAX_SURFACES];
	uint8_t written[HD2GL_MAX_SURFACES] = { 0 };
	uint32_t i, worst = 0, n, screen = 0;
	int r, second, good = 1;
	if (b->submit != hgl_soft_submit) had_other = 1;
	else if (had_other) distrust = 1;       /* the GPU was given up: nothing the CPU draws says that all is well */
	if (distrust) return hgl_soft_submit(list, bytes, images);
	if (lists >= UNTIL) return b->submit(list, bytes, images);
	n = lists++;
	if (n >= EVERY && n % 8) return b->submit(list, bytes, images);
	if (h->surfaces > HD2GL_MAX_SURFACES) return -1;
	if (hgl_break == HGL_BREAK_CRASH && n == 5) abort();
	for (i = 0; i < h->commands; i++) if (c[i].target < h->surfaces) written[c[i].target] = 1;
	second = b->submit != hgl_soft_submit;
	for (i = 0; i < h->surfaces; i++) {
		with[i] = images[i];
		if (!second || !written[i]) continue;
		copy[i] = *images[i];
		if ((copy[i].base = (uint8_t *) malloc(copy[i].bytes))) memcpy(copy[i].base, images[i]->base, copy[i].bytes);
		else good = 0;                  /* no memory to compare: then nothing is said about it */
		with[i] = &copy[i];
	}
	r = b->submit(list, bytes, images);
	if (second && !r && hgl_break >= HGL_BREAK_BLACK) for (i = 0; i < h->surfaces; i++) if (written[i]) spoil(images[i]);
	if (second && !r && good && !hgl_soft_submit(list, bytes, with)) {
		for (i = 0; i < h->surfaces; i++) if (written[i]) {
			uint32_t d = differ(images[i], with[i]);
			if (d > worst) worst = d;
		}
		if (worst > TOO_MANY) {
			for (i = 0; i < h->surfaces; i++) if (written[i]) memcpy(images[i]->base, with[i]->base, with[i]->bytes);
			distrust = 1;
			hgl_log("gl: list %u drawn by %s is wrong, %u of 1000 pixels: the CPU's picture is shown", n, b->name, worst);
			hgl_report(HGL_REPORT_WRONG, worst, n);
		}
	} else if (second) good = 0;
	if (!r && good && !distrust) {
		for (i = 0; i < h->surfaces; i++) screen |= written[i] && shows_something(with[i]);      /* the CPU's: stray points are no picture */
		if (n < EVERY || (screen && !screen_told) || worst) hgl_report(HGL_REPORT_GOOD, screen, worst);
		screen_told |= screen;
	}
	for (i = 0; i < h->surfaces; i++) if (second && written[i]) free(copy[i].base);
	return r;
}
