/* What is painted for the buttons, and where it stands. Plain C over CoreGraphics, y grows downwards; test\pages.py compiles the same file on the
 * PC. The metal plate is SpringBoard's own rotation button, read from the phone when the page is made; none of Apple's artwork is in here. */
#ifndef LEO_SWITCHES_DRAW_H
#define LEO_SWITCHES_DRAW_H
#include <CoreGraphics/CoreGraphics.h>

enum { WIFI, BLUETOOTH, GPS, BRIGHTNESS, VOLUME, BUTTONS };
enum { SIGN_SILVER, SIGN_BLUE, SIGN_NONE, SIGNS };      /* off, or a button that opens a slider; on; none, for the spinning wheel */

#define PLATE_W 59              /* Apple's rotation button, its edge of light and its shadow included */
#define PLATE_H 60
#define MIDDLE_X 29.5f          /* the middle of its dotted plate */
#define MIDDLE_Y 28.5f
#define SIGN 36.0f              /* a sign is as large as Apple's arrow */
#define LABEL_H 17.0f

struct leo_rect { float x, y, w, h; };

void leo_place_button(float width, float height, int i, struct leo_rect *plate, struct leo_rect *text);
void leo_place_slider(float width, float height, float slider_height, float sign_w, float sign_h, struct leo_rect *slider, struct leo_rect *sign);

void leo_empty_plate(unsigned char *pixels, unsigned long row);         /* takes the arrow off Apple's button; PLATE_W x PLATE_H, 4 bytes each */
void leo_draw_plate(CGContextRef c);                                    /* a simple one of ours, if Apple's is not there */
void leo_draw_sign(CGContextRef c, int which, float x, float y, float s);       /* white, in a square s around x, y */
void leo_metal_begin(CGContextRef c);                                   /* what is painted between these two becomes metal, or blue light */
void leo_metal_end(CGContextRef c, int blue);
#endif
