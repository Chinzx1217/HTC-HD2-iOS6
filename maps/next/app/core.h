/* core: the arithmetic of the map, without any iOS. tests/core_test.c runs the same file on the PC.
 * The world is a square 0..1 x 0..1 (web Mercator); at zoom Z it is 256 * 2^Z points wide. Doubles, because a CGFloat has only 24 bits. */
#ifndef CORE_H
#define CORE_H
#include <stdint.h>

#define TILE 256
#define ZOOM_MIN 2.0
#define ZOOM_MAX 19.0

typedef struct { double x, y; } spot;                       /* place in the world, x to the right, y down */
typedef struct { double lat, lon; } degrees;
typedef struct { spot c; double zoom; double w, h; } view;  /* what the screen shows: centre, zoom, size in points */
typedef struct { int z, x0, y0, x1, y1; } cover;            /* tiles x0..x1, y0..y1; x may lie outside of 0..2^z - 1: the world goes round */

spot spot_of(degrees d);
degrees degrees_of(spot s);
double world_size(double zoom);
double metres_per_point(double lat, double zoom);
double metres_between(degrees a, degrees b);

void view_tidy(view *v);                                    /* zoom within its limits, centre so that nothing beyond the poles is seen, x in 0..1 */
void view_point(const view *v, spot s, double *x, double *y);   /* the copy of the place that is nearest to the centre */
spot view_spot(const view *v, double x, double y);
void view_hold(view *v, spot s, double x, double y);        /* move the centre so that S lies at (x, y) */
void view_fit(view *v, spot lo, spot hi, double border, double most);     /* centre and zoom, so that the box is seen with BORDER points around it */
cover view_cover(const view *v, int z, int more);           /* MORE tiles around */
int level_of(double zoom);                                  /* the tiles that are shown at this zoom */
int tile_wrap(int x, int z);
uint64_t tile_key(int z, int x, int y);
void tile_of_key(uint64_t key, int *z, int *x, int *y);

/* Google's polyline text, five places. Returns the number of points; writes at most MAX. */
int polyline(const char *text, degrees *to, int max);

/* Following a way. Its line has N points; CUM gets for each the metres from the start.
 * way_far: how many metres along the line HERE is. OFF = how far beside it is still believed. BEFORE = where it was, -1 = not known: with it the right one is
 * taken of two pieces that run side by side. BEFORE comes back if HERE is not near the line.
 * way_marks: where along the line the steps lie; METRES = length from each to the next. way_step: the first one that is not yet behind. */
void way_lengths(const spot *line, int n, double *cum);
double way_far(const spot *line, const double *cum, int n, spot here, double off, double before);
void way_marks(const spot *line, const double *cum, int n, const spot *at, const double *metres, int steps, double *marks);
int way_step(const double *marks, int steps, double far);

/* What a word of an address looks like in a URL (UTF-8, %XX). Returns the length, -1 if it does not fit. */
int url_word(const char *s, char *to, int room);

/* Puts z, x, y into "https://host/{z}/{x}/{y}.png". 0 = does not fit. */
int url_tile(const char *form, int z, int x, int y, char *to, int room);

/* Seconds an answer stays fresh, from its header lines; no_words when nothing is said (the tile servers ask for 7 days then). */
long fresh_for(const char *head, long no_words);

/* One line of the header: value of NAME into TO, 0 = not there. */
int head_field(const char *head, const char *name, char *to, int room);

/* head of a stored tile */
#define KEEP_MAGIC 0x31544d48u                              /* HMT1 */
typedef struct { uint32_t magic, bytes; int64_t until; char etag[96]; } keep_head;
#endif
