/* hd2vdec: H.264 pictures from the phone's video DSP for a player. Portable C; on the phone it talks to the kernel's IOS6LeoVideoDecoder,
 * tests/chain_test.c puts the same kernel code behind it on the PC. One thread at a time per film. */
#ifndef HD2VDEC_H
#define HD2VDEC_H
#include <stdint.h>

typedef struct hd2vdec hd2vdec;
typedef struct {
	const uint8_t *y, *vu;                          /* only to read, until hd2vdec_give */
	int row, width, height;                         /* the part to show */
	int64_t at;                                     /* the time given with the data */
	int index, damaged;                             /* damaged: blocks the decoder had to guess */
	int matrix;                                     /* of the colours, from the film itself; numbers as in H.264 and FFmpeg, 2 = not said */
} hd2vdec_picture;

enum { HD2_NOTHING = 0, HD2_PICTURE = 1, HD2_END = 2, HD2_FAILED = -1 };
enum { HD2_LATER = 1, HD2_NO = 2 };                 /* why hd2vdec_open gave NULL: the sound has to run first / not for this film */

/* EXTRA: the decoder's data of the MP4 (avcC) or SPS and PPS with start codes. */
hd2vdec *hd2vdec_open(const uint8_t *extra, int bytes, int *why);
/* One picture as it lies in the file. 1 taken, 0 no room (take pictures first), -1 failed. The first one, and the first after a jump, must be a KEY picture. */
int hd2vdec_send(hd2vdec *d, const uint8_t *data, int bytes, int key, int64_t at);
int hd2vdec_next(hd2vdec *d, int ms, hd2vdec_picture *p);
void hd2vdec_give(hd2vdec *d, int index);
int hd2vdec_finish(hd2vdec *d);                     /* no more data; 0 = ok */
int hd2vdec_flush(hd2vdec *d);                      /* a jump; 0 = ok */
int hd2vdec_error(hd2vdec *d);                      /* HD2VDEC_... of the last failure */
void hd2vdec_close(hd2vdec *d);

int hd2vdec_there(void);                            /* 1: this kernel offers the decoder (leo_vdec=1) */

/* what is behind it; the phone's own is built in */
typedef struct {
	void *(*open)(void);
	int (*call)(void *c, int what, const uint64_t *in, int nin, const void *head, int bytes, uint64_t *out, int nout);     /* 0 = done */
	void (*close)(void *c);
} hd2vdec_way;
extern const hd2vdec_way *hd2vdec_the_way;
#endif
