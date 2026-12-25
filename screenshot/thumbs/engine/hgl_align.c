/*
 * The Adreno reads and draws pictures in rows only if a row is a multiple of 32 pixels long and the first pixel begins a page
 * (hd2gl_pm4_can in kernel/hd2gl_pm4.c, gl_pages in IOS6LeoGLDriver.cpp). Many of iOS's IOSurfaces are not like that. Those are copied into buffers of the
 * driver here, for one list, and what was drawn is copied back. Lists without such a surface go through as they are.
 * Plain C; runs on the PC as well.
 */
#include <stdlib.h>
#include <string.h>
#include "hgl_align.h"

#define KEPT 32u                        /* buffers that wait for the next list */
#define KEEP_LISTS 200u

static struct { struct hgl_image *i; unsigned used; } kept[KEPT];
static unsigned now;
struct hgl_align_stats hgl_align_stats;

/* Surfaces around an image of QuartzCore begin anywhere in a page; the address here lies as the memory itself does. */
static int fits(const struct hd2gl_surface *s, const struct hgl_image *i)
{
	return !(s->offset & 4095u) && !((uintptr_t) i->base & 4095u) && !(s->stride % (32u * hd2gl_pixel_bytes(s->format)));
}
static int same_memory(const struct hd2gl_surface *a, const struct hd2gl_surface *b) { return a->kind == b->kind && a->id == b->id; }

static void copy(struct hgl_image *to, uint32_t to_offset, uint32_t to_stride, const struct hgl_image *from, uint32_t offset, uint32_t stride, uint32_t row, uint32_t h)
{
	uint8_t *d = to->base + to_offset;
	const uint8_t *s = from->base + offset;
	hgl_align_stats.bytes += (uint64_t) row * h;
	hgl_cost_count(HGL_N_COPIED, row * h);
	while (h--) { memcpy(d, s, row); d += to_stride; s += stride; }
}

static struct hgl_image *take(const struct hgl_backend *b, const struct hd2gl_surface *s)
{
	unsigned k;
	for (k = 0; k < KEPT; k++) if (kept[k].i && kept[k].i->format == s->format && kept[k].i->w == s->width && kept[k].i->h == s->height) {
		struct hgl_image *i = kept[k].i;
		kept[k].i = 0;
		return i;
	}
	hgl_align_stats.made++;
	return b->image(s->format, s->width, s->height);
}

static void give_back(struct hgl_image *i)
{
	unsigned k, old = 0;
	for (k = 0; k < KEPT; k++) {
		if (!kept[k].i) { old = k; break; }
		if (now - kept[k].used > now - kept[old].used) old = k;
	}
	if (kept[old].i) hgl_image_release(kept[old].i);
	kept[old].i = i;
	kept[old].used = now;
}

int hgl_aligned_submit(const struct hgl_backend *b, const void *list, uint32_t bytes, struct hgl_image *const *images)
{
	const struct hd2gl_list *h = (const struct hd2gl_list *) list;
	const struct hd2gl_surface *s = (const struct hd2gl_surface *) (h + 1);
	const struct hd2gl_command *c = (const struct hd2gl_command *) (s + h->surfaces);
	struct hgl_image *with[HD2GL_MAX_SURFACES], *mine[HD2GL_MAX_SURFACES] = { 0 };
	struct hd2gl_surface *changed;
	uint8_t written[HD2GL_MAX_SURFACES] = { 0 }, *own;
	uint32_t i, k, n = 0;
	uint64_t since;
	int r = HGL_NOT_THIS_ONE;

	now++;
	hgl_cost_list(h, c);
	for (k = 0; k < KEPT; k++) if (kept[k].i && now - kept[k].used > KEEP_LISTS) { hgl_image_release(kept[k].i); kept[k].i = 0; }
	if (b->submit == hgl_soft_submit || h->surfaces > HD2GL_MAX_SURFACES) return hgl_watched_submit(b, list, bytes, images);
	for (i = 0; i < h->surfaces; i++) n += !fits(&s[i], images[i]);
	if (!n) return hgl_watched_submit(b, list, bytes, images);
	if (!(own = (uint8_t *) malloc(bytes))) return HGL_NOT_THIS_ONE;
	hgl_align_stats.lists++;
	since = hgl_now();
	memcpy(own, list, bytes);
	changed = (struct hd2gl_surface *) (void *) (own + sizeof(*h));
	for (i = 0; i < h->commands; i++) if (c[i].target < h->surfaces) written[c[i].target] = 1;
	for (i = 0; i < h->surfaces; i++) {
		with[i] = images[i];
		if (fits(&s[i], images[i])) continue;
		/* the same memory in the table twice: only good if it is not drawn into, or if both are the same picture */
		for (k = 0; k < h->surfaces; k++) if (k != i && same_memory(&s[k], &s[i]) && (written[k] || written[i])) goto out;
		if (!(mine[i] = take(b, &s[i]))) goto out;
		with[i] = mine[i];
		changed[i].kind = mine[i]->kind; changed[i].id = mine[i]->id; changed[i].offset = mine[i]->offset; changed[i].stride = mine[i]->stride;
		copy(mine[i], mine[i]->offset, mine[i]->stride, images[i], s[i].offset, s[i].stride, s[i].width * hd2gl_pixel_bytes(s[i].format), s[i].height);
		hgl_align_stats.copies++;
	}
	hgl_cost_time(HGL_T_COPY, since);
	r = hgl_watched_submit(b, own, bytes, with);
	since = hgl_now();
	if (!r) for (i = 0; i < h->surfaces; i++) if (mine[i] && written[i]) {
		copy(images[i], s[i].offset, s[i].stride, mine[i], mine[i]->offset, mine[i]->stride, s[i].width * hd2gl_pixel_bytes(s[i].format), s[i].height);
		hgl_align_stats.copies++;
	}
	hgl_cost_time(HGL_T_COPY, since);
out:
	for (i = 0; i < h->surfaces; i++) if (mine[i]) give_back(mine[i]);
	free(own);
	return r;
}

void hgl_align_reset(void)
{
	unsigned k;
	for (k = 0; k < KEPT; k++) if (kept[k].i) { hgl_image_release(kept[k].i); kept[k].i = 0; }
}
