/*
 * Is everything the old engine could do still the same, byte for byte? Linked in front of host_test.c with
 *   -Wl,--wrap=hgl_soft_submit,--wrap=hgl_soft_special,--wrap=hgl_fast_special
 * once with the old hgl_core.c and once with the new one: every list, every picture it makes and every triangle handed to the CPU goes into one sum.
 */
#include <stdio.h>
#include "../engine/hgl.h"
#include "../engine/hgl_fast.h"

static uint64_t sum = 1469598103934665603u;
static unsigned long long lists, bytes, triangles;
static void add(const void *p, size_t n) { const uint8_t *b = (const uint8_t *) p; bytes += n; while (n--) sum = (sum ^ *b++) * 1099511628211u; }
__attribute__((destructor)) static void tell(void) { printf("SUM %016llx over %llu lists, %llu triangles by the CPU, %llu bytes\n", (unsigned long long) sum, lists, triangles, bytes); }

int __real_hgl_soft_submit(const void *l, uint32_t n, struct hgl_image *const *im);
int __wrap_hgl_soft_submit(const void *l, uint32_t n, struct hgl_image *const *im)
{
	uint32_t k, many = n >= sizeof(struct hd2gl_list) ? ((const struct hd2gl_list *) l)->surfaces : 0;
	int r;
	add(l, n);
	r = __real_hgl_soft_submit(l, n, im);
	add(&r, sizeof(r));
	if (!r) for (k = 0; k < many; k++) add(im[k]->base, im[k]->bytes);
	lists++;
	return r;
}
unsigned __real_hgl_fast_special(const struct hd2gl_command *, struct hgl_image *, struct hgl_image *const *, const struct hd2gl_unit *, unsigned, const struct hgl_special_vertex *, const struct hgl_special *);
unsigned __wrap_hgl_fast_special(const struct hd2gl_command *c, struct hgl_image *t, struct hgl_image *const *x, const struct hd2gl_unit *h, unsigned o, const struct hgl_special_vertex *v, const struct hgl_special *s)
{
	unsigned r;
	add(c, sizeof(*c)); add(h, sizeof(*h) * (1 + HGL_TEXTURES)); add(&o, sizeof(o)); add(v, 3 * sizeof(*v)); add(s, sizeof(*s));
	r = __real_hgl_fast_special(c, t, x, h, o, v, s);
	add(&r, sizeof(r)); add(t->base, t->bytes);
	triangles++;
	return r;
}
unsigned __real_hgl_soft_special(const struct hd2gl_command *, struct hgl_image *, struct hgl_image *const *, const struct hd2gl_unit *, unsigned, const struct hgl_special_vertex *, const struct hgl_special *, const struct hgl_values *);
unsigned __wrap_hgl_soft_special(const struct hd2gl_command *c, struct hgl_image *t, struct hgl_image *const *x, const struct hd2gl_unit *h, unsigned o, const struct hgl_special_vertex *v, const struct hgl_special *s, const struct hgl_values *val)
{
	unsigned r;
	add(val, sizeof(*val));
	r = __real_hgl_soft_special(c, t, x, h, o, v, s, val);
	add(&r, sizeof(r)); add(t->base, t->bytes);
	return r;
}
