/*
 * The programs for the Adreno 200, written by hand and put together here field by field. No compiler and no generator.
 *
 * Where the fields sit in an instruction, and what goes into the ones nobody has explained, is taken from Mesa's freedreno driver
 * (src/gallium/drivers/freedreno/a2xx, MIT): Copyright (C) 2012-2018 Rob Clark, Copyright (C) 2018 Jonathan Marek. See NOTICE.
 *
 * Colours are in the order of the target's bytes, not r g b a: for a BGRA target the vertex colour, the texels and the grey weights
 * arrive with r and b exchanged. All expressions treat r, g and b alike, so the programs need not know.
 *
 * Pixel program: R0 = colour, R1 = uv0 uv1 or the second colour, R2 = uv2, R3.. = s0 s1 s2, R6 R7 = scratch, or R3..R10 = taps, R11 = sum;
 * C0..C7 = the arguments, C8 = (0, 1, 0.00001, 0), C9 = grey weights. Scalar operations and their operand: instr-a2xx.h of freedreno.
 */
#include "hd2gl_pm4.h"

enum { ADDv = 0, MULv = 1, MAXv = 2, MINv = 3, MULADDv = 11, DOT3v = 16, RECIP_IEEE = 19, RETAIN_PREV = 50 };
enum { CF_NOP = 0, CF_EXEC = 1, CF_EXEC_END = 2, CF_ALLOC = 12 };
enum { TO_POSITION = 1, TO_PARAMETER = 2 };             /* a pixel program's colour counts as parameter */
enum { XYZW = 0x00, XXXX = 0x6c, YYYY = 0xb1, ZZZZ = 0xc6, WWWW = 0x1b };     /* two bits per component, relative to its own place */
enum { S0 = 3, S1 = 4, S2 = 5, T = 6, U = 7, SUM = 11, FIXED = HD2GL_FIXED_CONSTANT, GREY = FIXED + 1 };

/* an operand: register or constant, which components, negated */
#define R(n, s)  (0x10000u | (n) | (uint32_t) (s) << 8)
#define C(n, s)  ((n) | (uint32_t) (s) << 8)
#define NEG(o)   ((o) | 0x20000u)
#define NONE     0u

struct cf { uint32_t low, high; };                      /* 48 bits */
struct draft { struct cf cf[12]; uint32_t cfs, ins[24][3], count, top, fetches; };      /* fetches: one bit per instruction */

static void use(struct draft *d, uint32_t reg) { if (reg > d->top) d->top = reg; }

static void alu(struct draft *d, uint32_t opcode, uint32_t dest, uint32_t exported, uint32_t mask, uint32_t a, uint32_t b, uint32_t c)
{
	uint32_t *w = d->ins[d->count++];
	w[0] = dest | exported << 15 | mask << 16 | exported << 24 /* clamp to 0..1 */ | (uint32_t) RETAIN_PREV << 26;
	w[1] = (c >> 8 & 0xff) | (b >> 8 & 0xff) << 8 | (a >> 8 & 0xff) << 16 | (c >> 17 & 1) << 24 | (b >> 17 & 1) << 25 | (a >> 17 & 1) << 26;
	w[2] = (c & 0xff) | (b & 0xff) << 8 | (a & 0xff) << 16 | opcode << 24 | (c >> 16 & 1) << 29 | (b >> 16 & 1) << 30 | (a >> 16 & 1) << 31;
	if (!exported) use(d, dest);
	if (a >> 16 & 1) use(d, a & 0xff);
	if (b >> 16 & 1) use(d, b & 0xff);
	if (c >> 16 & 1) use(d, c & 0xff);
}

/* R<dest>.w = 1 / operand; the operand has one component in all four places */
static void reciprocal(struct draft *d, uint32_t dest, uint32_t operand)
{
	uint32_t *w = d->ins[d->count];
	alu(d, MAXv, dest, 0, 0, operand, operand, operand);
	w[0] = dest << 8 | 8u << 20 | (uint32_t) RECIP_IEEE << 26;
}

