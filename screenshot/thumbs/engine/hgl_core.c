/*
 * The part of OpenGL ES 2.0 that QuartzCore uses: 52 functions of the 914 in the table. Drawing calls are collected in a list
 * (hd2gl_abi.h) with the vertices already transformed, and handed over at glFlush, glFinish, at the end of a frame, or when pixels
 * that the list needs are about to change.
 *
 * One lock around every entry: backboardd draws with one thread, others must merely not break anything.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hgl.h"
#include "hgl_fast.h"
#include "hgl_align.h"

#define VERTEX_SHADER 0x8B31
#define FRAGMENT_SHADER 0x8B30
#define TEXTURE_2D 0x0DE1
#define ATTRIBS 8
#define NAMES 8192
#define UNIFORMS (int) (sizeof(uniform_names) / sizeof(uniform_names[0]))
#define LEVELS 11
enum { U_MATRIX, U_TEXMAT0, U_TEXMAT1, U_TEXMAT2, U_ARG, U_TEX0, U_TEX1, U_TEX2, U_COLORS, U_OFFSET0, U_OFFSET1, U_OFFSET2, U_OFFSET3, U_WEIGHT, U_SPECIAL,
	U_TEX3 = U_SPECIAL + 21, U_TEX4, U_TEX5, U_OTHER };
static const char *const uniform_names[] = { "vertex_matrix", "texmat0", "texmat1", "texmat2", "function_arg", "texture0", "texture1", "texture2",
	"color_matrix", "offset0", "offset1", "offset2", "offset3", "weight",
	"blend_color", "texmatD", "ycbcr_matrix0", "ycbcr_matrix1", "ycbcr_matrix2", "chroma_matrix0", "chroma_matrix1", "chroma_matrix2", "axis", "minmax", "bgcolor", "map",
	"threshold", "c_specular", "light_H", "mat_m", "i_specular", "mat_n", "c_modulation", "", "", "texture3", "texture4", "texture5" };
typedef char uniforms_match[sizeof(uniform_names) / sizeof(uniform_names[0]) == U_OTHER ? 1 : -1];
/* where the ones from U_SPECIAL on are kept, and how many numbers they have */
static const struct { uint16_t at; uint8_t size; } special_uniform[] = {
#define AT(f, n) { offsetof(struct hgl_values, f), n }
	AT(blend_color, 4), AT(texmatD, 4), AT(ycbcr[0], 12), AT(ycbcr[1], 12), AT(ycbcr[2], 12), AT(chroma[0], 4), AT(chroma[1], 4), AT(chroma[2], 4), AT(axis, 2), AT(minmax, 2),
	AT(bgcolor, 4), AT(map, 3), AT(threshold, 1), AT(c_specular, 3), AT(light_H, 3), AT(mat_m, 1), AT(i_specular, 1), AT(mat_n, 1), AT(c_modulation, 4),
#undef AT
};
enum { A_POSITION, A_COLOR0, A_COLOR1, A_UV0, A_UV1, A_UV2, A_NORMAL, A_NAMES };
static const char *const attrib_names[A_NAMES] = { "vertex_position", "vertex_color0", "vertex_color1", "vertex_texcoord0", "vertex_texcoord1", "vertex_texcoord2", "vertex_normal" };

struct texture { struct hgl_image *image, *small[LEVELS]; uint8_t min, mag, s, t, opaque, mip; };       /* small: levels 1, 2, ... */
struct shader { GLenum type; char *text; int dead, uses; };
struct program {
	GLuint vertex, fragment;
	int8_t attrib[A_NAMES];
	struct hgl_shader_info info;
	int linked, told;
	float matrix[16], texmat[HD2GL_UNITS][4], arg[4], colors[5][4], offset[4][2], weight[4];
	int unit[HGL_TEXTURES];
	struct hgl_values value;                /* those of U_SPECIAL; the others are filled in when it draws */
};
struct framebuffer { GLuint texture; };
enum { SHADER = 1, PROGRAM };
struct object { uint8_t kind; union { struct shader s; struct program p; } u; };

struct hgl_share {
	int refs;
	struct texture *texture[NAMES];
	struct object *object[NAMES];           /* shaders and programs share their numbers */
	struct framebuffer *framebuffer[256];
};

struct array { int on, size, normalized; GLenum type; GLsizei stride; const uint8_t *at; };
struct hgl_context {
	hgl_share *share;
	const struct hgl_backend *backend;
	GLenum error;
	GLuint program, framebuffer, bound[8];
	unsigned active;
	struct array array[ATTRIBS];
	int blend, scissor_on, viewport[4], scissor[4], align;
	unsigned row_bytes;
	uint8_t src, dst, equation;
	float clear[4], line_width;
	/* the list */
	struct hd2gl_surface surface[HD2GL_MAX_SURFACES];
	struct hgl_image *image[HD2GL_MAX_SURFACES];
	struct hd2gl_command command[HD2GL_MAX_COMMANDS];
	struct hd2gl_vertex vertex[HD2GL_MAX_VERTICES];
	float argument[HD2GL_MAX_ARGUMENTS][4];
	unsigned surfaces, commands, vertices, arguments, failures;
};

struct hgl_stats hgl_stats;
unsigned hgl_surface_limit = 64;
static pthread_mutex_t lock;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void lock_init(void)
{
	pthread_mutexattr_t a;
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&lock, &a);
}
static void enter(void) { pthread_once(&once, lock_init); pthread_mutex_lock(&lock); }
static void leave(void) { pthread_mutex_unlock(&lock); }

static void fail(hgl_context *c, GLenum e, const char *what)
{
	static int logs;
	if (!c->error) c->error = e;
	if (logs++ < 40) hgl_log("gl: %s: error %#x", what, e);
}

void hgl_image_release(struct hgl_image *i) { if (i && --i->refs == 0) i->release(i); }

/* ---------------------------------------------------------------- the list */
static void list_clear(hgl_context *c)
{
	unsigned i;
	for (i = 0; i < c->surfaces; i++) hgl_image_release(c->image[i]);
	c->surfaces = c->commands = c->vertices = c->arguments = 0;
}

/* the first lists, then the 2^n-th: who wanted it drawn, how much, into what, and what became of it */
static const char *asked = "full";
static struct { unsigned number, bytes; } uploaded;
static void tell(const hgl_context *c, int r)
{
	static unsigned lists;
	const struct hgl_image *t = c->image[c->command[c->commands - 1].target];
	if (++lists > 12 && lists & (lists - 1)) return;
	hgl_log("list %u (%s): %u commands, %u surfaces, last into %s %u, %ux%u: %s", lists, asked, c->commands, c->surfaces,
	        t->kind == HD2GL_IOSURFACE ? "surface" : "buffer", t->id, t->w, t->h, !r ? "drawn" : r == HGL_NOT_THIS_ONE ? "by the CPU" : "failed");
	hgl_log("so far copied for the GPU: %u lists, %u copies, %u KiB; draws %u, by the CPU %u of %u pixels", hgl_align_stats.lists, hgl_align_stats.copies,
	        (unsigned) (hgl_align_stats.bytes >> 10), hgl_stats.draws, hgl_stats.special, hgl_stats.special_pixels);
	hgl_log("so far uploaded: %u pictures, %u KiB", uploaded.number, uploaded.bytes >> 10);
}

