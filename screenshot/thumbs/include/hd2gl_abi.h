/*
 * hd2gl: what the GL engine (user space) hands to whoever draws (the kernel's GPU driver, or the software path).
 *
 * The list says WHAT to draw, never HOW: there are no GPU commands, no shader code and no addresses in it. Surfaces are named
 * by id, programs by number. The kernel copies the list, checks it (kernel/hd2gl_check.c) and only then writes GPU commands
 * itself. The software path runs the same check, so both see the same lists.
 *
 * No floating point is needed to check a list: the kernel only looks at the bits.
 */
#ifndef HD2GL_ABI_H
#define HD2GL_ABI_H
#include <stdint.h>

#define HD2GL_MAGIC        0x324c4748u     /* "HGL2" */
#define HD2GL_VERSION      2u
#define HD2GL_MAX_BYTES    (1024u * 1024u)
#define HD2GL_MAX_SURFACES 128u           /* the engine asks how many (HD2GL_CALL_INFO); older kernels take 64 */
#define HD2GL_MAX_COMMANDS 1024u
#define HD2GL_MAX_VERTICES 16380u
#define HD2GL_MAX_ARGUMENTS 2048u          /* of four floats each */
#define HD2GL_MAX_SIZE     2048u           /* pixels, either way */
#define HD2GL_UNITS        3u

enum { HD2GL_IOSURFACE = 1, HD2GL_BUFFER = 2 };                 /* kind: IOSurface id, or a buffer made by the driver */
enum { HD2GL_BGRA8 = 1, HD2GL_RGBA8, HD2GL_RGB565, HD2GL_ARGB1555, HD2GL_A8, HD2GL_L8, HD2GL_LA8, HD2GL_FORMATS };
enum { HD2GL_CLEAR = 1, HD2GL_DRAW = 2 };
/* what the fragment shader makes of a texel before it calls it s0..s2 */
enum { HD2GL_TEXEL = 0, HD2GL_OPAQUE, HD2GL_YXWZ, HD2GL_YXW1, HD2GL_ZYXW, HD2GL_ZYX1, HD2GL_ONLY_A, HD2GL_ZERO4, HD2GL_RRRR, HD2GL_AAAA, HD2GL_SWIZZLES };
enum { HD2GL_NEAREST = 0, HD2GL_LINEAR = 1 };
enum { HD2GL_CLAMP = 0, HD2GL_REPEAT = 1, HD2GL_MIRROR = 2 };
enum { HD2GL_F_ZERO = 0, HD2GL_F_ONE, HD2GL_F_SRC, HD2GL_F_1_SRC, HD2GL_F_DST, HD2GL_F_1_DST, HD2GL_F_SRCA, HD2GL_F_1_SRCA, HD2GL_F_DSTA, HD2GL_F_1_DSTA, HD2GL_FACTORS };
enum { HD2GL_E_ADD = 0, HD2GL_E_SUB, HD2GL_E_REVSUB, HD2GL_E_MIN, HD2GL_E_MAX, HD2GL_EQUATIONS };

/* Programs = the place of the expression in QuartzCore's table (0x396c1cac in 10B500). c = colour, d = second colour, a = argument 0,
   m = arguments as columns of a matrix. TAPS: the sum over all arguments of a.z * texture 0 at uv + a.xy */