/* R<dest> = texture <unit> at R<from>.xy, or .zw if high; every way of filtering comes from the texture's constant */
static void sample(struct draft *d, uint32_t dest, uint32_t unit, uint32_t from, uint32_t high)
{
	uint32_t *w;
	d->fetches |= 1u << d->count;
	w = d->ins[d->count++];
	w[0] = 1u | from << 5 | dest << 12 | unit << 20 | (high ? 2u | 3u << 2 | 2u << 4 : 0u | 1u << 2 | 2u << 4) << 26;
	w[1] = 0x688u | 3u << 12 | 3u << 14 | 3u << 16 | 7u << 18 | 7u << 21 | 3u << 24 | 3u << 26 | 1u << 28;
	w[2] = 2u;                                      /* at the centre of the pixel */
	use(d, dest);
}
/* s<unit> = texture <unit> at uv<unit> */
static void texel(struct draft *d, uint32_t unit) { sample(d, S0 + unit, unit, unit == 2 ? 2 : 1, unit == 1); }

/* R<dest> = the vertex' data at <offset>, through fetch constant 26 */
static void vertex(struct draft *d, uint32_t dest, uint32_t format, uint32_t swizzle, uint32_t offset, uint32_t plain)
{
	uint32_t *w = d->ins[d->count++], first = d->count == 1;
	w[0] = dest << 12 | 1u << 19 | 26u << 20 | (first ? 3u : 2u) << 27;
	w[1] = swizzle | plain << 13 | format << 16 | (first ? 0u : 1u) << 30;
	w[2] = 48u | offset << 8;
	use(d, dest);
}

static void alloc(struct draft *d, uint32_t what, uint32_t size)
{
	d->cf[d->cfs].low = size;
	d->cf[d->cfs++].high = what << 9 | (uint32_t) CF_ALLOC << 12;
}

/* run the instructions from <first> on; <fetch>: they are fetches; <sync>: wait for what was before */
static void exec(struct draft *d, uint32_t first, uint32_t fetch, uint32_t sync, uint32_t last)
{
	uint32_t i, n = d->count - first, serialize = sync ? 2u : 0u;
	for (i = 0; i < n; i++) serialize |= fetch << i * 2;
	d->cf[d->cfs].low = first | n << 12 | serialize << 16;
	d->cf[d->cfs++].high = (uint32_t) (last ? CF_EXEC_END : CF_EXEC) << 12;
}

/* the same for a mixture of both kinds: six at a time; whoever follows the other kind waits for it */
static void execs(struct draft *d, uint32_t first)
{
	uint32_t i, n, serialize;
	for (; first < d->count; first += n) {
		n = d->count - first < 6 ? d->count - first : 6;
		for (i = serialize = 0; i < n; i++) {
			uint32_t at = first + i, fetch = d->fetches >> at & 1;
			serialize |= (fetch | (!at || (d->fetches >> (at - 1) & 1) != fetch ? 2u : 0u)) << i * 2;
		}
		d->cf[d->cfs].low = first | n << 12 | serialize << 16;
		d->cf[d->cfs++].high = (uint32_t) CF_EXEC << 12;
	}
}

static void finish(struct draft *d, struct hd2gl_code *o)
{
	uint32_t i, k, n = 0, head;
	if (d->cfs & 1) { d->cf[d->cfs].low = 0; d->cf[d->cfs++].high = (uint32_t) CF_NOP << 12; }
	head = d->cfs / 2;
	for (i = 0; i < d->cfs; i++) if ((d->cf[i].high >> 12) == CF_EXEC || (d->cf[i].high >> 12) == CF_EXEC_END) d->cf[i].low += head;
	for (i = 0; i < d->cfs; i += 2) {
		o->word[n++] = d->cf[i].low;
		o->word[n++] = d->cf[i].high | d->cf[i + 1].low << 16;
		o->word[n++] = d->cf[i + 1].low >> 16 | d->cf[i + 1].high << 16;
	}
	for (i = 0; i < d->count; i++) for (k = 0; k < 3; k++) o->word[n++] = d->ins[i][k];
	o->words = n;
	o->registers = d->top;
}

