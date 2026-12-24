/*
 * A checked list as commands for the Adreno 200's command processor.
 *
 * The GPU draws into 256 KiB of its own memory. A target is therefore done in strips: old picture in, all commands for this target,
 * new picture out. Commands with the same target that follow each other share the strips.
 *
 * Register meanings and the order of the steps: Mesa's freedreno driver (MIT, Rob Clark and Jonathan Marek, see NOTICE). Own code.
 */
#include "hd2gl_pm4.h"

enum { TILE_BYTES = 0x40000, RECT = 8, TRIANGLES = 4 };
enum { OP_DRAW_INDX = 0x22, OP_WAIT_IDLE = 0x26, OP_IM_LOAD_IMM = 0x2b, OP_SET_CONSTANT = 0x2d, OP_INVALIDATE = 0x3b,
       OP_EVENT_WRITE = 0x46, OP_SHADER_BASES = 0x4a, OP_DRAW_INIT_FLAGS = 0x4b, OP_WAIT_REG_EQ = 0x52 };
enum { CACHE_FLUSH_TS = 4, CACHE_FLUSH = 6 };
enum { R_RBBM_STATUS = 0x5d0, R_SQ_INST_STORE = 0xd02, R_TC_CNTL_STATUS = 0xe00, R_TP0_CHICKEN = 0xe1e, R_RB_BC_CONTROL = 0xf01 };
enum { C_SURFACE_INFO = 0x2000, C_SCREEN_SCISSOR = 0x200e, C_WINDOW_OFFSET = 0x2080, C_WINDOW_SCISSOR = 0x2081, C_MAX_VTX = 0x2100,
       C_INDX_OFFSET = 0x2102, C_COLOR_MASK = 0x2104, C_BLEND_RED = 0x2105, C_VPORT = 0x210f, C_PROGRAM_CNTL = 0x2180,
       C_CONTEXT_MISC = 0x2181, C_INTERPOLATOR = 0x2182, C_WRAPPING = 0x2183, C_DEPTHCONTROL = 0x2200, C_BLEND_CONTROL = 0x2201,
       C_COLORCONTROL = 0x2202, C_CLIP_CNTL = 0x2204, C_SC_MODE = 0x2205, C_VTE_CNTL = 0x2206, C_MODECONTROL = 0x2208,
       C_SAMPLE_POS = 0x220a, C_VIZ_QUERY = 0x2293, C_LINE_CNTL = 0x2300, C_AA_CONFIG = 0x2301, C_VTX_CNTL = 0x2302,
       C_VS_CONST = 0x2307, C_PS_CONST = 0x2308, C_AA_MASK = 0x2312, C_VERTEX_REUSE = 0x2316, C_OUT_DEALLOC = 0x2317,
       C_COPY_CONTROL = 0x2318, C_COPY_OFFSET = 0x231c, C_COLOR_DEST_MASK = 0x2326 };
enum { ONE = 0x3f800000 };

typedef uint32_t __attribute__((may_alias)) word;                   /* floats and bytes moved as words */
struct out { uint32_t *w, n, max, program, bgra, vertices, trial; };          /* program, bgra: what is loaded now; ~0 = nothing */
volatile uint32_t hd2gl_try;

/* ---- the GPU's address space */
void hd2gl_space_reset(struct hd2gl_space *s)
{
	uint32_t i;
	uint32_t end = hd2gl_try & HD2GL_TRY_TABLE ? (s->next - HD2GL_VA_BASE) >> 12 : HD2GL_VA_PAGES;      /* behind next nothing was put in */
	for (i = (HD2GL_SURFACE_VA - HD2GL_VA_BASE) >> 12; i < end; i++) s->pte[i] = 0;
	s->next = HD2GL_SURFACE_VA;
}

uint32_t hd2gl_space_take(struct hd2gl_space *s, uint32_t bytes)
{
	uint32_t va = s->next, room = HD2GL_VA_END - va;
	if (!bytes || bytes > room || room - bytes < 8192) return 0;
	s->next = va + ((bytes + 4095u) & ~4095u) + 4096u;             /* one page behind it stays without memory */
	return va;
}

