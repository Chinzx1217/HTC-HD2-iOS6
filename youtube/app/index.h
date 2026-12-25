/* index: where the pictures and the sound of a long MP4 film are, without loading its whole table of contents first (19 KB for each minute of film).
 * Only the plain form that the servers send is taken: one picture and one sound track, whole head at the front, no table that has to be read from its beginning.
 * Own code, no other library; tests/index_test.c compares it with FFmpeg sample by sample. */
#ifndef INDEX_H
#define INDEX_H
#include <stdint.h>

typedef struct mp4_index mp4_index;
typedef struct { int64_t at, time; int bytes, key; } mp4_sample;              /* TIME of decoding in the track's own units; it is that of showing too, if index_order does not say otherwise */

/* Gives N bytes of the head at AT: 1, or 0 if they cannot be had. TO == NULL: they will be wanted soon, returns at once.
 * TO == NULL and N == 0: the film itself begins at AT, loading may go on there. */
typedef int (*index_part)(void *ctx, int64_t at, uint8_t *to, int n);

/* NULL: too short to be worth it, or unusual in any way: read the file as a whole. Track 0 = pictures, 1 = sound; each has its own CTX and may have its own thread. */
mp4_index *index_open(index_part part, void *pictures, void *sound, int64_t size);
void index_close(mp4_index *x);
const uint8_t *index_head(mp4_index *x, int *bytes);                          /* a small head with all but the long tables, for the decoder's settings */
int index_sample(mp4_index *x, int track, int64_t n, mp4_sample *s);          /* 1; 0 = after the last one; -1 = not to be had now; -2 = the table is not in order */
/* Pictures are not always stored in the order in which they are shown. The table that says so (ctts) can only be read from its beginning, so the order is taken from the H.264 picture
 * itself: *SHOWN = its time. DATA = sample N; from a key picture on, one after the other. 0: not as expected. */
int index_order(mp4_index *x, const uint8_t *data, int bytes, int64_t n, int64_t *shown);
int index_reorders(mp4_index *x);
int64_t index_find(mp4_index *x, int track, int64_t time);                    /* the sample at TIME; pictures: the key picture before it */
#endif
