/* hgl_align.c on the PC: random lists over surfaces with rows of any length. The "GPU" here is the CPU behind the kernel's own rules
   (hd2gl_check, hd2gl_pm4_can); the result must be the same bytes as drawing the list directly, also between and behind the rows. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include "../engine/hgl_align.h"
#include "../kernel/hd2gl_pm4.h"

void hgl_log(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); puts(""); }
void hgl_report(unsigned kind, unsigned a, unsigned b) { if (kind != HGL_REPORT_GOOD) printf("report %u %u %u\n", kind, a, b); }
void hgl_image_release(struct hgl_image *i) { if (i && !--i->refs) i->release(i); }
static uint32_t seed = 77;
static uint32_t rnd(uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; }

static struct hgl_image *const *now_images;
static uint32_t now_count, refused, inside_page;
static uint32_t size_of(void *who, uint32_t kind, uint32_t id, uint32_t *access)
{
	uint32_t i;
	(void) who;
	for (i = 0; i < now_count; i++) if (now_images[i]->kind == kind && now_images[i]->id == id) { *access = HD2GL_READ | HD2GL_WRITE; return now_images[i]->bytes; }
	return 0;
}
static int strict(const void *list, uint32_t bytes, struct hgl_image *const *images)
{
	struct hd2gl_view v;
	uint32_t at;
	now_images = images; now_count = ((const struct hd2gl_list *) list)->surfaces;
	if (hd2gl_check(list, bytes, size_of, 0, &v, &at) || hd2gl_pm4_can(&v)) { refused++; return HGL_NOT_THIS_ONE; }
	for (at = 0; at < now_count; at++) if (images[at]->kind == HD2GL_IOSURFACE && ((uintptr_t) images[at]->base & 4095)) { inside_page++; return HGL_NOT_THIS_ONE; }
	return hgl_soft_submit(list, bytes, images);
}
static const struct hgl_backend gpu = { "strict", strict, hgl_soft_image };

static void gone(struct hgl_image *i) { _aligned_free(i->base); free(i); }
static struct hgl_image *surface(uint32_t id, uint32_t format, uint32_t w, uint32_t h, uint32_t stride, uint32_t offset)
{
	struct hgl_image *i = calloc(1, sizeof(*i));
	uint32_t k;
	i->refs = 1; i->kind = HD2GL_IOSURFACE; i->id = id; i->format = format; i->w = w; i->h = h; i->stride = stride; i->offset = offset; i->release = gone;
	i->bytes = offset + stride * h + 64;
	i->base = _aligned_offset_malloc(i->bytes, 4096, rnd(2) ? 0 : 32);       /* half of them begin a page */
	for (k = 0; k < i->bytes; k++) i->base[k] = (uint8_t) rnd(256);
	return i;
}