int hd2gl_space_page(struct hd2gl_space *s, uint32_t va, uint32_t physical, uint32_t access)
{
	if (va < HD2GL_VA_BASE || va >= HD2GL_VA_END || (va | physical) & 4095u || !physical) return -1;
	s->pte[(va - HD2GL_VA_BASE) >> 12] = physical | (access & HD2GL_WRITE ? HD2GL_PTE_WRITE : 0) | HD2GL_PTE_READ;
	return 0;
}

/* ---- packets */
static void put(struct out *o, uint32_t v) { if (o->n < o->max) o->w[o->n] = v; o->n++; }
static void pkt0(struct out *o, uint32_t reg, uint32_t v) { put(o, reg); put(o, v); }
static void pkt3(struct out *o, uint32_t op, uint32_t count) { put(o, 0xc0000000u | (count - 1u) << 16 | op << 8); }
static void run(struct out *o, uint32_t where, const uint32_t *v, uint32_t n)
{
	uint32_t i;
	pkt3(o, OP_SET_CONSTANT, n + 1u);
	put(o, where);
	for (i = 0; i < n; i++) put(o, v[i]);
}
static void ctx(struct out *o, uint32_t reg, uint32_t v) { run(o, 0x40000u | (reg - 0x2000u), &v, 1); }
static void ctx_run(struct out *o, uint32_t reg, const uint32_t *v, uint32_t n) { run(o, 0x40000u | (reg - 0x2000u), v, n); }
static void idle(struct out *o) { pkt3(o, OP_WAIT_IDLE, 1); put(o, 0); }
static void flush(struct out *o) { unsigned i, n = o->trial & HD2GL_TRY_FLUSH ? 1 : 12; for (i = 0; i < n; i++) { pkt3(o, OP_EVENT_WRITE, 1); put(o, CACHE_FLUSH); } idle(o); }

/* n / 2 as the bits of a float; |n| < 2^20 */
static uint32_t half_float(int32_t n)
{
	uint32_t sign = n < 0 ? 0x80000000u : 0, v = n < 0 ? (uint32_t) -n : (uint32_t) n, e = 126 + 23;
	if (!v) return 0;
	while (!(v & 0x800000u)) { v <<= 1; e--; }
	return sign | e << 23 | (v & 0x7fffffu);
}

static void draw(struct out *o, uint32_t shape, uint32_t first, uint32_t count)
{
	uint32_t v[2];
	v[0] = (o->vertices + first * 48u) | 3u; v[1] = count * 48u;  /* the exact range: the fetch cannot leave it */
	run(o, 0x1009cu, v, 2);
	v[0] = count - 1u; v[1] = 0;
	ctx_run(o, C_MAX_VTX, v, 2);
	pkt0(o, R_TC_CNTL_STATUS, 1);
	pkt3(o, OP_WAIT_REG_EQ, 4); put(o, R_RBBM_STATUS); put(o, 0); put(o, 0x1000); put(o, 1);
	pkt3(o, OP_DRAW_INDX, 2); put(o, 0); put(o, count << 16 | 2u << 6 | shape);
	if (!(o->trial & HD2GL_TRY_IDLE)) idle(o);
}