void hd2gl_vertex_code(struct hd2gl_code *o, int bgra, int second)
{
	struct draft d;
	uint32_t at;
	d.cfs = d.count = d.top = d.fetches = 0;
	vertex(&d, 1, 38, 0x708, 0, 1);                  /* x y 0 w: nothing is cut off by depth, there is no depth buffer */
	if (second) vertex(&d, 2, 6, bgra ? 0x60a : 0x688, 44, 0);
	else vertex(&d, 2, 38, 0x688, 16, 1);            /* uv0 uv1 */
	vertex(&d, 3, 37, 0xb08, 32, 1);                 /* uv2 0 1 */
	vertex(&d, 4, 6, bgra ? 0x60a : 0x688, 40, 0);   /* colour, bytes to 0..1 */
	exec(&d, 0, 1, 1, 0);
	at = d.count;
	alloc(&d, TO_POSITION, 0);
	alu(&d, MAXv, 62, 1, 15, R(1, XYZW), R(1, XYZW), NONE);
	d.ins[at][0] &= ~(1u << 24);                     /* a position is not clamped */
	exec(&d, at, 0, 1, 0);
	at = d.count;
	alloc(&d, TO_PARAMETER, 2);                      /* three of them */
	alu(&d, MAXv, 0, 1, 15, R(4, XYZW), R(4, XYZW), NONE);
	alu(&d, MAXv, 1, 1, 15, R(2, XYZW), R(2, XYZW), NONE);
	alu(&d, MAXv, 2, 1, 15, R(3, XYZW), R(3, XYZW), NONE);
	d.ins[at + 1][0] &= ~(1u << 24);                 /* nor are places in a texture */
	d.ins[at + 2][0] &= ~(1u << 24);
	exec(&d, at, 0, 0, 1);
	finish(&d, o);
}