static int flush(hgl_context *c)
{
	struct hd2gl_list h;
	uint32_t bytes;
	uint8_t *all, *p;
	int r;
	if (!c->commands) { list_clear(c); return 0; }
	if (c->backend->settle) c->backend->settle(c->image, c->surfaces);
	for (r = 0; r < (int) c->surfaces; r++) c->surface[r].id = c->image[r]->id;             /* a picture may have moved since it came into the list */
	memset(&h, 0, sizeof(h));
	h.magic = HD2GL_MAGIC;
	h.version = HD2GL_VERSION;
	h.surfaces = c->surfaces;
	h.commands = c->commands;
	h.vertices = c->vertices;
	h.arguments = c->arguments;
	h.bytes = bytes = (uint32_t) (sizeof(h) + c->surfaces * sizeof(c->surface[0]) + c->commands * sizeof(c->command[0]) + c->vertices * sizeof(c->vertex[0]) +
	                              c->arguments * sizeof(c->argument[0]));
	if (!(all = p = (uint8_t *) malloc(bytes))) { list_clear(c); fail(c, 0x505, "flush"); return -1; }
	memcpy(p, &h, sizeof(h)); p += sizeof(h);
	memcpy(p, c->surface, c->surfaces * sizeof(c->surface[0])); p += c->surfaces * sizeof(c->surface[0]);
	memcpy(p, c->command, c->commands * sizeof(c->command[0])); p += c->commands * sizeof(c->command[0]);
	memcpy(p, c->vertex, c->vertices * sizeof(c->vertex[0])); p += c->vertices * sizeof(c->vertex[0]);
	memcpy(p, c->argument, c->arguments * sizeof(c->argument[0]));
	r = hgl_aligned_submit(c->backend, all, bytes, c->image);          /* and that one hgl_watched_submit */
	hgl_stats.flushes++;
	tell(c, r);
	asked = "full";
	if (!r) { c->failures = 0; hgl_guard_frame(); }
	if (r == HGL_NOT_THIS_ONE) {            /* the whole list goes to the CPU; that is no failure of the GPU */
		if ((r = hgl_soft_submit(all, bytes, c->image))) hgl_stats.failed++;
	} else if (r) {
		if (hgl_stats.failed++ < 20) hgl_log("gl: %s did not draw a list (%d): %u commands", c->backend->name, r, c->commands);
		if (c->backend->submit != hgl_soft_submit) r = hgl_soft_submit(all, bytes, c->image);
		if (++c->failures == 3 && c->backend != &hgl_soft) { hgl_log("gl: three in a row: the CPU draws from now on"); c->backend = &hgl_soft; hgl_align_reset(); hgl_report(HGL_REPORT_FAILED, (unsigned) r, hgl_stats.failed); }
	}
	free(all);
	list_clear(c);
	return r;
}

/* the place of an image in the list's table; -1 = no room */
static int add_image(hgl_context *c, struct hgl_image *i)
{
	struct hd2gl_surface *s;
	unsigned k;
	for (k = 0; k < c->surfaces; k++) if (c->image[k] == i) return (int) k;
	if (k >= hgl_surface_limit) return -1;
	s = &c->surface[k];
	s->kind = i->kind; s->id = i->id; s->format = i->format; s->offset = i->offset;
	s->width = (uint16_t) i->w; s->height = (uint16_t) i->h; s->stride = i->stride;
	c->image[k] = i;
	i->refs++;
	return (int) c->surfaces++;
}

static int in_list(const hgl_context *c, const struct hgl_image *i)
{
	unsigned k;
	for (k = 0; k < c->surfaces; k++) if (c->image[k] == i) return 1;
	return 0;
}

/* ---------------------------------------------------------------- objects */
static struct texture *texture_of(hgl_context *c, GLuint name) { return name && name < NAMES ? c->share->texture[name] : 0; }
static struct texture *bound(hgl_context *c) { return texture_of(c, c->bound[c->active]); }
static struct program *program_of(hgl_context *c, GLuint name)
{
	struct object *o = name && name < NAMES ? c->share->object[name] : 0;
	return o && o->kind == PROGRAM ? &o->u.p : 0;
}
static struct shader *shader_of(hgl_context *c, GLuint name)
{
	struct object *o = name && name < NAMES ? c->share->object[name] : 0;
	return o && o->kind == SHADER ? &o->u.s : 0;
}
static struct hgl_image *target_of(hgl_context *c)
{
	struct framebuffer *f = c->framebuffer && c->framebuffer < 256 ? c->share->framebuffer[c->framebuffer] : 0;
	struct texture *t = f ? texture_of(c, f->texture) : 0;
	return t ? t->image : 0;
}
static void drop_small(struct texture *t)
{
	unsigned k;
	for (k = 0; k < LEVELS; k++) { hgl_image_release(t->small[k]); t->small[k] = 0; }
}
/*
 * QuartzCore wraps surfaces around bitmaps of its own. Our reference to such a surface does not keep the bitmap's memory: QuartzCore frees it as soon as
 * the texture is gone. A list that still needs it is drawn first.
 */
static void set_image(hgl_context *c, struct texture *t, struct hgl_image *i)
{
	if (c && t->image && t->image != i && t->image->kind == HD2GL_IOSURFACE && in_list(c, t->image)) { asked = "picture goes"; flush(c); }
	drop_small(t);
	hgl_image_release(t->image);
	t->image = i;
}
/* does a picture of this size and format belong into this level? */
static int fits(const struct texture *t, int level, uint32_t w, uint32_t h, uint32_t format)
{
	const struct hgl_image *i = t->image;
	return i && level <= LEVELS && (i->w >> level || i->h >> level) && w == (i->w >> level ? i->w >> level : 1) && h == (i->h >> level ? i->h >> level : 1) && format == i->format;
}

static GLuint new_object(hgl_context *c, int kind)
{
	GLuint n;
	for (n = 1; n < NAMES; n++) if (!c->share->object[n]) {
		if (!(c->share->object[n] = (struct object *) calloc(1, sizeof(struct object)))) return 0;
		c->share->object[n]->kind = (uint8_t) kind;
		return n;
	}
	fail(c, 0x505, "no more shaders");
	return 0;
}

static void drop_shader(hgl_context *c, GLuint name)
{
	struct shader *s = shader_of(c, name);
	if (!s || !s->dead || s->uses) return;
	free(s->text);
	free(c->share->object[name]);
	c->share->object[name] = 0;
}

static struct texture *make_texture(hgl_context *c, GLuint name)
{
	struct texture *t;
	if (!name || name >= NAMES) { fail(c, 0x505, "texture name"); return 0; }
	if ((t = c->share->texture[name])) return t;
	if (!(t = (struct texture *) calloc(1, sizeof(*t)))) return 0;
	t->min = t->mag = HD2GL_LINEAR;
	t->s = t->t = HD2GL_REPEAT;
	return c->share->texture[name] = t;
}

/* ---------------------------------------------------------------- entries: every one gets the context as its first argument */
#define C ((hgl_context *) ctx)
#define ENTRY(ret, name, ...) static ret name(void *ctx, __VA_ARGS__)

ENTRY(void, x_BindTexture, GLenum target, GLuint name)
{
	enter();
	if (target != TEXTURE_2D) fail(C, 0x500, "glBindTexture");
	else if (!name || make_texture(C, name)) C->bound[C->active] = name;
	leave();
}
ENTRY(void, x_ActiveTexture, GLenum unit)
{
	enter();
	if (unit - 0x84C0 < 8) C->active = unit - 0x84C0; else fail(C, 0x500, "glActiveTexture");
	leave();
}
ENTRY(void, x_GenTextures, GLsizei n, GLuint *out)
{
	GLuint k = 1;
	enter();
	for (; n > 0; n--, out++) {
		while (k < NAMES && C->share->texture[k]) k++;
		*out = k < NAMES && make_texture(C, k) ? k : 0;
	}
	leave();
}
ENTRY(void, x_DeleteTextures, GLsizei n, const GLuint *names)
{
	enter();
	for (; n > 0; n--, names++) {
		struct texture *t = texture_of(C, *names);
		unsigned k;
		if (!t) continue;
		set_image(C, t, 0);
		free(t);
		C->share->texture[*names] = 0;
		for (k = 0; k < 8; k++) if (C->bound[k] == *names) C->bound[k] = 0;
		for (k = 1; k < 256; k++) if (C->share->framebuffer[k] && C->share->framebuffer[k]->texture == *names) C->share->framebuffer[k]->texture = 0;
	}
	leave();
}
ENTRY(void, x_TexParameteri, GLenum target, GLenum name, GLint v)
{
	struct texture *t;
	uint8_t w = v == 0x2901 ? HD2GL_REPEAT : v == 0x8370 ? HD2GL_MIRROR : HD2GL_CLAMP;
	(void) target;
	enter();
	if ((t = bound(C))) switch (name) {
	case 0x2801: t->min = v == 0x2600 || v == 0x2700 || v == 0x2702 ? HD2GL_NEAREST : HD2GL_LINEAR; t->mip = v >= 0x2700; break;
	case 0x2800: t->mag = v == 0x2600 ? HD2GL_NEAREST : HD2GL_LINEAR; break;
	case 0x2802: t->s = w; break;
	case 0x2803: t->t = w; break;
	}
	leave();
}
ENTRY(void, x_TexParameterf, GLenum target, GLenum name, GLfloat v) { x_TexParameteri(ctx, target, name, (GLint) v); }
ENTRY(void, x_PixelStorei, GLenum name, GLint v)
{
	enter();
	if (name == 0x0CF5) C->align = v;
	else if (name == 0x8A16) C->row_bytes = (unsigned) v;       /* UNPACK_ROW_BYTES_APPLE: used by QuartzCore without asking for it */
	leave();
}

