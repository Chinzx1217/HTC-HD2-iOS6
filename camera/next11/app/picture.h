/* From the sensor's raw picture to colours. Plain C, no iOS: the PC test uses the same file. */
#ifndef HD2_PICTURE_H
#define HD2_PICTURE_H
#include <stdint.h>
#include "hd2cam_abi.h"

/* Which colour lies at an even column of an even row, and how the sensor sits in the phone. Both come from the Linux register
 * values or are a guess; the first real photo decides (PLAN.txt, step 6). Only these two lines change then. */
enum { PIC_ORDER = 0 };         /* 0 GR/BG, 1 RG/GB, 2 BG/GR, 3 GB/RG */
enum { PIC_TURN = 1 };          /* 1 = turned right by 90 degrees, 3 = left */

enum { PIC_SMALL_W = HD2CAM_HEIGHT / 2, PIC_SMALL_H = HD2CAM_WIDTH / 2,         /* upright: 240 x 324 */
       PIC_FULL_W = HD2CAM_HEIGHT, PIC_FULL_H = HD2CAM_WIDTH };                 /* upright: 480 x 648 */

struct pic_state {
	uint32_t black;                 /* what darkness reads as */
	uint32_t red, blue;             /* white balance, 1024 = 1x */
	uint32_t mean;                  /* brightness of the last picture without the black part, 0..1023 */
	uint32_t lines, gain;           /* exposure that was asked for last */
	int32_t bg[2], rg[2];           /* blue - green and red - green out of the chip's two colour bytes, 256 = 1 */
	uint8_t curve[1024];
};

void pic_begin(struct pic_state *);
/* small picture, 0xffRRGGBB words, PIC_SMALL_W x PIC_SMALL_H; also measures for the next ones */
void pic_small(struct pic_state *, const uint8_t *raw, uint32_t *out);
/* whole picture, PIC_FULL_W x PIC_FULL_H, with the balance of the last small one */
void pic_full(const struct pic_state *, const uint8_t *raw, uint32_t *out);
/* Pictures that the chip has already converted and scaled: a plane of w x h brightness, then the colour plane. out: upright, h x w points.
 * Measures like pic_small. w and h even, 512 x 384 at most. */
void pic_chip(struct pic_state *, const uint8_t *planes, int w, int h, uint32_t *out);
/* what the two colour bytes mean: the kernel's HD2CAM_PROOF values, or NULL. Returns 0 the expected meaning, 1..3 another known one, 4 measured */
int pic_meaning(struct pic_state *, const int64_t *proof);
/* any raw picture, PIC_MOST_W points wide at most, 6 points in 8 bytes; out: upright, h x w points. same = give it the brightness that the preview had */
enum { PIC_MOST_W = 2592 };
void pic_photo(const struct pic_state *, const uint8_t *raw, int w, int h, int row, int same, uint32_t *out);
/* 1 = lines and gain have new values that should go to the sensor */
int pic_exposure(struct pic_state *);
#endif