static void program(struct out *o, uint32_t which, uint32_t bgra)
{
	struct hd2gl_code vs, ps;
	uint32_t i;
	if (o->program == which && o->bgra == bgra) return;
	hd2gl_vertex_code(&vs, (int) bgra, which == HD2GL_P_COLOR_COLORA);
	if (hd2gl_pixel_code(&ps, which)) { o->n = o->max + 1; return; }        /* cannot be: hd2gl_pm4_can has asked before */
	if (o->trial & HD2GL_TRY_IDLE) idle(o);                         /* a draw may still run the program that is replaced here */
	pkt3(o, OP_IM_LOAD_IMM, vs.words + 2u); put(o, 0); put(o, vs.words); for (i = 0; i < vs.words; i++) put(o, vs.word[i]);
	pkt3(o, OP_IM_LOAD_IMM, ps.words + 2u); put(o, 1); put(o, ps.words); for (i = 0; i < ps.words; i++) put(o, ps.word[i]);
	/* three parameters from the vertex program; colour only from the pixel program */
	ctx(o, C_PROGRAM_CNTL, 2u << 27 | 2u << 20 | 0x30000u | ps.registers << 8 | vs.registers);
	if (which == HD2GL_P_SCALE_ALPHA || which == HD2GL_P_MONOCHROME || which == HD2GL_P_LUMINANCE || which == HD2GL_P_MATRIX4) {
		uint32_t v[8];
		v[0] = v[3] = v[7] = 0; v[1] = ONE; v[2] = 0x3727c5acu;                  /* 0.00001 */
		v[4] = bgra ? 0x3d93a92au : 0x3e59999au; v[5] = 0x3f372474u; v[6] = bgra ? 0x3e59999au : 0x3d93a92au;      /* 0.2125, 0.7154, 0.0721 */
		run(o, 0x480u + 4u * HD2GL_FIXED_CONSTANT, v, 8);
	}
	o->program = which; o->bgra = bgra;
}

/* a command's arguments into c0.. For a BGRA target r and b change places: in every column of a matrix, and the columns for r and b */
static void arguments(struct out *o, const struct hd2gl_view *l, const struct hd2gl_command *c, uint32_t bgra)
{
	uint32_t v[4u * HD2GL_PROGRAM_ARGUMENTS_MAX], i, k, n = c->arguments, matrix = bgra && c->program >= HD2GL_P_MATRIX3 && c->program <= HD2GL_P_MATRIX4;
	if (!n || n > HD2GL_PROGRAM_ARGUMENTS_MAX) return;
	for (i = 0; i < n; i++) for (k = 0; k < 4; k++) {
		uint32_t column = matrix && i < 3 ? 2u - i : i, line = matrix && k < 3 ? 2u - k : k;
		v[4u * i + k] = ((const word *) (const void *) l->argument[c->argument + column])[line];
	}
	if (o->trial & HD2GL_TRY_IDLE) idle(o);
	run(o, 0x480, v, 4u * n);
}

/* ---- textures */
/* which byte or field of a texel is r g b a; 4 = 0, 5 = 1 */
static const uint8_t channel[HD2GL_FORMATS][4] = { { 4, 4, 4, 4 }, { 2, 1, 0, 3 }, { 0, 1, 2, 3 }, { 2, 1, 0, 5 }, { 2, 1, 0, 3 }, { 4, 4, 4, 0 }, { 0, 0, 0, 5 }, { 0, 0, 0, 1 } };
static const uint8_t hardware[HD2GL_FORMATS] = { 0, 6, 6, 4, 3, 2, 2, 10 };       /* 8888, 8888, 565, 1555, 8, 8, 88 */
static const uint8_t swizzle[HD2GL_SWIZZLES][4] = { { 0, 1, 2, 3 }, { 0, 1, 2, 5 }, { 1, 0, 3, 2 }, { 1, 0, 3, 5 }, { 2, 1, 0, 3 }, { 2, 1, 0, 5 },
	{ 4, 4, 4, 3 }, { 4, 4, 4, 4 }, { 0, 0, 0, 0 }, { 3, 3, 3, 3 } };
static const uint8_t wrapping[3] = { 2, 0, 1 };                                  /* last texel, repeat, mirror */

static uint32_t pitch(const struct hd2gl_surface *s) { return s->stride / hd2gl_pixel_bytes(s->format); }