enum {
	HD2GL_P_COLOR = 0,           /* c */
	HD2GL_P_TEX = 1,             /* s0 */
	HD2GL_P_COLOR_TEX = 2,       /* c * s0 */
	HD2GL_P_MASK = 3,            /* c * s0 * s1.a */
	HD2GL_P_MASK_INV = 4,        /* c * s0 * (1 - s1.a) */
	HD2GL_P_MIX_COLOR_A = 5,     /* mix(s1, s0, c.a) */
	HD2GL_P_MIX_ARG = 6,         /* mix(c, s0, a.x) */
	HD2GL_P_MIX_ARG_A = 7,       /* mix(c * s0.a, s0, a.x) */
	HD2GL_P_MIX_TEX = 8,         /* mix(s1, s0, s2.a) */
	HD2GL_P_COLOR_TEXA = 9,      /* c * s0.a */
	HD2GL_P_COLOR_TEXA_INV = 10, /* c * (1 - s0.a) */
	HD2GL_P_SCALE_ALPHA = 11,    /* scaleAlpha(s0, c, a.x) */
	HD2GL_P_COLOR_COLORA = 12,   /* c * d.a: edges of shapes */
	HD2GL_P_MIX_MASK = 13,       /* mix(s1, s2, s0.a) */
	HD2GL_P_ADD_COLOR = 19,      /* s0.rgb + c.rgb * s0.a, s0.a */
	HD2GL_P_SUB_COLOR = 20,      /* s0.rgb - c.rgb * s0.a, s0.a */
	HD2GL_P_MONOCHROME = 21,     /* mix(s0, vec4(grey + a.x * s0.a, s0.a) * c, a.y) */
	HD2GL_P_LUMINANCE = 22,      /* grey, s0.a */
	HD2GL_P_MATRIX3 = 23,        /* m * s0.rgb, s0.a */
	HD2GL_P_MATRIX34 = 24,       /* m * s0, s0.a */
	HD2GL_P_MATRIX4 = 25,        /* m * (s0.rgb / s0.a, s0.a) + a4, then rgb * a */
	HD2GL_P_TAPS4 = 28, HD2GL_P_TAPS6 = 29, HD2GL_P_TAPS7 = 31, HD2GL_P_TAPS8 = 34,      /* 32 = 28 and 33 = 29 with other places */
	HD2GL_PROGRAMS = 35
};
/* how many textures each one reads; 255 = not offered */
#define HD2GL_PROGRAM_UNITS { 0, 1, 1, 2, 2, 2, 1, 1, 3, 1, 1, 1, 0, 3, 255, 255, 255, 255, 255, 1, 1, 1, 1, 1, 1, 1, 255, 255, 1, 1, 255, 1, 255, 255, 1 }
/* how many arguments of four floats, exactly */
#define HD2GL_PROGRAM_ARGUMENTS { 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 3, 4, 5, 0, 0, 4, 6, 0, 7, 0, 0, 8 }
#define HD2GL_PROGRAM_ARGUMENTS_MAX 8u

struct hd2gl_surface {
	uint32_t kind, id, format;
	uint32_t offset;                        /* of the first pixel in the surface's memory, bytes */
	uint16_t width, height;                 /* pixels */
	uint32_t stride;                        /* bytes */
};                                          /* 24 */

struct hd2gl_vertex {
	float pos[4];                           /* clip space of the whole target: x = y = -1 is its first pixel */
	float uv[HD2GL_UNITS][2];               /* 0..1 over the texture */
	uint8_t color[2][4];                    /* r g b a */
};                                          /* 48 */

struct hd2gl_unit { uint8_t surface, swizzle, filter, wrap; };     /* filter: min | mag << 4; wrap: s | t << 4 */

struct hd2gl_command {
	uint8_t op, target;                     /* target = place in the surface table */
	uint8_t program, blend;                 /* blend: 0 = off */
	uint8_t src, dst, equation, zero;
	uint16_t x, y, w, h;                    /* nothing outside is touched; inside the target */
	uint8_t color[4];                       /* clear */
	struct hd2gl_unit unit[HD2GL_UNITS];
	uint32_t first, count;                  /* vertices; three each make a triangle */
	uint32_t argument, arguments;           /* in the table behind the vertices */
};                                          /* 48 */

struct hd2gl_list {
	uint32_t magic, version, bytes;         /* bytes = everything, this header included */
	uint32_t surfaces, commands, vertices, arguments;      /* the four tables follow in this order, without gaps */
	uint32_t reserved;
};                                          /* 32 */

typedef char hd2gl_sizes[sizeof(struct hd2gl_surface) == 24 && sizeof(struct hd2gl_vertex) == 48 && sizeof(struct hd2gl_command) == 48 &&
                         sizeof(struct hd2gl_list) == 32 ? 1 : -1];
#endif
