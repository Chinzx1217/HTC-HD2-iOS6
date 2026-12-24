/*
 * From a checked list to commands for the Adreno 200. Plain C, integers only; runs in the kernel and in the tests on the PC.
 *
 * Every command, every shader word and every address is made here or by the driver. Of the list only these things reach the GPU:
 * numbers that were compared with a limit, vertex data (copied, read through a fetch constant with the exact range) and at most
 * 32 floats per command that go into the pixel program's constants. They take part in the colour and in where inside of a texture is read;
 * a texture's constant keeps every read inside of the texture.
 */
#ifndef HD2GL_PM4_H
#define HD2GL_PM4_H
#include "hd2gl_check.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ---- GPU addresses. Outside of this window an address is a physical one: nothing but the kernel's own numbers may be used */
#define HD2GL_VA_BASE     0x01000000u
#define HD2GL_VA_REGIONS  0x400u                                    /* times 64 KiB = 64 MiB */
#define HD2GL_VA_RANGE    (HD2GL_VA_BASE | HD2GL_VA_REGIONS)         /* register MH_MMU_VA_RANGE */
#define HD2GL_VA_PAGES    (HD2GL_VA_REGIONS * 16u)
#define HD2GL_PT_BYTES    (HD2GL_VA_PAGES * 4u)                      /* contiguous, 4 KiB aligned */
#define HD2GL_MMU_CONFIG  0x01555551u                                /* on; every client translated inside the window */
#define HD2GL_PTE_WRITE   1u
#define HD2GL_PTE_READ    2u

#define HD2GL_RING_VA     HD2GL_VA_BASE                              /* ring, pointers, fence: the driver's page layout */
#define HD2GL_RING_BYTES  0x8000u
#define HD2GL_CMD_VA      (HD2GL_VA_BASE + 0x00010000u)
#define HD2GL_CMD_BYTES   0x00080000u
#define HD2GL_VTX_VA      (HD2GL_VA_BASE + 0x00100000u)
#define HD2GL_VTX_EXTRA   9u                                         /* our own corners in front: two triangles, one rectangle */
#define HD2GL_VTX_MAX     (HD2GL_VTX_EXTRA + 6u * HD2GL_MAX_COMMANDS + HD2GL_MAX_VERTICES)
#define HD2GL_VTX_BYTES   ((HD2GL_VTX_MAX * 48u + 4095u) & ~4095u)
#define HD2GL_SURFACE_VA  (HD2GL_VA_BASE + 0x00300000u)              /* from here on surfaces, an unmapped page behind each */
#define HD2GL_VA_END      (HD2GL_VA_BASE + (HD2GL_VA_REGIONS << 16))

struct hd2gl_space { uint32_t *pte; uint32_t next; };               /* pte: HD2GL_VA_PAGES entries; next: first free surface address */
void hd2gl_space_reset(struct hd2gl_space *);                        /* takes all surfaces out; the fixed part stays */
/* room for one surface: 0 = no more room. The pages are then given one by one */
uint32_t hd2gl_space_take(struct hd2gl_space *, uint32_t bytes);
int hd2gl_space_page(struct hd2gl_space *, uint32_t va, uint32_t physical, uint32_t access);

/* 0 = the GPU can draw this list; else why not (the engine then draws it on the CPU) */
enum { HD2GL_PM4_TARGET_FORMAT = 100, HD2GL_PM4_BASE, HD2GL_PM4_PITCH, HD2GL_PM4_PROGRAM, HD2GL_PM4_ROOM };
int hd2gl_pm4_can(const struct hd2gl_view *);

/* base[i] = GPU address of surface i's first byte (its offset not yet added). vertex: room for HD2GL_VTX_MAX entries, which the GPU
   sees at vertexAddress (a multiple of 4). The addresses are used as they are: the caller answers for them. */
int hd2gl_pm4_build(const struct hd2gl_view *, const uint32_t *base, uint32_t vertexAddress, struct hd2gl_vertex *vertex, uint32_t *cmd, uint32_t max, uint32_t *used);
/* Trials, all off after every start; the serial command "gpu opt" sets them. A list is built with one value from its beginning to its end */
enum { HD2GL_TRY_FLUSH = 1, HD2GL_TRY_IDLE = 2, HD2GL_TRY_CACHE = 4, HD2GL_TRY_HIDDEN = 8, HD2GL_TRY_TABLE = 16, HD2GL_TRY_ALL = 31 };
extern volatile uint32_t hd2gl_try;
/* registers that never change, once after the ring starts */
uint32_t hd2gl_pm4_init(uint32_t *cmd, uint32_t max);
/* pictures are in memory, then *fence = value */
uint32_t hd2gl_pm4_fence(uint32_t *cmd, uint32_t max, uint32_t va, uint32_t value);

/* ---- hd2gl_program.c: the programs, assembled field by field */
#define HD2GL_CODE_WORDS 96u                                         /* vertex program 33, longest pixel program 81 */
struct hd2gl_code { uint32_t words, registers, word[HD2GL_CODE_WORDS]; };     /* registers: highest one used */
#define HD2GL_FIXED_CONSTANT 8u                                      /* c0..c7: the command's arguments; c8, c9: ours */
void hd2gl_vertex_code(struct hd2gl_code *, int bgra, int second);             /* second: hands over the second colour instead of uv0 uv1 */
int hd2gl_pixel_code(struct hd2gl_code *, uint32_t program);                   /* 0 = there is one */
#ifdef __cplusplus
}
#endif
#endif