/* Thumbnails of Photos: 16 bit in a word, x 1, red 5, green 5, blue 5 (CGImage with kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder16Little).
 * QuartzCore hands exactly these over as GL_BGRA with GL_UNSIGNED_SHORT_5_5_5_1. They are kept as BGRA8, which everything here draws already.
 * Only with leo_thumbs=1 in the boot arguments (gli_ios.c); without it such a picture is refused as before and nothing is drawn. */
int hgl_thumbs;
static int short_pixels(GLenum format, GLenum type) { return hgl_thumbs && format == 0x80E1 && type == 0x8034; }

uint32_t hgl_format(GLenum format, GLenum type)
{
	int bytes = type == 0x1401 || type == 0x8367;
	if (short_pixels(format, type)) return HD2GL_BGRA8;
	if (format == 0x80E1) return bytes ? HD2GL_BGRA8 : type == 0x8366 ? HD2GL_ARGB1555 : 0;
	if (format == 0x1908 && bytes) return HD2GL_RGBA8;
	if (format == 0x1907 && type == 0x8363) return HD2GL_RGB565;
	if (format == 0x1906 && bytes) return HD2GL_A8;
	if (format == 0x1909 && bytes) return HD2GL_L8;
	if (format == 0x190A && bytes) return HD2GL_LA8;
	return 0;
}

static void upload(hgl_context *c, struct hgl_image *i, GLint x, GLint y, GLsizei w, GLsizei h, const uint8_t *data, int narrow)
{
	unsigned pixel = hd2gl_pixel_bytes(i->format), line = (unsigned) w * (narrow ? 2 : pixel);
	unsigned row = c->row_bytes ? c->row_bytes : (line + (unsigned) c->align - 1) & ~((unsigned) c->align - 1);
	GLsizei k;
	if (row < line) { fail(c, 0x502, "rows shorter than the picture"); return; }
	hgl_cost_count(HGL_N_UPLOAD, line * (unsigned) h);
	for (k = 0; k < h; k++) {
		uint8_t *to = i->base + i->offset + (size_t) (y + k) * i->stride + (unsigned) x * pixel;
		const uint8_t *from = data + (size_t) k * row;
		GLsizei n;
		if (!narrow) { memcpy(to, from, line); continue; }
		for (n = 0; n < w; n++) {
			uint32_t v = from[2 * n] | (uint32_t) from[2 * n + 1] << 8, r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31;
			((uint32_t *) (void *) to)[n] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
		}
	}
	uploaded.number++;
	uploaded.bytes += line * (unsigned) h;
}

ENTRY(void, x_TexImage2D, GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const void *data)
{
	struct texture *t;
	struct hgl_image *i;
	uint32_t f = hgl_format(format, type);
	enter();
	t = target == TEXTURE_2D ? bound(C) : 0;
	if (level > 0) {                            /* QuartzCore's circle for round corners comes with 9 levels */
		if (t && !border && w > 0 && h > 0 && fits(t, level, (uint32_t) w, (uint32_t) h, f) && (i = C->backend->image(f, (uint32_t) w, (uint32_t) h))) {
			if (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data, short_pixels(format, type));
			hgl_image_release(t->small[level - 1]);
			t->small[level - 1] = i;
		}                                   /* otherwise the bigger one is used */
		leave();
		return;
	}
	if (!t || border || w <= 0 || h <= 0 || w > (int) HD2GL_MAX_SIZE || h > (int) HD2GL_MAX_SIZE) fail(C, 0x501, "glTexImage2D");
	else if (!f) { fail(C, 0x500, "glTexImage2D: format"); hgl_log("gl: internal %#x format %#x type %#x", internal, format, type); }
	else if (!(i = C->backend->image(f, (uint32_t) w, (uint32_t) h))) fail(C, 0x505, "glTexImage2D: memory");
	else {
		if (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data, short_pixels(format, type));
		set_image(C, t, i);
		t->opaque = internal == 0x1907 && f != HD2GL_RGB565;
	}
	leave();
}
ENTRY(void, x_TexSubImage2D, GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data)
{
	struct texture *t;
	enter();
	t = target == TEXTURE_2D ? bound(C) : 0;
	if (level > 0) { if (t) drop_small(t); leave(); return; }          /* not seen in QuartzCore: the big picture from now on */
	if (!t || !t->image || x < 0 || y < 0 || w < 0 || h < 0 || (uint32_t) w > t->image->w || (uint32_t) h > t->image->h || (uint32_t) x > t->image->w - (uint32_t) w ||
	    (uint32_t) y > t->image->h - (uint32_t) h) fail(C, 0x501, "glTexSubImage2D");
	else if (hgl_format(format, type) != t->image->format) fail(C, 0x502, "glTexSubImage2D: format");
	else if (data) {
		if (in_list(C, t->image)) flush(C);     /* what is drawn already wants the old picture */
		upload(C, t->image, x, y, w, h, (const uint8_t *) data, short_pixels(format, type));
	}
	leave();
}
ENTRY(void, x_CopyTexSubImage2D, GLenum target, GLint level, GLint x, GLint y, GLint sx, GLint sy, GLsizei w, GLsizei h)
{
	struct texture *t;
	struct hgl_image *from, *to;
	enter();
	t = target == TEXTURE_2D && !level ? bound(C) : 0;
	from = target_of(C);
	to = t ? t->image : 0;
	if (!from || !to || from == to || from->format != to->format || x < 0 || y < 0 || sx < 0 || sy < 0 || w < 0 || h < 0 ||
	    (uint64_t) x + (uint32_t) w > to->w || (uint64_t) y + (uint32_t) h > to->h || (uint64_t) sx + (uint32_t) w > from->w || (uint64_t) sy + (uint32_t) h > from->h)
		fail(C, 0x502, "glCopyTexSubImage2D");
	else {
		unsigned pixel = hd2gl_pixel_bytes(to->format);
		GLsizei k;
		flush(C);
		for (k = 0; k < h; k++) memcpy(to->base + to->offset + (size_t) (y + k) * to->stride + (unsigned) x * pixel,
		                               from->base + from->offset + (size_t) (sy + k) * from->stride + (unsigned) sx * pixel, (unsigned) w * pixel);
	}
	leave();
}
ENTRY(void, x_GenerateMipmap, GLenum target) { struct texture *t; enter(); if (target == TEXTURE_2D && (t = bound(C))) drop_small(t); leave(); }       /* none are made */