static void texture(struct out *o, uint32_t unit, const struct hd2gl_surface *s, uint32_t base, const uint8_t *order, uint32_t filter, uint32_t wrap)
{
	uint32_t v[6];
	v[0] = (uint32_t) wrapping[wrap & 15] << 10 | (uint32_t) wrapping[wrap >> 4] << 13 | 2u << 16 | (pitch(s) >> 5) << 22;
	v[1] = hardware[s->format] | 1u << 11 | (base + s->offset);
	v[2] = (s->width - 1u) | (s->height - 1u) << 13;
	v[3] = (uint32_t) order[0] << 1 | (uint32_t) order[1] << 4 | (uint32_t) order[2] << 7 | (uint32_t) order[3] << 10 |
	       (filter >> 4) << 19 | (filter & 15) << 21 | 2u << 23;     /* one size only */
	v[4] = 0;
	v[5] = 1u << 9;                                                  /* flat */
	run(o, 0x10000u + 6u * unit, v, 6);
}

/* ---- strips */
struct strip { const struct hd2gl_surface *s; uint32_t base, y, h, bgra; };

static void viewport(struct out *o, uint32_t w, uint32_t h, uint32_t up)
{
	uint32_t v[6];
	v[0] = v[1] = half_float((int32_t) w);
	v[2] = half_float((int32_t) h);
	v[3] = half_float((int32_t) h - 2 * (int32_t) up);
	v[4] = v[5] = 0;
	ctx_run(o, C_VPORT, v, 6);
}

/* 0 = nothing of it lies in the strip */
static int scissor(struct out *o, const struct strip *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	uint32_t v[2], top = y > t->y ? y - t->y : 0, end = y + h;
	if (end <= t->y || y >= t->y + t->h) return 0;
	end -= t->y;
	if (end > t->h) end = t->h;
	v[0] = 0x80000000u | top << 16 | x;
	v[1] = end << 16 | (x + w);
	ctx_run(o, C_WINDOW_SCISSOR, v, 2);
	return 1;
}

static uint32_t factor(uint32_t f) { static const uint8_t to[HD2GL_FACTORS] = { 0, 1, 4, 5, 8, 9, 6, 7, 10, 11 }; return to[f]; }

static void blending(struct out *o, const struct hd2gl_command *c)
{
	static const uint8_t how[HD2GL_EQUATIONS] = { 0, 1, 4, 2, 3 };
	uint32_t v[2], one;
	v[0] = 1; v[1] = 0xc27;                                          /* as it is; no blending, no dithering, no alpha test */
	if (c && c->blend) {
		one = c->equation >= HD2GL_E_MIN ? 1u | 1u << 8 : factor(c->src) | factor(c->dst) << 8;
		one |= (uint32_t) how[c->equation] << 5;
		v[0] = one | one << 16;
		v[1] = 0xc07;
	}
	ctx_run(o, C_BLEND_CONTROL, v, 2);
}

static void restore(struct out *o, const struct strip *t)
{
	static const uint8_t same[4] = { 0, 1, 2, 3 };                   /* bytes in, the same bytes out */
	program(o, HD2GL_P_TEX, t->bgra);
	texture(o, 0, t->s, t->base, same, 0, 0);
	blending(o, 0);
	(void) scissor(o, t, 0, t->y, t->s->width, t->h);
	draw(o, TRIANGLES, 0, 6);
}

static void resolve(struct out *o, const struct strip *t)
{
	uint32_t v[4];
	if (o->trial & HD2GL_TRY_IDLE) idle(o);                         /* everything is drawn before it is copied out */
	program(o, HD2GL_P_COLOR, t->bgra);
	viewport(o, t->s->width, t->h, 0);                               /* the rectangle is exactly the strip */
	(void) scissor(o, t, 0, t->y, t->s->width, t->h);
	v[0] = 0;
	v[1] = t->base + t->s->offset;
	v[2] = pitch(t->s) >> 5;
	v[3] = 0x3c058;                                                  /* 8888, rows one after the other, all four bytes, no exchange */
	ctx_run(o, C_COPY_CONTROL, v, 4);
	ctx(o, C_COPY_OFFSET, t->y << 13);
	ctx(o, C_DEPTHCONTROL, 8);
	ctx(o, C_MODECONTROL, 6);
	draw(o, RECT, 6, 3);
	ctx(o, C_MODECONTROL, 4);
	ctx(o, C_DEPTHCONTROL, 0);
	flush(o);
}

