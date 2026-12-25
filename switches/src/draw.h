/* Everything that is painted, and where it stands. Own drawings. Plain C over CoreGraphics, y grows downwards;
 * test\pages.py compiles the same file on the PC and paints the pages for a look. Lengths are points. */
#ifndef LEO_SWITCHES_DRAW_H
#define LEO_SWITCHES_DRAW_H
#include <CoreGraphics/CoreGraphics.h>

enum { WIFI, BLUETOOTH, GPS, BRIGHTNESS, VOLUME, BUTTONS };
enum { PLATE_OFF, PLATE_ON, PLATE_PLAIN, PLATE_WAIT, PLATES };  /* a switch that is off, on; a button that opens a slider; no sign, for the spinning wheel */

#define PLATE 52.0f             /* a button's plate, square */
#define KNOB 44.0f              /* the picture of the knob, its shadow included; the knob is 6 less */
#define TRACK 24.0f             /* thickness; Apple's is 9 */
#define TRACK_W 28.0f           /* the picture of the track: two round ends and 4 in the middle, that stretch */
#define SMALL 22.0f             /* the signs beside a slider */

struct leo_rect { float x, y, w, h; };
struct leo_slider_places { struct leo_rect low, high, track, text; };

void leo_place_button(float width, float height, int i, struct leo_rect *plate, struct leo_rect *text);
void leo_place_slider(float width, float height, struct leo_slider_places *out);

void leo_draw_button(CGContextRef c, int which, int plate);     /* PLATE x PLATE */
void leo_draw_sign(CGContextRef c, int which, int high);        /* SMALL x SMALL; BRIGHTNESS or VOLUME */
void leo_draw_track(CGContextRef c, int filled);                /* TRACK_W x TRACK */
void leo_draw_knob(CGContextRef c);                             /* KNOB x KNOB */
#endif
