#include "hd2gl_check.h"

uint32_t hd2gl_pixel_bytes(uint32_t format)
{
	static const uint8_t bytes[HD2GL_FORMATS] = { 0, 4, 4, 2, 2, 1, 1, 2 };
	return format < HD2GL_FORMATS ? bytes[format] : 0;
}

static int is_target(uint32_t format) { return format == HD2GL_BGRA8 || format == HD2GL_RGBA8 || format == HD2GL_RGB565; }

/* infinite or not a number. Read as bytes of memory, so that no floating point register is touched */
static int bad_float(const float *f)
{
	const uint8_t *b = (const uint8_t *) f;
	return (b[3] & 0x7f) == 0x7f && (b[2] & 0x80);
}

#define RULE(n, bad) do { if (bad) return (n); } while (0)

int hd2gl_check(const void *data, uint32_t bytes, hd2gl_resolve resolve, void *who, struct hd2gl_view *v, uint32_t *at)
{
	static const uint8_t units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS, arguments[HD2GL_PROGRAMS] = HD2GL_PROGRAM_ARGUMENTS;
	const struct hd2gl_list *l = (const struct hd2gl_list *) data;
	uint32_t i, k, access[HD2GL_MAX_SURFACES];

	*at = 0;
	RULE(1, !data || ((uintptr_t) data & 3) || bytes < sizeof(*l) || bytes > HD2GL_MAX_BYTES);
	RULE(2, l->magic != HD2GL_MAGIC || l->version != HD2GL_VERSION || l->reserved);
	RULE(3, l->surfaces > HD2GL_MAX_SURFACES || l->commands > HD2GL_MAX_COMMANDS || l->vertices > HD2GL_MAX_VERTICES || l->arguments > HD2GL_MAX_ARGUMENTS);
	/* cannot overflow: the four numbers were bounded in the line above */
	RULE(4, l->bytes != bytes || bytes != sizeof(*l) + l->surfaces * sizeof(*v->surface) + l->commands * sizeof(*v->command) + l->vertices * sizeof(*v->vertex) +
	        l->arguments * sizeof(*v->argument));
	v->list = l;
	v->surface = (const struct hd2gl_surface *) (l + 1);
	v->command = (const struct hd2gl_command *) (v->surface + l->surfaces);
	v->vertex = (const struct hd2gl_vertex *) (v->command + l->commands);
	v->argument = (const float (*)[4]) (v->vertex + l->vertices);

	for (i = 0; i < l->surfaces; i++) {
		const struct hd2gl_surface *s = &v->surface[i];
		uint32_t pixel = hd2gl_pixel_bytes(s->format), size;
		*at = i;
		RULE(10, !pixel || (s->kind != HD2GL_IOSURFACE && s->kind != HD2GL_BUFFER));
		RULE(11, !s->width || !s->height || s->width > HD2GL_MAX_SIZE || s->height > HD2GL_MAX_SIZE);
		RULE(12, s->stride < s->width * pixel || s->stride > HD2GL_MAX_SIZE * 4 || s->stride % pixel || s->offset % 4);
		access[i] = 0;
		size = resolve(who, s->kind, s->id, &access[i]);
		/* stride * height is at most 16 MiB */
		RULE(13, !size || s->offset > size || size - s->offset < s->stride * (s->height - 1u) + s->width * pixel);
	}
	for (i = 0; i < l->commands; i++) {
		const struct hd2gl_command *c = &v->command[i];
		const struct hd2gl_surface *t;
		*at = i;
		RULE(20, c->op != HD2GL_CLEAR && c->op != HD2GL_DRAW);
		RULE(21, c->target >= l->surfaces || c->zero);
		t = &v->surface[c->target];
		RULE(22, !is_target(t->format) || !(access[c->target] & HD2GL_WRITE));
		RULE(23, !c->w || !c->h || (uint32_t) c->x + c->w > t->width || (uint32_t) c->y + c->h > t->height);
		if (c->op == HD2GL_CLEAR) continue;
		RULE(24, c->program >= HD2GL_PROGRAMS || units[c->program] > HD2GL_UNITS);
		RULE(25, c->blend > 1 || c->src >= HD2GL_FACTORS || c->dst >= HD2GL_FACTORS || c->equation >= HD2GL_EQUATIONS);
		RULE(26, !c->count || c->count % 3 || c->first > l->vertices || c->count > l->vertices - c->first);
		RULE(27, c->arguments != arguments[c->program] || c->argument > l->arguments || c->arguments > l->arguments - c->argument);
		for (k = 0; k < units[c->program]; k++) {
			const struct hd2gl_unit *u = &c->unit[k];
			RULE(28, u->surface >= l->surfaces || !(access[u->surface] & HD2GL_READ));
			RULE(29, u->swizzle >= HD2GL_SWIZZLES || (u->filter & 15) > HD2GL_LINEAR || u->filter >> 4 > HD2GL_LINEAR ||
			         (u->wrap & 15) > HD2GL_MIRROR || u->wrap >> 4 > HD2GL_MIRROR);
			/* a texture that is being drawn into gives a different picture on every machine */
			RULE(30, v->surface[u->surface].kind == t->kind && v->surface[u->surface].id == t->id);
		}
	}
	for (i = 0; i < l->vertices; i++) {
		*at = i;
		for (k = 0; k < 4; k++) RULE(40, bad_float(&v->vertex[i].pos[k]));
		for (k = 0; k < HD2GL_UNITS; k++) RULE(41, bad_float(&v->vertex[i].uv[k][0]) || bad_float(&v->vertex[i].uv[k][1]));
	}
	for (i = 0; i < l->arguments; i++) {
		*at = i;
		for (k = 0; k < 4; k++) RULE(42, bad_float(&v->argument[i][k]));
	}
	return 0;
}