static void command(struct out *o, const struct hd2gl_view *l, const uint32_t *base, const struct strip *t, const struct hd2gl_command *c, uint32_t first)
{
	static const uint8_t units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS;
	uint32_t k, i;
	if (!scissor(o, t, c->x, c->y, c->w, c->h)) return;
	if (c->op == HD2GL_CLEAR) {
		program(o, HD2GL_P_COLOR, t->bgra);
		blending(o, 0);
		draw(o, TRIANGLES, first, 6);
		return;
	}
	program(o, c->program, t->bgra);
	for (k = 0; k < units[c->program]; k++) {
		const struct hd2gl_unit *u = &c->unit[k];
		const struct hd2gl_surface *s = &l->surface[u->surface];
		uint8_t order[4], x;
		for (i = 0; i < 4; i++) { x = swizzle[u->swizzle][i]; order[i] = x > 3 ? x : channel[s->format][x]; }
		if (t->bgra) { x = order[0]; order[0] = order[2]; order[2] = x; }
		texture(o, k, s, base[u->surface], order, u->filter, u->wrap);
	}
	arguments(o, l, c, t->bgra);
	blending(o, c);
	draw(o, TRIANGLES, first, c->count);
}

/* An upright rectangle over all of the target that takes no notice of the old picture? Only bits are compared; "no" is always a safe answer */
static int paints_all(const struct hd2gl_view *l, const struct hd2gl_command *c)
{
	const word *v[6];
	uint32_t i, at, seen[2] = { 0, 0 }, side[2][2] = { { 0, 0 }, { 0, 0 } }, axis;
	if (c->op != HD2GL_DRAW || c->blend || c->count != 6) return 0;
	for (i = 0; i < 6; i++) {
		v[i] = (const word *) (const void *) l->vertex[c->first + i].pos;
		if (v[i][3] != ONE) return 0;
		for (axis = at = 0; axis < 2; axis++) {
			uint32_t p = v[i][axis], far = !(p >> 31);            /* -1 or less, or 1 or more; every corner of a side at the same place */
			if ((p & 0x7fffffffu) < ONE) return 0;
			if (side[axis][far] && side[axis][far] != p) return 0;
			side[axis][far] = p;
			at |= far << axis;
		}
		seen[i / 3] |= 1u << at;
	}
	/* three different corners each, and the two missing ones opposite each other */
	return (seen[0] == 7 && seen[1] == 14) || (seen[0] == 14 && seen[1] == 7) || (seen[0] == 11 && seen[1] == 13) || (seen[0] == 13 && seen[1] == 11);
}

/* Is nothing left of what was in the strip before this command? */
static int covers(const struct hd2gl_view *l, const struct hd2gl_command *c, const struct strip *t)
{
	return (c->op == HD2GL_CLEAR || paints_all(l, c)) && !c->x && c->w == t->s->width && c->y <= t->y && (uint32_t) c->y + c->h >= t->y + t->h;
}

int hd2gl_pm4_can(const struct hd2gl_view *l)
{
	struct hd2gl_code code;
	uint32_t i;
	for (i = 0; i < l->list->surfaces; i++) {
		const struct hd2gl_surface *s = &l->surface[i];
		uint32_t px = hd2gl_pixel_bytes(s->format);
		if (s->offset & 4095u) return HD2GL_PM4_BASE;
		if (s->stride % (32u * px) || s->stride / px > 4096u) return HD2GL_PM4_PITCH;       /* strips are 32 lines or more */
	}
	for (i = 0; i < l->list->commands; i++) {
		const struct hd2gl_command *c = &l->command[i];
		const struct hd2gl_surface *t = &l->surface[c->target];
		if (t->format != HD2GL_BGRA8 && t->format != HD2GL_RGBA8) return HD2GL_PM4_TARGET_FORMAT;
		if (t->stride > 8192u) return HD2GL_PM4_PITCH;
		if (c->op == HD2GL_DRAW && hd2gl_pixel_code(&code, c->program)) return HD2GL_PM4_PROGRAM;
	}
	return 0;
}

