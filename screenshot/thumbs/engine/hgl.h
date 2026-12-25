/* The GL engine's own interface. hgl_core.c, hgl_shader.c and hgl_soft.c are plain C and run on the PC as well. */
#ifndef HGL_H
#define HGL_H
#include <stddef.h>
#include "../include/hd2gl_abi.h"
#include "../kernel/hd2gl_check.h"

typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean, GLubyte;
typedef float GLfloat;

#define HGL_SLOTS 914                   /* entries of the table in an EAGLContext */

struct hgl_image {                      /* the pixels of a texture or a render target */
	int refs;
	uint32_t kind, id, format, w, h, stride, offset, bytes;    /* offset: of the first pixel from base; bytes: all from base on */
	uint8_t *base;
	void *owner;                        /* the backend's own: IOSurfaceRef, kernel buffer */
	void (*release)(struct hgl_image *);
};

/* Who draws. submit gets a list and the images its surface table names, in the same order. 0 = drawn, and finished;
   HGL_NOT_THIS_ONE = this list is not for me and nothing of it was drawn; anything else = failed */
#define HGL_NOT_THIS_ONE 1
struct hgl_backend {
	const char *name;
	int (*submit)(const void *list, uint32_t bytes, struct hgl_image *const *images);
	struct hgl_image *(*image)(uint32_t format, uint32_t w, uint32_t h);    /* memory for a texture; refs = 1 */
	void (*settle)(struct hgl_image *const *images, unsigned n);            /* may be 0; before a list with these: base and id may change */
};
extern const struct hgl_backend hgl_soft;                                   /* the CPU: reference and way out */
int hgl_soft_submit(const void *list, uint32_t bytes, struct hgl_image *const *images);
struct hgl_image *hgl_soft_image(uint32_t format, uint32_t w, uint32_t h);
void hgl_gpu_report(unsigned kind, unsigned a, unsigned b);
int hgl_gpu_log(const char *text, unsigned bytes);                            /* a line for the serial console; 0 = the kernel has it */
const struct hgl_backend *hgl_gpu_open(void);                               /* the kernel's driver; 0 = not there */
void hgl_image_release(struct hgl_image *);
uint32_t hgl_format(GLenum format, GLenum type);     /* HD2GL_..., 0 = not one we can read */

/* A drawing that is not in the list's language (hd2gl_abi.h), above all those that read the picture underneath: the CPU draws it alone,
   between two lists. The numbers of functions and blend functions are QuartzCore's own (tables 0x396c1cac and 0x396c1c20 in 10B500) */
#define HGL_TEXTURES 7                  /* the shader has t0..t3 and s0..s2 side by side: s# read straight from a texture is t[HGL_STRAIGHT + #] */
#define HGL_STRAIGHT 4
enum { HGL_NO_BLEND = 0x23 };
enum { HGL_F_LANCZOS = 0x1e, HGL_F_GRADIENT = 0x23, HGL_F_RADIAL_GRADIENT = 0x24, HGL_F_THRESHOLD = 0x25 };
enum { HGL_UV = 0, HGL_RADIAL, HGL_ENV_MAP };
enum { HGL_YCBCR = 100, HGL_ONE_COLOR };                                    /* ways of making s# besides the HD2GL_ swizzles */
enum { HGL_D_NONE = 0, HGL_D_TARGET, HGL_D_TEXTURE };
struct hgl_special {
	uint8_t on, function, blend, least;             /* least: R.rgb = min(R.rgb, R.a) at the end of the blend function */
	uint8_t light, light_least;                     /* the blend function inside of blendLight */
	uint8_t dest, dest_unit, over;                  /* where d0 comes from; over: s2 = blend(s1, d0), s1 = d0 before the function */
	uint8_t coord[HD2GL_UNITS], scaled[HD2GL_UNITS];        /* per image; scaled: texcoord#_1 has chroma_matrix# */
	struct { uint8_t used, unit, image, sub; } t[HGL_TEXTURES];
	struct { uint8_t used, how, a, b, matrix; } s[HD2GL_UNITS];             /* from t[a] (and t[b]) */
};
struct hgl_values {                     /* the uniforms of such a drawing */
	float texmat[HD2GL_UNITS][4], arg[4], colors[5][4];
	float blend_color[4], texmatD[4], ycbcr[3][12], chroma[3][4], axis[4], minmax[4], bgcolor[4], map[4], threshold[4];
	float c_specular[4], light_H[4], mat_m[4], i_specular[4], mat_n[4], c_modulation[4];
};
struct hgl_special_vertex { struct hd2gl_vertex v; float normal[3]; };
/* One triangle. c: box and blending; texture and how (filter, wrap) per t[#], the last one for d0; opaque: bit # = no alpha in it.
   Returns the number of pixels */
