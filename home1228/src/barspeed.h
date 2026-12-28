/* Network Speed: a number over KB/s or MB/s in the status bar. One picture of one width, so nothing beside it moves.
 * It travels as an item of UIKit that no phone uses, ThermalColor (23): SpringBoard switches it on in the block and puts the number where
 * the colour would be. UIKit compares that word itself and asks for a new picture only when it is another one. */
#ifndef BARSPEED_H
#define BARSPEED_H
#include <CoreGraphics/CoreGraphics.h>
enum { BAR_SPEED_ITEM = 23, BAR_SPEED_WIDE = 21 };      /* the byte in the block; points, without UIKit's gap of 6 */

/* every process, before its first bar */
void bar_speed_start(void);

/* the same sign as a part of another picture: 31.5 x 33.3 pixels of the glass from the origin on; style 3 = with a shadow */
void bar_speed_draw(CGContextRef c, int word, int style);

/* SpringBoard only (not built with BAR_DRAW_ONLY) */
int bar_speed_count(void);                              /* now and then while the screen is lit; 1 = the sign changes, post the block again */
int bar_speed_word(void);                               /* for bar_speed_draw(); 0 = no network */
int bar_speed_fill(char *block);                        /* a block that goes out; 1 = the item is on. 0 = no network, block as it was */
#endif