/* corners of the whole target; two triangles, then the rectangle in the order the GPU wants */
static void corners(struct hd2gl_vertex *v, uint32_t n, const uint8_t *color)
{
	static const uint8_t at[HD2GL_VTX_EXTRA] = { 0, 1, 3, 0, 3, 2, 2, 3, 0 };      /* bit 0: right, bit 1: last line */
	uint32_t i, k;
	for (i = 0; i < n; i++) {
		word *w = (word *) (void *) &v[i];
		uint32_t right = at[i] & 1, down = at[i] >> 1;
		for (k = 0; k < 12; k++) w[k] = 0;
		w[0] = right ? ONE : 0x80000000u | ONE;
		w[1] = down ? ONE : 0x80000000u | ONE;
		w[3] = ONE;
		w[4] = right ? ONE : 0;
		w[5] = down ? ONE : 0;
		if (color) for (k = 0; k < 4; k++) v[i].color[0][k] = color[k];
	}
}

int hd2gl_pm4_build(const struct hd2gl_view *l, const uint32_t *base, uint32_t vertexAddress, struct hd2gl_vertex *vertex, uint32_t *cmd, uint32_t max, uint32_t *used)
{
	struct out o;
	uint32_t i, j, k, clears = 0, given, before;
	int r = hd2gl_pm4_can(l);
	*used = 0;
	if (r) return r;
	o.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = vertexAddress; o.trial = hd2gl_try;
	corners(vertex, HD2GL_VTX_EXTRA, 0);
	for (i = 0; i < l->list->commands; i++) if (l->command[i].op == HD2GL_CLEAR) corners(vertex + HD2GL_VTX_EXTRA + 6u * clears++, 6, l->command[i].color);
	given = HD2GL_VTX_EXTRA + 6u * clears;
	{
		const word *from = (const word *) (const void *) l->vertex;
		word *to = (word *) (void *) (vertex + given);
		for (i = 0; i < l->list->vertices * 12u; i++) to[i] = from[i];
	}
	for (i = before = 0; i < l->list->commands; i = j) {
		const struct hd2gl_surface *s = &l->surface[l->command[i].target];
		uint32_t top = ~0u, end = 0, rows = TILE_BYTES / (pitch(s) * 4u) & ~31u, v[3], in = 0;
		struct strip t;
		for (j = i; j < l->list->commands && l->command[j].target == l->command[i].target; j++) {
			const struct hd2gl_command *c = &l->command[j];
			if (c->y < top) top = c->y;
			if ((uint32_t) c->y + c->h > end) end = (uint32_t) c->y + c->h;
			in += c->op == HD2GL_CLEAR;
		}
		t.s = s; t.base = base[l->command[i].target]; t.bgra = s->format == HD2GL_BGRA8;
		for (t.y = top & ~31u; t.y < end; t.y += rows) {
			uint32_t nr = before, whole = 0, from = i;
			t.h = end - t.y < rows ? end - t.y : rows;
			v[0] = pitch(s); v[1] = 5; v[2] = 0;                    /* 8888 at the start of the GPU's memory, no depth */
			ctx_run(&o, C_SURFACE_INFO, v, 3);
			v[0] = 0; v[1] = t.h << 16 | s->width;
			ctx_run(&o, C_SCREEN_SCISSOR, v, 2);
			viewport(&o, s->width, s->height, t.y);
			if (o.trial & HD2GL_TRY_HIDDEN) for (k = j; k-- > i;) if (covers(l, &l->command[k], &t)) { from = k; break; }
			for (k = i; k < from; k++) nr += l->command[k].op == HD2GL_CLEAR;       /* their corners are left out as well */
			for (k = from; k < j && !whole; k++) {                    /* does the first command here paint all of the strip? */
				const struct hd2gl_command *c = &l->command[k];
				if ((uint32_t) c->y + c->h <= t.y || c->y >= t.y + t.h) continue;
				whole = (uint32_t) covers(l, c, &t);
				break;
			}
			if (!whole) restore(&o, &t);
			for (k = from; k < j; k++) {
				const struct hd2gl_command *c = &l->command[k];
				command(&o, l, base, &t, c, c->op == HD2GL_CLEAR ? HD2GL_VTX_EXTRA + 6u * nr++ : given + c->first);
			}
			resolve(&o, &t);
			if (o.n > o.max) return HD2GL_PM4_ROOM;
		}
		before += in;
	}
	*used = o.n;
	return 0;
}