int main(void)
{
	static const uint8_t programs[] = { HD2GL_P_COLOR, HD2GL_P_TEX, HD2GL_P_COLOR_TEX };
	unsigned round, wrong = 0, drawn = 0, given = 0;
	for (round = 0; round < 6000; round++) {
		uint32_t ns = 2 + rnd(4), nc = 1 + rnd(6), i, k, nv = 0;
		struct { struct hd2gl_list h; struct hd2gl_surface s[6]; struct hd2gl_command c[8]; struct hd2gl_vertex v[24]; } raw;
		struct hd2gl_surface s[6]; struct hd2gl_command c[8]; struct hd2gl_vertex v[24];
		struct hgl_image *im[6], *ref[6];
		uint8_t *p = (uint8_t *) &raw;
		uint8_t twice[6] = { 0 };
		int r;
		memset(c, 0, sizeof(c)); memset(v, 0, sizeof(v)); memset(&raw, 0, sizeof(raw));
		for (i = 0; i < ns; i++) {
			uint32_t w = 1 + rnd(90), h = 1 + rnd(50), f = i < 2 ? HD2GL_BGRA8 : 1 + rnd(HD2GL_FORMATS - 1), px = hd2gl_pixel_bytes(f);
			uint32_t stride = rnd(3) ? (w + rnd(20)) * px : ((w + 31) & ~31u) * px, offset = rnd(3) ? 0 : rnd(2) ? 4096 : 4 * rnd(100);
			im[i] = surface(100 + i, f, w, h, stride, offset);
			if (rnd(6) == 0 && i > 0) {     /* the same memory twice in the table, sometimes one of them a target */
				gone(im[i]); im[i] = im[i - 1]; ref[i] = ref[i - 1]; s[i] = s[i - 1]; twice[i] = 1;
				continue;
			}
			ref[i] = malloc(sizeof(*ref[i])); *ref[i] = *im[i]; ref[i]->base = _aligned_malloc(im[i]->bytes, 4096); memcpy(ref[i]->base, im[i]->base, im[i]->bytes);
			s[i].kind = im[i]->kind; s[i].id = im[i]->id; s[i].format = f; s[i].offset = offset; s[i].width = (uint16_t) w; s[i].height = (uint16_t) h; s[i].stride = stride;
		}
		for (i = 0; i < nc; i++) {
			c[i].target = (uint8_t) rnd(2);
			c[i].w = s[c[i].target].width; c[i].h = s[c[i].target].height;
			for (k = 0; k < 4; k++) c[i].color[k] = (uint8_t) rnd(256);
			c[i].op = rnd(3) ? HD2GL_DRAW : HD2GL_CLEAR;
			if (c[i].op == HD2GL_CLEAR) { c[i].w = (uint16_t) (1 + rnd(c[i].w)); c[i].h = (uint16_t) (1 + rnd(c[i].h)); continue; }
			c[i].program = programs[rnd(3)];
			c[i].blend = (uint8_t) rnd(2); c[i].src = HD2GL_F_ONE; c[i].dst = HD2GL_F_1_SRCA;
			c[i].unit[0].surface = (uint8_t) (c[i].target ? 0 : 1 + rnd(ns - 1)); c[i].unit[0].filter = (uint8_t) (rnd(2) * 0x11);
			c[i].first = nv; c[i].count = 3;
			for (k = 0; k < 3; k++, nv++) {
				uint32_t j;
				for (j = 0; j < 2; j++) { v[nv].pos[j] = rnd(1000) / 250.f - 2; v[nv].uv[0][j] = rnd(1000) / 1000.f; }
				v[nv].pos[3] = 1;
				for (j = 0; j < 4; j++) v[nv].color[0][j] = (uint8_t) rnd(256);
			}
		}
		raw.h.magic = HD2GL_MAGIC; raw.h.version = HD2GL_VERSION; raw.h.surfaces = ns; raw.h.commands = nc; raw.h.vertices = nv;
		p += sizeof(raw.h);
		memcpy(p, s, ns * sizeof(s[0])); p += ns * sizeof(s[0]);
		memcpy(p, c, nc * sizeof(c[0])); p += nc * sizeof(c[0]);
		memcpy(p, v, nv * sizeof(v[0])); p += nv * sizeof(v[0]);
		raw.h.bytes = (uint32_t) (p - (uint8_t *) &raw);
		r = hgl_aligned_submit(&gpu, &raw, raw.h.bytes, im);
		if (!r) { drawn++; if (hgl_soft_submit(&raw, raw.h.bytes, ref)) wrong++; }
		else given++;
		for (i = 0; i < ns; i++) if (!twice[i]) {
			if (memcmp(im[i]->base, ref[i]->base, im[i]->bytes)) { if (wrong++ < 5) printf("round %u: surface %u of %u differs, answer %d\n", round, i, ns, r); }
			gone(im[i]); gone(ref[i]);
		}
	}
	hgl_align_reset();
	printf("%u lists drawn, %u given to the CPU untouched (%u refused by the rules), %u different; %u lists with copies, %u copies, %u buffers made\n",
	       drawn, given, refused, wrong, hgl_align_stats.lists, hgl_align_stats.copies, hgl_align_stats.made);
	printf("%u of the refused ones because a surface begins inside a page; %u bytes copied in the mean per list\n", inside_page, (unsigned) (hgl_align_stats.bytes / (hgl_align_stats.lists + 1)));
	return wrong != 0;
}