ENTRY(GLuint, x_CreateShader, GLenum type)
{
	GLuint n;
	enter();
	if ((n = new_object(C, SHADER))) shader_of(C, n)->type = type;
	leave();
	return n;
}
ENTRY(void, x_ShaderSource, GLuint name, GLsizei count, const char *const *text, const GLint *length)
{
	struct shader *s;
	size_t all = 1, n, at = 0;
	GLsizei i;
	enter();
	if (!(s = shader_of(C, name)) || count < 0) fail(C, 0x501, "glShaderSource");
	else {
		for (i = 0; i < count; i++) all += length && length[i] >= 0 ? (size_t) length[i] : strlen(text[i]);
		free(s->text);
		if ((s->text = (char *) malloc(all))) {
			for (i = 0; i < count; i++) {
				n = length && length[i] >= 0 ? (size_t) length[i] : strlen(text[i]);
				memcpy(s->text + at, text[i], n);
				at += n;
			}
			s->text[at] = 0;
		}
	}
	leave();
}
ENTRY(void, x_CompileShader, GLuint name) { (void) ctx; (void) name; }
static GLuint x_CreateProgram(void *ctx)
{
	GLuint n;
	enter();
	if ((n = new_object(C, PROGRAM))) {
		struct program *p = program_of(C, n);
		if (p) { memset(p->attrib, -1, sizeof(p->attrib)); p->info.program = -1; }
	}
	leave();
	return n;
}
ENTRY(void, x_AttachShader, GLuint program, GLuint shader)
{
	struct program *p;
	struct shader *s;
	enter();
	p = program_of(C, program);
	s = shader_of(C, shader);
	if (!p || !s) fail(C, 0x501, "glAttachShader");
	else {
		GLuint *place = s->type == VERTEX_SHADER ? &p->vertex : &p->fragment;
		if (*place) fail(C, 0x502, "glAttachShader");
		else { *place = shader; s->uses++; }
	}
	leave();
}
ENTRY(void, x_BindAttribLocation, GLuint program, GLuint index, const char *name)
{
	struct program *p;
	int i;
	enter();
	if (!(p = program_of(C, program)) || index >= ATTRIBS) fail(C, 0x501, "glBindAttribLocation");
	else for (i = 0; i < A_NAMES; i++) if (!strcmp(name, attrib_names[i])) p->attrib[i] = (int8_t) index;
	leave();
}
ENTRY(void, x_LinkProgram, GLuint name)
{
	struct program *p;
	struct shader *v, *f;
	enter();
	if (!(p = program_of(C, name))) fail(C, 0x501, "glLinkProgram");
	else {
		v = shader_of(C, p->vertex);
		f = shader_of(C, p->fragment);
		hgl_recognise(v ? v->text : 0, f ? f->text : 0, &p->info);
		if ((p->info.program >= 0 || p->info.special.on) && p->attrib[A_POSITION] < 0) { p->info.program = -1; p->info.special.on = 0; strcpy(p->info.why, "vertex_position is not bound"); }
		p->linked = 1;
		if (p->info.special.on) hgl_log("gl: program %u: %s", name, p->info.why);
		else if (p->info.program < 0 && hgl_stats.unknown_programs++ < 40) hgl_log("gl: program %u cannot be drawn: %s", name, p->info.why);
	}
	leave();
}
ENTRY(void, x_UseProgram, GLuint name)
{
	enter();
	if (name && !program_of(C, name)) fail(C, 0x501, "glUseProgram"); else C->program = name;
	leave();
}
ENTRY(void, x_DeleteObject, GLuint name)        /* glDeleteShader and glDeleteProgram go through one entry */
{
	struct shader *s;
	struct program *p;
	enter();
	if ((s = shader_of(C, name))) { s->dead = 1; drop_shader(C, name); }
	else if ((p = program_of(C, name))) {
		GLuint two[2] = { p->vertex, p->fragment };
		int i;
		if (C->program == name) C->program = 0;
		free(C->share->object[name]);
		C->share->object[name] = 0;
		for (i = 0; i < 2; i++) if ((s = shader_of(C, two[i]))) { s->uses--; drop_shader(C, two[i]); }
	}
	leave();
}
ENTRY(GLint, x_GetUniformLocation, GLuint program, const char *name)
{
	struct program *p;
	GLint r = -1, i;
	enter();
	if ((p = program_of(C, program))) {
		struct shader *v = shader_of(C, p->vertex), *f = shader_of(C, p->fragment);
		if ((v && v->text && hgl_has_word(v->text, name)) || (f && f->text && hgl_has_word(f->text, name)))
			for (r = U_OTHER, i = 0; i < UNIFORMS; i++) if (!strcmp(name, uniform_names[i])) r = i;
	}
	leave();
	return r;
}
static void set_uniform(hgl_context *c, GLint at, const float *v, unsigned n)
{
	struct program *p = program_of(c, c->program);
	if (at < 0) return;
	if (!p) { fail(c, 0x502, "glUniform"); return; }
	if (at == U_MATRIX && n == 16) memcpy(p->matrix, v, 64);
	else if (at >= U_TEXMAT0 && at <= U_TEXMAT2 && n == 4) memcpy(p->texmat[at - U_TEXMAT0], v, 16);
	else if (at == U_ARG && n <= 4) memcpy(p->arg, v, n * 4);
	else if (at == U_COLORS && (n == 9 || n == 12 || n == 20)) {
		unsigned size = n == 20 ? 4 : 3, i;                 /* vec3 [3], vec3 [4] or vec4 [5] */
		memset(p->colors, 0, sizeof(p->colors));
		for (i = 0; i < n; i++) p->colors[i / size][i % size] = v[i];
	} else if (at >= U_OFFSET0 && at <= U_OFFSET3 && n == 2) memcpy(p->offset[at - U_OFFSET0], v, 8);
	else if (at == U_WEIGHT && n <= 4) memcpy(p->weight, v, n * 4);
	else if (at >= U_SPECIAL && at < U_SPECIAL + (int) (sizeof(special_uniform) / sizeof(special_uniform[0])) && n == special_uniform[at - U_SPECIAL].size)
		memcpy((uint8_t *) &p->value + special_uniform[at - U_SPECIAL].at, v, n * 4);
}
ENTRY(void, x_Uniform4f, GLint at, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { float v[4]; v[0] = a; v[1] = b; v[2] = c; v[3] = d; enter(); set_uniform(C, at, v, 4); leave(); }
ENTRY(void, x_Uniform1fv, GLint at, GLsizei n, const float *v) { enter(); set_uniform(C, at, v, 1u * (unsigned) n); leave(); }
ENTRY(void, x_Uniform2fv, GLint at, GLsizei n, const float *v) { enter(); set_uniform(C, at, v, 2u * (unsigned) n); leave(); }
ENTRY(void, x_Uniform3fv, GLint at, GLsizei n, const float *v) { enter(); set_uniform(C, at, v, 3u * (unsigned) n); leave(); }
ENTRY(void, x_Uniform4fv, GLint at, GLsizei n, const float *v) { enter(); set_uniform(C, at, v, 4u * (unsigned) n); leave(); }
ENTRY(void, x_UniformMatrix4fv, GLint at, GLsizei n, GLboolean transpose, const float *v) { (void) transpose; enter(); set_uniform(C, at, v, 16u * (unsigned) n); leave(); }
ENTRY(void, x_Uniform1i, GLint at, GLint v)
{
	struct program *p;
	enter();
	if ((p = program_of(C, C->program)) && at >= U_TEX0 && at <= U_TEX2) p->unit[at - U_TEX0] = v;
	else if (p && at >= U_TEX3 && at <= U_TEX5) p->unit[3 + at - U_TEX3] = v;
	leave();
}

ENTRY(void, x_GenFramebuffers, GLsizei n, GLuint *out)
{
	GLuint k = 1;
	enter();
	for (; n > 0; n--, out++) {
		while (k < 256 && C->share->framebuffer[k]) k++;
		*out = k < 256 && (C->share->framebuffer[k] = (struct framebuffer *) calloc(1, sizeof(struct framebuffer))) ? k : 0;
	}
	leave();
}
ENTRY(void, x_BindFramebuffer, GLenum target, GLuint name)
{
	(void) target;
	enter();
	if (name >= 256) fail(C, 0x505, "glBindFramebuffer");
	else {
		if (name && !C->share->framebuffer[name]) C->share->framebuffer[name] = (struct framebuffer *) calloc(1, sizeof(struct framebuffer));
		C->framebuffer = name;
	}
	leave();
}
ENTRY(void, x_DeleteFramebuffers, GLsizei n, const GLuint *names)
{
	enter();
	for (; n > 0; n--, names++) if (*names && *names < 256) {
		free(C->share->framebuffer[*names]);
		C->share->framebuffer[*names] = 0;
		if (C->framebuffer == *names) C->framebuffer = 0;
	}
	leave();
}
ENTRY(void, x_FramebufferTexture2D, GLenum target, GLenum place, GLenum kind, GLuint texture, GLint level)
{
	(void) target;
	enter();
	if (!C->framebuffer || !C->share->framebuffer[C->framebuffer]) fail(C, 0x502, "glFramebufferTexture2D");
	else if (place != 0x8CE0 || (texture && kind != TEXTURE_2D) || level) fail(C, 0x500, "glFramebufferTexture2D");
	else C->share->framebuffer[C->framebuffer]->texture = texture;
	leave();
}

ENTRY(void, x_Enable, GLenum what) { enter(); if (what == 0x0BE2) C->blend = 1; else if (what == 0x0C11) C->scissor_on = 1; leave(); }
ENTRY(void, x_Disable, GLenum what) { enter(); if (what == 0x0BE2) C->blend = 0; else if (what == 0x0C11) C->scissor_on = 0; leave(); }
static int factor_of(GLenum f)
{
	static const uint8_t from_300[] = { HD2GL_F_SRC, HD2GL_F_1_SRC, HD2GL_F_SRCA, HD2GL_F_1_SRCA, HD2GL_F_DSTA, HD2GL_F_1_DSTA, HD2GL_F_DST, HD2GL_F_1_DST };
	return f <= 1 ? (int) f : f - 0x300 < 8 ? from_300[f - 0x300] : -1;
}
ENTRY(void, x_BlendFunc, GLenum src, GLenum dst)
{
	int s = factor_of(src), d = factor_of(dst);
	enter();
	if (s < 0 || d < 0) fail(C, 0x500, "glBlendFunc"); else { C->src = (uint8_t) s; C->dst = (uint8_t) d; }
	leave();
}
ENTRY(void, x_BlendEquation, GLenum e)
{
	enter();
	switch (e) {
	case 0x8006: C->equation = HD2GL_E_ADD; break;
	case 0x800A: C->equation = HD2GL_E_SUB; break;
	case 0x800B: C->equation = HD2GL_E_REVSUB; break;
	case 0x8007: C->equation = HD2GL_E_MIN; break;
	case 0x8008: C->equation = HD2GL_E_MAX; break;
	default: fail(C, 0x500, "glBlendEquation");
	}
	leave();
}
static void rect(hgl_context *c, int *r, GLint x, GLint y, GLsizei w, GLsizei h)
{
	enter();
	if (w < 0 || h < 0) fail(c, 0x501, "glViewport or glScissor"); else { r[0] = x; r[1] = y; r[2] = w; r[3] = h; }
	leave();
}
ENTRY(void, x_Viewport, GLint x, GLint y, GLsizei w, GLsizei h) { rect(C, C->viewport, x, y, w, h); }
ENTRY(void, x_Scissor, GLint x, GLint y, GLsizei w, GLsizei h) { rect(C, C->scissor, x, y, w, h); }
ENTRY(void, x_LineWidth, GLfloat w) { enter(); if (w > 0) C->line_width = w; else fail(C, 0x501, "glLineWidth"); leave(); }
ENTRY(void, x_ClearColor, GLfloat r, GLfloat g, GLfloat b, GLfloat a) { enter(); C->clear[0] = r; C->clear[1] = g; C->clear[2] = b; C->clear[3] = a; leave(); }

static void cut(int64_t *box, const int *r)
{
	int64_t x1 = (int64_t) r[0] + r[2], y1 = (int64_t) r[1] + r[3];
	if (r[0] > box[0]) box[0] = r[0];
	if (r[1] > box[1]) box[1] = r[1];
	if (x1 < box[2]) box[2] = x1;
	if (y1 < box[3]) box[3] = y1;
}

/* A new command for the bound target; 0 = nothing to be seen, or no target */
static struct hd2gl_command *begin(hgl_context *c, int op, unsigned vertices)
{
	struct hgl_image *t = target_of(c);
	struct hd2gl_command *q;
	int64_t box[4] = { 0, 0, 0, 0 };
	if (!t) { fail(c, 0x506, "no target"); hgl_stats.skipped++; return 0; }
	box[2] = t->w; box[3] = t->h;
	if (c->scissor_on) cut(box, c->scissor);
	if (op == HD2GL_DRAW) cut(box, c->viewport);
	if (box[2] <= box[0] || box[3] <= box[1]) return 0;
	if (c->commands == HD2GL_MAX_COMMANDS || c->vertices + vertices > HD2GL_MAX_VERTICES || c->arguments + HD2GL_PROGRAM_ARGUMENTS_MAX > HD2GL_MAX_ARGUMENTS || c->surfaces + 1 + HD2GL_UNITS > hgl_surface_limit) flush(c);
	hgl_cost_begin();
	q = &c->command[c->commands];
	memset(q, 0, sizeof(*q));
	q->op = (uint8_t) op;
	q->target = (uint8_t) add_image(c, t);
	q->x = (uint16_t) box[0]; q->y = (uint16_t) box[1];
	q->w = (uint16_t) (box[2] - box[0]); q->h = (uint16_t) (box[3] - box[1]);
	return q;
}

static uint8_t byte_of(float f) { return f > 0 ? f < 1 ? (uint8_t) (f * 255 + .5f) : 255 : 0; }

ENTRY(void, x_Clear, GLbitfield mask)
{
	struct hd2gl_command *q;
	int k;
	enter();
	if (mask & 0x4000 && (q = begin(C, HD2GL_CLEAR, 0))) {
		for (k = 0; k < 4; k++) q->color[k] = byte_of(C->clear[k]);
		C->commands++;
		hgl_stats.clears++;
	}
	leave();
}

static int fetch(const struct array *a, unsigned i, float *v)
{
	const uint8_t *p;
	unsigned size = a->type == 0x1406 ? 4 : a->type == 0x1401 ? 1 : 0, stride = a->stride ? (unsigned) a->stride : size * (unsigned) a->size;
	int k;
	v[0] = v[1] = v[2] = 0; v[3] = 1;
	if (!a->on || !a->at || !size) return 0;
	p = a->at + (size_t) i * stride;
	for (k = 0; k < a->size; k++) {
		if (size == 4) memcpy(&v[k], p + 4 * k, 4);
		else v[k] = a->normalized ? p[k] / 255.f : p[k];
	}
	return 1;
}

static int finite_f(float f) { uint32_t u; memcpy(&u, &f, 4); return (u & 0x7f800000u) != 0x7f800000u; }

static int vertex(hgl_context *c, struct program *p, const struct hgl_image *t, unsigned i, unsigned units, struct hd2gl_vertex *o)
{
	float v[4], q[4];
	unsigned k, n;
	int good = 1;
	const int *w = c->viewport;
	if (!fetch(&c->array[p->attrib[A_POSITION]], i, v)) return 0;
	for (k = 0; k < 4; k++) q[k] = p->matrix[k] * v[0] + p->matrix[4 + k] * v[1] + p->matrix[8 + k] * v[2] + p->matrix[12 + k] * v[3];
	o->pos[0] = q[0] * w[2] / t->w + q[3] * ((2.f * w[0] + w[2]) / t->w - 1);     /* from the viewport to the whole target */
	o->pos[1] = q[1] * w[3] / t->h + q[3] * ((2.f * w[1] + w[3]) / t->h - 1);
	o->pos[2] = 0;                                                                   /* there is no depth buffer */
	o->pos[3] = q[3];
	for (n = 0; n < 2; n++) {
		if (p->attrib[A_COLOR0 + n] < 0 || !fetch(&c->array[p->attrib[A_COLOR0 + n]], i, v)) v[0] = v[1] = v[2] = v[3] = 1;
		for (k = 0; k < 4; k++) o->color[n][k] = byte_of(v[k]);
	}
	for (n = 0; n < HD2GL_UNITS; n++) {
		o->uv[n][0] = o->uv[n][1] = 0;
		if (n >= units || p->attrib[A_UV0 + n] < 0 || !fetch(&c->array[p->attrib[A_UV0 + n]], i, v)) continue;
		for (k = 0; k < 2; k++) { o->uv[n][k] = v[k] * p->texmat[n][k] + p->texmat[n][2 + k]; good &= finite_f(o->uv[n][k]); }
	}
	return good && finite_f(o->pos[0]) && finite_f(o->pos[1]) && finite_f(o->pos[3]);
}

static unsigned index_at(const void *index, GLenum type, unsigned i)
{
	return type == 0x1403 ? ((const uint16_t *) index)[i] : ((const uint8_t *) index)[i];
}

/* the program's uniforms as the list wants them; 0 = something in it is not a number */
static int arguments(const struct program *p, unsigned n, float (*o)[4])
{
	unsigned i, k;
	memset(o, 0, n * sizeof(*o));
	for (i = 0; i < n; i++) {
		if (p->info.program >= HD2GL_P_TAPS4) {
			int at = p->info.tap[i][0];
			const float *f = at ? p->offset[(at < 0 ? -at : at) - 1] : 0;
			for (k = 0; k < 2; k++) o[i][k] = f ? (at < 0 ? -f[k] : f[k]) * p->texmat[0][k] : 0;
			o[i][2] = p->weight[p->info.tap[i][1]];
		} else memcpy(o[i], p->info.program >= HD2GL_P_MATRIX3 ? p->colors[i] : p->arg, 16);
		for (k = 0; k < 4; k++) if (!finite_f(o[i][k])) return 0;
	}
	return 1;
}

/* Nothing outside of its corners is touched: a smaller box saves the GPU strips. Left alone when a corner is behind the eye or far away */
static void tighten(struct hd2gl_command *q, const struct hd2gl_vertex *v, const struct hgl_image *t)
{
	int64_t box[4] = { 1 << 20, 1 << 20, -1, -1 };
	unsigned i, k;
	for (i = 0; i < q->count; i++) for (k = 0; k < 2; k++) {
		float f = (v[i].pos[k] / v[i].pos[3] + 1) * .5f * (float) (k ? t->h : t->w);
		if (!(v[i].pos[3] > 1e-3f) || !(f > -1e6f && f < 1e6f)) return;
		if ((int64_t) f - 2 < box[k]) box[k] = (int64_t) f - 2;
		if ((int64_t) f + 2 > box[2 + k]) box[2 + k] = (int64_t) f + 2;
	}
	if (box[0] < q->x) box[0] = q->x;
	if (box[1] < q->y) box[1] = q->y;
	if (box[2] > q->x + q->w) box[2] = q->x + q->w;
	if (box[3] > q->y + q->h) box[3] = q->y + q->h;
	if (box[2] <= box[0] || box[3] <= box[1]) { q->count = 0; return; }     /* not to be seen */
	q->x = (uint16_t) box[0]; q->y = (uint16_t) box[1];
	q->w = (uint16_t) (box[2] - box[0]); q->h = (uint16_t) (box[3] - box[1]);
}

/* The level for a triangle: texels of the big picture per pixel along its edges. -1 = the same place everywhere, any level does.
   One level for the triangle, not a mix of two as with GL_LINEAR_MIPMAP_LINEAR */
static int level_of(const struct texture *x, const struct hgl_image *t, const struct hd2gl_vertex *v, unsigned unit)
{
	float most = 0;
	int i, k, level = 0;
	for (i = 0; i < 3; i++) if (!(v[i].pos[3] > 1e-3f)) return 0;
	for (i = 0; i < 3; i++) {
		const struct hd2gl_vertex *a = &v[i], *b = &v[(i + 1) % 3];
		float texels = 0, pixels = 0, d;
		for (k = 0; k < 2; k++) {
			d = (b->uv[unit][k] - a->uv[unit][k]) * (float) (k ? x->image->h : x->image->w);
			texels += d * d;
			d = (b->pos[k] / b->pos[3] - a->pos[k] / a->pos[3]) * .5f * (float) (k ? t->h : t->w);
			pixels += d * d;
		}
		if (pixels > 1e-6f && texels / pixels > most) most = texels / pixels;
	}
	if (most < 1e-6f) return -1;
	while (level < LEVELS && x->small[level] && most > 2) { most *= .25f; level++; }       /* squares: from 1.41 texels on the next one */
	return level;
}

/* the corners of triangle n */
static void corners(GLenum mode, unsigned n, unsigned *at)
{
	if (mode == 4) { at[0] = 3 * n; at[1] = at[0] + 1; at[2] = at[0] + 2; }
	else if (mode == 5) { at[0] = n + (n & 1); at[1] = n + !(n & 1); at[2] = n + 2; }
	else { at[0] = 0; at[1] = n + 1; at[2] = n + 2; }
}

/*
 * Lines (GL_LINES 1, GL_LINE_LOOP 2, GL_LINE_STRIP 3). QuartzCore draws shapes with them: a hairline as pairs of places, a filled path as one line from
 * the middle of the first pixel to the middle of the pixel behind the last one, for each row. Here each line is two triangles, wide across the line's
 * main direction as OpenGL ES 2.0 (3.4.2) has it: with width 1 one pixel for each step, the first pixel belongs to the line, the last does not.
 */
static unsigned lines_of(GLenum mode, GLsizei count) { return count < 2 ? 0 : mode == 1 ? (unsigned) count / 2 : mode == 2 ? (unsigned) count : (unsigned) count - 1; }
static void ends(GLenum mode, unsigned n, unsigned count, unsigned *at)
{
	at[0] = mode == 1 ? 2 * n : n;
	at[1] = at[0] + 1 < count ? at[0] + 1 : 0;
}
static struct hd2gl_vertex between(const struct hd2gl_vertex *a, const struct hd2gl_vertex *b, float f)
{
	struct hd2gl_vertex o = *a;
	unsigned n, k;
	for (k = 0; k < 4; k++) o.pos[k] = a->pos[k] + (b->pos[k] - a->pos[k]) * f;
	for (n = 0; n < 2; n++) for (k = 0; k < 4; k++) o.color[n][k] = (uint8_t) ((float) a->color[n][k] + ((float) b->color[n][k] - (float) a->color[n][k]) * f + .5f);
	for (n = 0; n < HD2GL_UNITS; n++) for (k = 0; k < 2; k++) o.uv[n][k] = a->uv[n][k] + (b->uv[n][k] - a->uv[n][k]) * f;
	return o;
}
/* v: both ends in, six corners out (ends 0 0 1 1 1 0). f: how far along the line the ends are after cutting. 0 = nothing to be seen */
static int line(const struct hgl_context *c, const struct hgl_image *t, struct hd2gl_vertex *v, float *f)
{
	const struct hd2gl_vertex a = v[0], b = v[1];
	struct hd2gl_vertex e[2];
	float d[2], size[2], back[2], side[2] = { 0, 0 }, width = c->line_width < 1.5f ? 1 : c->line_width < 64 ? (float) (int) (c->line_width + .5f) : 64, long_way;
	unsigned k, i, main_way;
	f[0] = 0; f[1] = 1;
	for (k = 0; k < 5; k++) {               /* what is behind the eye or far outside is cut off. The edge of the picture itself is left to the box */
		float da = k == 4 ? a.pos[3] - 2e-5f : 2 * a.pos[3] + (k & 1 ? a.pos[k >> 1] : -a.pos[k >> 1]);
		float db = k == 4 ? b.pos[3] - 2e-5f : 2 * b.pos[3] + (k & 1 ? b.pos[k >> 1] : -b.pos[k >> 1]);
		if (!(da >= 0) && !(db >= 0)) return 0;
		if (!(da >= 0)) { da = da / (da - db); if (da > f[0]) f[0] = da; }
		else if (!(db >= 0)) { da = da / (da - db); if (da < f[1]) f[1] = da; }
	}
	if (!(f[0] < f[1])) return 0;
	e[0] = f[0] > 0 ? between(&a, &b, f[0]) : a;
	e[1] = f[1] < 1 ? between(&a, &b, f[1]) : b;
	if (!(e[0].pos[3] > 1e-5f) || !(e[1].pos[3] > 1e-5f)) return 0;
	for (k = 0; k < 2; k++) {
		size[k] = .5f * (float) (k ? t->h : t->w);
		d[k] = (e[1].pos[k] / e[1].pos[3] - e[0].pos[k] / e[0].pos[3]) * size[k];
	}
	main_way = (d[1] < 0 ? -d[1] : d[1]) > (d[0] < 0 ? -d[0] : d[0]);
	long_way = d[main_way] < 0 ? -d[main_way] : d[main_way];
	if (!(long_way > 0) || !finite_f(long_way)) return 0;
	/* Ends in the middle of a pixel are the rule, and rounding must not decide there: 1/16 pixel back along the line, 1/16 across it. The GPU counts in such steps */
	for (k = 0; k < 2; k++) back[k] = -d[k] / long_way / 16 / size[k];
	back[!main_way] += 1 / 16.f / size[!main_way];
	side[!main_way] = .5f * width / size[!main_way];
	for (i = 0; i < 6; i++) {
		static const uint8_t end[6] = { 0, 0, 1, 1, 1, 0 }, far_side[6] = { 0, 1, 1, 1, 0, 0 };
		v[i] = e[end[i]];
		for (k = 0; k < 2; k++) {
			v[i].pos[k] += (back[k] + (far_side[i] ? side[k] : -side[k])) * v[i].pos[3];
			if (!finite_f(v[i].pos[k])) return 0;
		}
	}
	return 1;
}

static int special_corner(hgl_context *c, struct program *p, struct hgl_image *t, const struct hgl_values *v, unsigned images, unsigned i, struct hgl_special_vertex *o)
{
	float normal[4];
	unsigned k;
	if (!vertex(c, p, t, i, images, &o->v)) return 0;
	if (p->info.special.function == HGL_F_LANCZOS) {        /* its vertex shader leaves texmat0 to the other one */
		fetch(&c->array[p->attrib[A_UV0] < 0 ? 0 : p->attrib[A_UV0]], i, normal);
		o->v.uv[0][0] = normal[0] - .5f * v->axis[0];
		o->v.uv[0][1] = normal[1] - .5f * v->axis[1];
		if (!finite_f(normal[0]) || !finite_f(normal[1])) return 0;
	}
	if (p->attrib[A_NORMAL] < 0 || !fetch(&c->array[p->attrib[A_NORMAL]], i, normal)) normal[0] = normal[1] = normal[2] = 0;
	for (k = 0; k < 3; k++) o->normal[k] = finite_f(normal[k]) ? normal[k] : 0;
	return 1;
}

/* A drawing the list has no words for: everything before it is drawn, then the CPU draws this one. 0 = done or nothing to see */
static int draw_special(hgl_context *c, struct program *p, struct hgl_image *t, GLenum mode, GLint first, unsigned count, unsigned shapes, GLenum type, const void *index)
{
	const struct hgl_special *sp = &p->info.special;
	struct texture *from[1 + HGL_TEXTURES] = { 0 };
	struct hgl_image *image[1 + HGL_TEXTURES];
	struct hd2gl_unit how[1 + HGL_TEXTURES];
	struct hgl_values v = p->value;
	struct hd2gl_command *q, box;
	unsigned opaque = 0, k, n, j, at[3], pixels = 0, images = 0, slow = 0, n_pixels, lines = mode < 4, piece;
	const float *f = (const float *) &v;
	uint64_t since;
	if (t->format != HD2GL_BGRA8 && t->format != HD2GL_RGBA8 && t->format != HD2GL_RGB565) return -1;
	memset(how, 0, sizeof(how));
	for (k = 0; k <= HGL_TEXTURES; k++) if (k < HGL_TEXTURES ? sp->t[k].used : sp->dest == HGL_D_TEXTURE) {
		int unit = p->unit[k < HGL_TEXTURES ? sp->t[k].unit : sp->dest_unit];
		if (!(from[k] = unit >= 0 && unit < 8 ? texture_of(c, c->bound[unit]) : 0) || !from[k]->image) return -1;
		if (k < HGL_TEXTURES && sp->t[k].image >= images) images = sp->t[k].image + 1u;
		how[k].filter = (uint8_t) (from[k]->min | from[k]->mag << 4);
		how[k].wrap = (uint8_t) (from[k]->s | from[k]->t << 4);
		opaque |= (unsigned) from[k]->opaque << k;
	}
	memcpy(v.texmat, p->texmat, sizeof(v.texmat));
	memcpy(v.arg, p->arg, sizeof(v.arg));
	memcpy(v.colors, p->colors, sizeof(v.colors));
	for (k = 0; k < 2; k++) {               /* from the viewport to the whole target, as the corners */
		float size = (float) (k ? t->h : t->w), w = (float) c->viewport[2 + k];
		v.texmatD[2 + k] += v.texmatD[k] * ((size - 2.f * (float) c->viewport[k]) / w - 1);
		v.texmatD[k] *= size / w;
	}
	for (k = 0; k < sizeof(v) / 4; k++) if (!finite_f(f[k])) { hgl_stats.skipped++; return 0; }
	flush(c);
	if (!(q = begin(c, HD2GL_DRAW, 0))) return 0;
	box = *q;
	list_clear(c);
	box.blend = (uint8_t) c->blend;
	box.src = c->src; box.dst = c->dst; box.equation = c->equation;
	since = hgl_now();
	for (n = 0; n < shapes; n++) {
		struct hgl_special_vertex six[6], *o = six;
		if (lines) ends(mode, n, count, at); else corners(mode, n, at);
		for (j = 0; j < 3 - lines; j++) if (!special_corner(c, p, t, &v, images, index ? index_at(index, type, at[j]) : (unsigned) first + at[j], &o[j])) break;
		if (j < 3 - lines) continue;
		if (lines) {
			struct hd2gl_vertex corner[6];
			float normal[2][3], f[2];
			for (j = 0; j < 2; j++) { corner[j] = o[j].v; memcpy(normal[j], o[j].normal, sizeof(normal[j])); }
			if (!line(c, t, corner, f)) continue;
			for (j = 0; j < 6; j++) {
				o[j].v = corner[j];
				for (k = 0; k < 3; k++) o[j].normal[k] = normal[0][k] + (normal[1][k] - normal[0][k]) * f[j >= 2 && j <= 4];
			}
		}
		for (piece = 0; piece <= lines; piece++, o += 3) {
			for (k = 0; k <= HGL_TEXTURES; k++) {
				int level = 0;
				image[k] = 0;
				if (!from[k]) continue;
				if (k < HGL_TEXTURES && from[k]->mip && from[k]->small[0]) {
					struct hd2gl_vertex three[3];
					for (j = 0; j < 3; j++) three[j] = o[j].v;
					level = level_of(from[k], t, three, sp->t[k].image);
				}
				image[k] = level > 0 ? from[k]->small[level - 1] : from[k]->image;
			}
			n_pixels = hgl_fast_special(&box, t, image, how, opaque, o, sp);
			if (n_pixels == HGL_NOT_FAST) n_pixels = hgl_soft_special(&box, t, image, how, opaque, o, sp, &v), slow += n_pixels;
			pixels += n_pixels;
		}
	}
	hgl_cost_time(HGL_T_CPU, since);
	hgl_cost_count(HGL_N_CPU, 1);
	hgl_stats.special_pixels += pixels;
	hgl_stats.special++;
	if (!(hgl_stats.special & (hgl_stats.special - 1)))           /* the 1st, 2nd, 4th, 8th ... */
		hgl_log("gl: %u drawings by the CPU so far, %u thousand pixels, %u by the list; this one: %s, %u pixels, %u of them the slow way, d0 %u, blending %u", hgl_stats.special, hgl_stats.special_pixels / 1000, hgl_stats.draws, p->info.why, pixels, slow, sp->dest, c->blend);
	return 0;
}

/* A drawing that is not understood is left out, and said so. Only when most of the picture is missing that way, 60 frames in a row, the kernel's switch
   is told, which goes back to Apple's renderer and starts SpringBoard again */
#define MOSTLY_MISSING 60u
static struct { unsigned now, before, frames, program, mode; } left_out;
static void leave_out(unsigned program, unsigned mode) { left_out.now++; left_out.program = program; left_out.mode = mode; }
static void count_left_out(void)
{
	unsigned drawn = hgl_stats.draws + hgl_stats.special, here = drawn - left_out.before;
	left_out.before = drawn;
	if (left_out.now > here) { if (++left_out.frames == MOSTLY_MISSING) hgl_report(HGL_REPORT_UNKNOWN, left_out.program, left_out.mode); }
	else if (here) left_out.frames = 0;
	left_out.now = 0;
}

static void draw(hgl_context *c, GLenum mode, GLint first, GLsizei count, GLenum type, const void *index)
{
	static const uint8_t need[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS, with[HD2GL_PROGRAMS] = HD2GL_PROGRAM_ARGUMENTS;
	struct program *p = program_of(c, c->program);
	struct hgl_image *t = target_of(c);
	unsigned lines = mode >= 1 && mode <= 3, done = 0, units, k, j, each = lines ? 6 : 3;
	unsigned shapes = lines ? lines_of(mode, count) : count < 3 ? 0 : mode == 4 ? (unsigned) count / 3 : (unsigned) count - 2;
	if (!shapes) return;
	if (p && t && p->info.special.on && mode >= 1 && mode <= 6 && (!index || type == 0x1403 || type == 0x1401) && !draw_special(c, p, t, mode, first, (unsigned) count, shapes, type, index)) return;
	if (!p || !t || p->info.program < 0 || mode < 1 || mode > 6 || (index && type != 0x1403 && type != 0x1401)) {
		if (hgl_stats.skipped++ < 40) hgl_log("gl: draw skipped: mode %u, %d vertices: %s", mode, count, !p ? "no program" : !t ? "no target" :
		                                      p->info.program < 0 ? p->info.why : "kind of primitive or index");
		if (p && t) leave_out(c->program, mode);
		return;
	}
	units = need[p->info.program];
	while (done < shapes) {
		unsigned now = shapes - done < 6144 / each ? shapes - done : 6144 / each;
		struct hd2gl_command *q = begin(c, HD2GL_DRAW, now * each);
		struct hd2gl_vertex *o;
		struct texture *from[HD2GL_UNITS];
		int level[HD2GL_UNITS] = { -1, -1, -1 };
		if (!q) return;
		q->program = (uint8_t) p->info.program;
		q->blend = (uint8_t) c->blend;
		q->src = c->src; q->dst = c->dst; q->equation = c->equation;
		q->argument = c->arguments;
		q->arguments = with[p->info.program];
		if (!arguments(p, q->arguments, &c->argument[c->arguments])) { hgl_stats.skipped++; return; }
		for (k = 0; k < units; k++) {
			struct texture *x = p->unit[k] >= 0 && p->unit[k] < 8 ? texture_of(c, c->bound[p->unit[k]]) : 0;
			if (!x || !x->image || (x->image->kind == t->kind && x->image->id == t->id)) {
				if (hgl_stats.skipped++ < 40) hgl_log("gl: draw skipped: texture %u %s", k, x && x->image ? "is the target" : "has no picture");
				return;
			}
			from[k] = x;
			q->unit[k].swizzle = x->opaque && p->info.swizzle[k] == HD2GL_TEXEL ? HD2GL_OPAQUE : p->info.swizzle[k];
			q->unit[k].filter = (uint8_t) (x->min | x->mag << 4);
			q->unit[k].wrap = (uint8_t) (x->s | x->t << 4);
		}
		q->first = c->vertices;
		for (; now; now--, done++) {
			unsigned at[3];
			o = &c->vertex[c->vertices];
			if (lines) ends(mode, done, (unsigned) count, at); else corners(mode, done, at);
			for (j = 0; j < 3 - lines; j++) if (!vertex(c, p, t, index ? index_at(index, type, at[j]) : (unsigned) first + at[j], units, &o[j])) break;
			if (j < 3 - lines) continue;        /* a triangle or line without a proper place is left out */
			if (lines) { float f[2]; if (!line(c, t, o, f)) continue; }
			for (k = 0; k < units; k++) if (from[k]->mip && from[k]->small[0]) {
				int want = level_of(from[k], t, o, k);
				if (want >= 0 && level[k] >= 0 && want != level[k]) break;
				if (want >= 0) level[k] = want;
			}
			if (k < units) break;               /* another level: the rest is a new command */
			c->vertices += each;
		}
		for (k = 0; k < units; k++) q->unit[k].surface = (uint8_t) add_image(c, level[k] > 0 ? from[k]->small[level[k] - 1] : from[k]->image);
		q->count = c->vertices - q->first;
		if (q->count) tighten(q, &c->vertex[q->first], t);
		if (!q->count) { c->vertices = q->first; continue; }
		c->commands++;
		c->arguments += q->arguments;
		hgl_stats.draws++;
		hgl_stats.vertices += q->count;
	}
}
ENTRY(void, x_DrawArrays, GLenum mode, GLint first, GLsizei n) { enter(); if (first < 0) fail(C, 0x501, "glDrawArrays"); else draw(C, mode, first, n, 0, 0); leave(); }
ENTRY(void, x_DrawElements, GLenum mode, GLsizei n, GLenum type, const void *index) { enter(); if (index) draw(C, mode, 0, n, type, index); leave(); }
ENTRY(void, x_VertexAttribPointer, GLuint i, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *at)
{
	enter();
	if (i >= ATTRIBS || size < 1 || size > 4 || stride < 0) fail(C, 0x501, "glVertexAttribPointer");
	else {
		struct array *a = &C->array[i];
		a->size = size; a->type = type; a->normalized = normalized; a->stride = stride; a->at = (const uint8_t *) at;
	}
	leave();
}
ENTRY(void, x_EnableVertexAttribArray, GLuint i) { enter(); if (i < ATTRIBS) C->array[i].on = 1; leave(); }
ENTRY(void, x_DisableVertexAttribArray, GLuint i) { enter(); if (i < ATTRIBS) C->array[i].on = 0; leave(); }

static void x_Flush(void *ctx) { enter(); asked = "asked"; flush(C); asked = "full"; leave(); }
ENTRY(void, x_FinishObject, GLenum kind, GLint name) { (void) kind; (void) name; x_Flush(ctx); }
static GLenum x_GetError(void *ctx) { GLenum e; enter(); e = C->error; C->error = 0; leave(); return e; }
ENTRY(void, x_GetIntegerv, GLenum name, GLint *v)
{
	(void) ctx;
	switch (name) {
	case 0x8872: case 0x8B4D: *v = 8; break;                /* texture units */
	case 0x0D33: *v = (GLint) HD2GL_MAX_SIZE; break;
	case 0x0D3A: v[0] = v[1] = (GLint) HD2GL_MAX_SIZE; break;
	case 0x8869: *v = ATTRIBS; break;
	default: hgl_log("gl: glGetIntegerv %#x: 0", name); *v = 0; break;
	}
}
ENTRY(const GLubyte *, x_GetString, GLenum name)
{
	(void) ctx;
	switch (name) {
	case 0x1F00: return (const GLubyte *) "HTC Leo";
	case 0x1F01: return (const GLubyte *) "hd2gl";
	case 0x1F02: return (const GLubyte *) "OpenGL ES 2.0 hd2gl";
	case 0x8B8C: return (const GLubyte *) "OpenGL ES GLSL ES 1.00 (fixed programs)";
	/* Framebuffer fetch: drawings that read what is underneath are done by the CPU (draw_special), which can simply look; without it QuartzCore
	   would copy the screen first. It asks for it in three places only (0x32cfc990, 0x32d018e0, 0x32d7b38c).
	   No half floats or derivatives: QuartzCore then takes other ways */
	case 0x1F03: return (const GLubyte *) "GL_OES_framebuffer_object GL_OES_texture_npot GL_EXT_texture_format_BGRA8888 GL_APPLE_texture_format_BGRA8888 GL_EXT_shader_framebuffer_fetch ";
	default: return (const GLubyte *) "";
	}
}

static const struct { short slot; void *entry; } table[] = {
#define E(slot, f) { slot, (void *) (size_t) f }
	E(5, x_BindTexture), E(7, x_BlendFunc), E(10, x_Clear), E(12, x_ClearColor), E(56, x_CopyTexSubImage2D), E(59, x_DeleteTextures), E(63, x_Disable),
	E(65, x_DrawArrays), E(67, x_DrawElements), E(72, x_Enable), E(89, x_Flush), E(90, x_Flush), E(98, x_GenTextures), E(102, x_GetError),
	E(104, x_GetIntegerv), E(117, x_GetString), E(155, x_LineWidth), E(195, x_PixelStorei), E(251, x_Scissor), E(301, x_TexImage2D), E(302, x_TexParameterf),
	E(304, x_TexParameteri), E(307, x_TexSubImage2D), E(335, x_Viewport), E(338, x_BlendEquation), E(342, x_ActiveTexture), E(470, x_FinishObject),
	E(511, x_VertexAttribPointer), E(512, x_EnableVertexAttribArray), E(513, x_DisableVertexAttribArray), E(591, x_DeleteObject), E(594, x_CreateShader),
	E(595, x_ShaderSource), E(596, x_CompileShader), E(597, x_CreateProgram), E(598, x_AttachShader), E(599, x_LinkProgram), E(600, x_UseProgram),
	E(605, x_Uniform4f), E(606, x_Uniform1i), E(610, x_Uniform1fv), E(611, x_Uniform2fv), E(612, x_Uniform3fv), E(613, x_Uniform4fv), E(620, x_UniformMatrix4fv),
	E(625, x_GetUniformLocation), E(630, x_BindAttribLocation), E(672, x_BindFramebuffer), E(673, x_DeleteFramebuffers), E(674, x_GenFramebuffers),
	E(677, x_FramebufferTexture2D), E(681, x_GenerateMipmap),
	/* 902 glFramebufferParameteriAPPLE belongs to an extension that is not reported: it stays with the stubs */
#undef E
};

void hgl_fill_table(void **out)
{
	unsigned i;
	for (i = 0; i < HGL_SLOTS; i++) out[i] = hgl_missing(i);
	for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) out[table[i].slot] = table[i].entry;
}

/* ---------------------------------------------------------------- contexts */
hgl_share *hgl_share_create(void)
{
	hgl_share *s = (hgl_share *) calloc(1, sizeof(*s));
	if (s) s->refs = 1;
	return s;
}
void hgl_share_destroy(hgl_share *s)
{
	unsigned i;
	enter();
	if (s && --s->refs == 0) {
		for (i = 0; i < NAMES; i++) {
			if (s->texture[i]) { set_image(0, s->texture[i], 0); free(s->texture[i]); }
			if (s->object[i]) { if (s->object[i]->kind == SHADER) free(s->object[i]->u.s.text); free(s->object[i]); }
		}
		for (i = 0; i < 256; i++) free(s->framebuffer[i]);
		free(s);
	}
	leave();
}
hgl_context *hgl_create(hgl_share *s, const struct hgl_backend *b)
{
	hgl_context *c = s && b ? (hgl_context *) calloc(1, sizeof(*c)) : 0;
	if (!c) return 0;
	enter();
	c->share = s;
	s->refs++;
	c->backend = b;
	c->align = 4;
	c->src = HD2GL_F_ONE;
	c->dst = HD2GL_F_ZERO;
	c->line_width = 1;
	leave();
	return c;
}
void hgl_destroy(hgl_context *c)
{
	hgl_share *s;
	if (!c) return;
	enter();
	flush(c);
	s = c->share;
	free(c);
	leave();
	hgl_share_destroy(s);
}
int hgl_bind_image(hgl_context *c, GLenum target, struct hgl_image *i)
{
	struct texture *t;
	enter();
	t = target == TEXTURE_2D ? bound(c) : 0;
	if (t) { set_image(c, t, i); t->opaque = 0; } else hgl_image_release(i);
	leave();
	return t ? 0 : -1;
}
int hgl_flush(hgl_context *c) { int r; enter(); asked = "display"; r = flush(c); asked = "full"; count_left_out(); hgl_cost_frame(); leave(); return r; }