uint32_t hd2gl_pm4_init(uint32_t *cmd, uint32_t max)
{
	static const uint32_t zero[4] = { 0, 0, 0, 0 }, ones[5] = { 1, ONE, ONE, ONE, ONE }, blend[4] = { 0, 0, 0, 0xff };
	struct out o;
	o.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = o.trial = 0;
	pkt0(&o, R_RB_BC_CONTROL, 0x1c004046);
	ctx(&o, C_VIZ_QUERY, 0x20); ctx(&o, C_VERTEX_REUSE, 2); ctx(&o, C_OUT_DEALLOC, 2);
	pkt0(&o, R_TP0_CHICKEN, 2);
	pkt3(&o, OP_INVALIDATE, 1); put(&o, 0x7fff);
	ctx(&o, C_VS_CONST, 0x00100020); ctx(&o, C_PS_CONST, 0x000e0120);
	ctx(&o, C_INDX_OFFSET, 0); ctx(&o, C_INTERPOLATOR, 0xffffffff); ctx(&o, C_CONTEXT_MISC, 6);
	ctx(&o, C_AA_CONFIG, 0); ctx(&o, C_LINE_CNTL, 0); ctx(&o, C_WINDOW_OFFSET, 0);
	ctx(&o, C_SAMPLE_POS, 0x88888888); ctx(&o, C_COLOR_DEST_MASK, 0xffffffff);
	ctx_run(&o, C_WRAPPING, zero, 2);
	pkt3(&o, OP_DRAW_INIT_FLAGS, 1); put(&o, 0);
	pkt3(&o, OP_WAIT_REG_EQ, 4); put(&o, R_RBBM_STATUS); put(&o, 0); put(&o, 0x5f601000); put(&o, 1);
	pkt0(&o, R_SQ_INST_STORE, 0x180);
	pkt3(&o, OP_INVALIDATE, 1); put(&o, 0x300);
	pkt3(&o, OP_SHADER_BASES, 1); put(&o, 0x80000180);
	ctx_run(&o, C_BLEND_RED, blend, 4);
	ctx(&o, C_COLOR_MASK, 0xf); ctx(&o, C_VTE_CNTL, 0x43f);
	ctx_run(&o, C_VTX_CNTL, ones, 5);
	ctx(&o, C_DEPTHCONTROL, 0); ctx(&o, C_CLIP_CNTL, 0); ctx(&o, C_SC_MODE, 0x80240); ctx(&o, C_AA_MASK, 0xffff); ctx(&o, C_MODECONTROL, 4);
	idle(&o);
	return o.n > o.max ? 0 : o.n;
}

uint32_t hd2gl_pm4_fence(uint32_t *cmd, uint32_t max, uint32_t va, uint32_t value)
{
	struct out o;
	o.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = o.trial = 0;
	pkt3(&o, OP_EVENT_WRITE, 3); put(&o, CACHE_FLUSH_TS); put(&o, va); put(&o, value);
	idle(&o);
	return o.n > o.max ? 0 : o.n;
}