unsigned hgl_soft_special(const struct hd2gl_command *c, struct hgl_image *target, struct hgl_image *const *texture, const struct hd2gl_unit *how, unsigned opaque,
                          const struct hgl_special_vertex *v, const struct hgl_special *sp, const struct hgl_values *val);

/* What a pair of shader texts of QuartzCore means */
struct hgl_shader_info {
	int program;                        /* HD2GL_P_..., -1 = not one of the list's */
	struct hgl_special special;         /* .on: the CPU can draw it; program is -1 then */
	uint8_t swizzle[HD2GL_UNITS];
	int8_t tap[8][2];                   /* TAPS: +-(number of the offset + 1) or 0, component of the weight */
	char why[224];
};
void hgl_recognise(const char *vertex, const char *fragment, struct hgl_shader_info *out);
int hgl_has_word(const char *text, const char *word);

typedef struct hgl_share hgl_share;
typedef struct hgl_context hgl_context;
hgl_share *hgl_share_create(void);
void hgl_share_destroy(hgl_share *);
hgl_context *hgl_create(hgl_share *, const struct hgl_backend *);
void hgl_destroy(hgl_context *);
void hgl_fill_table(void **table);      /* HGL_SLOTS entries; the rest go to hgl_missing(slot) */
int hgl_bind_image(hgl_context *, GLenum target, struct hgl_image *);       /* takes over one reference */
int hgl_flush(hgl_context *);           /* draws everything collected so far; 0 = good */
struct hgl_stats { unsigned draws, clears, flushes, vertices, skipped, failed, unknown_programs, missing, special, special_pixels; };
extern struct hgl_stats hgl_stats;

extern unsigned hgl_surface_limit;       /* surfaces per list: what the kernel takes */

/* hgl_cost.c: what a frame costs. T: times in us; N: how many */
enum { HGL_T_ALL = 0, HGL_T_KERNEL, HGL_T_COPY, HGL_T_CPU, HGL_T_PARTS };
enum { HGL_N_LISTS = 0, HGL_N_TARGETS, HGL_N_DRAWS, HGL_N_SURFACES, HGL_N_KPIXELS, HGL_N_CPU, HGL_N_UPLOAD, HGL_N_COPIED, HGL_N_COUNTS };
uint64_t hgl_now(void);
void hgl_cost_time(int what, uint64_t since);
void hgl_cost_count(int what, uint32_t n);
void hgl_cost_begin(void);              /* something is drawn */
void hgl_cost_list(const struct hd2gl_list *, const struct hd2gl_command *);
void hgl_cost_frame(void);              /* a frame is complete */
extern int (*hgl_cost_line)(const char *text, unsigned bytes);      /* where the line goes; 0 = hgl_log */

/* hgl_watch.c: the first lists are drawn by the CPU too and compared; what is found goes to the kernel's switch */
int hgl_watched_submit(const struct hgl_backend *, const void *list, uint32_t bytes, struct hgl_image *const *images);
void hgl_watch_reset(void);
enum { HGL_REPORT_GOOD = 1, HGL_REPORT_WRONG, HGL_REPORT_UNKNOWN, HGL_REPORT_FAILED };
extern void hgl_report(unsigned kind, unsigned a, unsigned b);      /* platform */
enum { HGL_BREAK_NOTHING = 0, HGL_BREAK_CRASH, HGL_BREAK_STUCK, HGL_BREAK_BLACK, HGL_BREAK_WRONG };
extern int hgl_break;                           /* tests of the way back */

extern void *hgl_missing(unsigned slot);        /* platform: a function that notes its slot and returns 0 */
extern void hgl_log(const char *fmt, ...);      /* platform */

/* hgl_guard.c: after a crash with GL the next start goes back to the software renderer by itself */
int hgl_guard_begin(const char *path);          /* 1 = GL may be offered; the try is noted on the card */
void hgl_guard_frame(void);                     /* one more good frame; after enough of them the note is removed */
#define HGL_GUARD_FRAMES 600
#define HGL_GUARD_TRIES 1
#endif
