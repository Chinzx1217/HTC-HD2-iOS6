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
	uint8_t curve[1024];
};

void pic_begin(struct pic_state *);
/* small picture, 0xffRRGGBB words, PIC_SMALL_W x PIC_SMALL_H; also measures for the next ones */
void pic_small(struct pic_state *, const uint8_t *raw, uint32_t *out);
/* whole picture, PIC_FULL_W x PIC_FULL_H, with the balance of the last small one */
void pic_full(const struct pic_state *, const uint8_t *raw, uint32_t *out);
/* 1 = lines and gain have new values that should go to the sensor */
int pic_exposure(struct pic_state *);
#endif