int hd2gl_pixel_code(struct hd2gl_code *o, uint32_t program)
{
	static const uint8_t units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS;
	const uint32_t c = R(0, XYZW), s0 = R(S0, XYZW), s1 = R(S1, XYZW), s2 = R(S2, XYZW), t = R(T, XYZW), u = R(U, XYZW), arg = C(0, XXXX);
	static const uint8_t arguments[HD2GL_PROGRAMS] = HD2GL_PROGRAM_ARGUMENTS;
	struct draft d;
	uint32_t i, at, sync = 1, opcode = MAXv, a = t, b = t, e = NONE;       /* the last instruction: colour = opcode(a, b, e) */
	if (program >= HD2GL_PROGRAMS || units[program] > HD2GL_UNITS) return -1;
	d.cfs = d.count = d.fetches = 0;
	d.top = 2;                                       /* what the vertex program hands over is always there */
	if (program >= HD2GL_P_TAPS4) {
		/* four at a time: the places, then the texels over them, then the sum. The texture is only read when its place is there */
		uint32_t n = arguments[program];
		for (i = 0; i < n; i++) alu(&d, ADDv, S0 + i, 0, 3, R(1, XYZW), C(i, XYZW), NONE);
		for (i = 0; i < n; i++) sample(&d, S0 + i, 0, S0 + i, 0);
		alu(&d, MULv, SUM, 0, 15, s0, C(0, ZZZZ), NONE);
		for (i = 1; i + 1 < n; i++) alu(&d, MULADDv, SUM, 0, 15, R(S0 + i, XYZW), C(i, ZZZZ), R(SUM, XYZW));
		execs(&d, 0);
		at = d.count;
		alloc(&d, TO_PARAMETER, 0);
		alu(&d, MULADDv, 0, 1, 15, R(S0 + n - 1, XYZW), C(n - 1, ZZZZ), R(SUM, XYZW));
		exec(&d, at, 0, 0, 1);
		finish(&d, o);
		return 0;
	}
	for (i = 0; i < units[program]; i++) texel(&d, i);
	if (d.count) exec(&d, 0, 1, 1, 0);
	at = d.count;
#define MIX(from, to, how) do { alu(&d, ADDv, T, 0, 15, to, NEG(from), NONE); opcode = MULADDv; a = t; b = how; e = from; } while (0)   /* from + (to - from) * how */
	switch (program) {
	case HD2GL_P_COLOR:          a = b = c; break;
	case HD2GL_P_TEX:            a = b = s0; break;
	case HD2GL_P_COLOR_TEX:      opcode = MULv; a = c; b = s0; break;
	case HD2GL_P_MASK:           alu(&d, MULv, T, 0, 15, c, s0, NONE); opcode = MULv; b = R(S1, WWWW); break;
	case HD2GL_P_MASK_INV:       alu(&d, MULv, T, 0, 15, c, s0, NONE); opcode = MULADDv; b = NEG(R(S1, WWWW)); e = t; break;
	case HD2GL_P_MIX_COLOR_A:    MIX(s1, s0, R(0, WWWW)); break;
	case HD2GL_P_MIX_ARG:        MIX(c, s0, arg); break;
	case HD2GL_P_MIX_ARG_A:      alu(&d, MULv, U, 0, 15, c, R(S0, WWWW), NONE); MIX(u, s0, arg); break;
	case HD2GL_P_MIX_TEX:        MIX(s1, s0, R(S2, WWWW)); break;
	case HD2GL_P_COLOR_TEXA:     opcode = MULv; a = c; b = R(S0, WWWW); break;
	case HD2GL_P_COLOR_TEXA_INV: opcode = MULADDv; a = c; b = NEG(R(S0, WWWW)); e = c; break;
	case HD2GL_P_SCALE_ALPHA:
		alu(&d, MULv, T, 0, 15, R(S0, WWWW), arg, NONE);
		alu(&d, MULv, U, 0, 15, c, t, NONE);
		alu(&d, MAXv, T, 0, 15, u, C(FIXED, XXXX), NONE);
		opcode = MINv; a = t; b = R(U, WWWW); break;
	case HD2GL_P_COLOR_COLORA:   opcode = MULv; a = c; b = R(1, WWWW); break;
	case HD2GL_P_MIX_MASK:       MIX(s1, s2, R(S0, WWWW)); break;
	case HD2GL_P_ADD_COLOR:      alu(&d, MULADDv, S0, 0, 7, c, R(S0, WWWW), s0); a = b = s0; break;          /* its w stays */
	case HD2GL_P_SUB_COLOR:      alu(&d, MULADDv, S0, 0, 7, NEG(c), R(S0, WWWW), s0); a = b = s0; break;
	case HD2GL_P_LUMINANCE:      alu(&d, DOT3v, S0, 0, 7, s0, C(GREY, XYZW), NONE); a = b = s0; break;
	case HD2GL_P_MONOCHROME:
		alu(&d, DOT3v, T, 0, 15, s0, C(GREY, XYZW), NONE);
		alu(&d, MULADDv, T, 0, 7, R(S0, WWWW), arg, t);
		alu(&d, MAXv, T, 0, 8, s0, s0, NONE);
		alu(&d, MULv, U, 0, 15, t, c, NONE);
		MIX(s0, u, C(0, YYYY)); break;
	case HD2GL_P_MATRIX3:                            /* its w stays */
	case HD2GL_P_MATRIX34:
		alu(&d, MULv, T, 0, 7, R(S0, XXXX), C(0, XYZW), NONE);
		alu(&d, MULADDv, T, 0, 7, R(S0, YYYY), C(1, XYZW), t);
		alu(&d, MULADDv, program == HD2GL_P_MATRIX3 ? S0 : T, 0, 7, R(S0, ZZZZ), C(2, XYZW), t);
		if (program == HD2GL_P_MATRIX34) alu(&d, MULADDv, S0, 0, 7, R(S0, WWWW), C(3, XYZW), t);
		a = b = s0; break;
	case HD2GL_P_MATRIX4:
		alu(&d, MAXv, T, 0, 15, R(S0, WWWW), C(FIXED, ZZZZ), NONE);
		reciprocal(&d, U, R(T, WWWW));
		alu(&d, MULv, S0, 0, 7, s0, R(U, WWWW), NONE);
		alu(&d, MULADDv, T, 0, 15, R(S0, XXXX), C(0, XYZW), C(4, XYZW));
		alu(&d, MULADDv, T, 0, 15, R(S0, YYYY), C(1, XYZW), t);
		alu(&d, MULADDv, T, 0, 15, R(S0, ZZZZ), C(2, XYZW), t);
		alu(&d, MULADDv, T, 0, 15, R(S0, WWWW), C(3, XYZW), t);
		alu(&d, MULv, T, 0, 7, t, R(T, WWWW), NONE);
		a = b = t; break;
	default: return -1;
	}
#undef MIX
	if (d.count > at) { if (d.count - at <= 6) exec(&d, at, 0, 1, 0); else execs(&d, at); at = d.count; sync = 0; }
	alloc(&d, TO_PARAMETER, 0);
	alu(&d, opcode, 0, 1, 15, a, b, e);
	exec(&d, at, 0, sync, 1);
	finish(&d, o);
	return 0;
}
