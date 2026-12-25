/* tube: a small film player core for the HD2 (no hardware decoder there). FFmpeg reads and decodes, this keeps picture and
 * sound together, drops work when the processor is late, and turns pictures into BGRA for the 320x480 canvas.
 * Portable C with pthreads: tests/host_test.c runs the same file on the PC. */
#ifndef TUBE_H
#define TUBE_H
#include <stdint.h>

typedef struct tube tube;

/* where the bytes come from; read blocks, gives the bytes read, 0 at the end, < 0 on error or after stop */
typedef struct {
	int (*read)(void *ctx, int64_t at, uint8_t *to, int bytes);
	void (*stop)(void *ctx);                        /* lets a waiting read return now; may be NULL */
	void (*release)(void *ctx);                     /* the player will not read any more; may be NULL */
	int64_t size;                                   /* 0 = not known */
	void *ctx;
	int (*enough)(void *ctx);                       /* 1 = enough in hand to play on; NULL = always. Must not call the player */
	int (*part)(void *ctx, int64_t at, uint8_t *to, int bytes);              /* a small piece of the file's head apart from READ, as in index.h; may be NULL */
} tube_source;

typedef struct {                                    /* one picture for the canvas */
	uint8_t *pixels;                                /* BGRA, alpha 255 */
	int width, height, row;                         /* as stored: already turned */
	int side;                                       /* the way it is turned */
	double at;                                      /* seconds */
	int slot;
} tube_picture;

typedef struct {
	int source_w, source_h, turned;
	int decoded, shown, late, skipped;              /* pictures; late = decoded but not drawn, skipped = not even decoded */
	int queue, level;                               /* pictures ready; 0..4 how much is left out at the moment */
	double decode_ms, draw_ms;                      /* average per picture, thread time where the system has it */
	double behind;                                  /* seconds the newest decoded picture was late */
	int holding;                                    /* 1 = waits for data, the clock stands still */
	int stops;                                      /* how often a running film had to wait */
	int sound_error, picture_error;
	int dsp, dsp_error;                             /* 1 the DSP decodes, 0 FFmpeg from the start, -1 FFmpeg after the DSP failed: dsp_error says why */
	int part, odd;                                  /* its table of contents is read piece by piece; and is not in order: open it again after tube_whole = 1 */
} tube_stats;
extern volatile int tube_whole;                     /* 1: the next film is opened with its whole table of contents */

enum { TUBE_CANVAS_W = 320, TUBE_CANVAS_H = 480 };

/* Opens both (the same file may be given twice, with two sources) and starts to fill. Blocks. NULL: *why says it.
 * SIDE: how iOS has turned the screen: 0 upright, 1 a quarter to the right (keys on the right), -1 to the left. The pictures are laid out for the panel.
 * Takes over both sources, also when it fails. sound.read == NULL: a film without sound. */
tube *tube_open(tube_source picture, tube_source sound, double start, int side, const char **why);
void tube_close(tube *t);                           /* pictures still held stay valid until they are given back */

double tube_length(tube *t);                        /* seconds, 0 = not known */
int tube_has_amr(void);                             /* the sound of the smallest films */
int tube_rate(tube *t);                             /* of the sound: stereo, 16 bit */
void tube_seek(tube *t, double to);                 /* afterwards the caller empties his sound queue and begins again at played = 0 */
int tube_ready(tube *t);                            /* enough there to begin */
int tube_ended(tube *t);

/* Always fills FRAMES stereo frames, with silence if there is nothing or the picture has to wait. */
void tube_sound(tube *t, int16_t *pcm, int frames);
/* PLAYED = frames that have been heard since the start or the last seek. Gives the film's time. */
double tube_clock(tube *t, int64_t played);

/* The newest picture for the time NOW, if it is another one than last time (1), else 0. Give each one back. */
int tube_take(tube *t, double now, tube_picture *p);
void tube_give(tube *t, int slot);
void tube_turn(tube *t, int side);                  /* SIDE as in tube_open; the pictures that are ready already keep theirs */
void tube_look(tube *t, tube_stats *s);

/* One picture from near the beginning, not turned, inside W x H, tightly packed BGRA; PX has room for W x H, W a multiple of 4. No threads. Takes over the source.
 * 0: no picture, but what is known about the film may still be in INFO. */
typedef struct { int source_w, source_h, w, h; double length; } tube_info;
int tube_still(tube_source s, int w, int h, uint8_t *px, tube_info *info);

/* parts that the PC test calls alone */
typedef struct { int w, h, turned; } tube_shape;
tube_shape tube_fit(int w, int h, double pixel_aspect, int side);
#endif
