/* Own signs in the status bar, in every process that draws one: linked into leo-search.dylib (SpringBoard) and leo-back.dylib (the apps).
 * SpringBoard's extras.c puts what the signs need into the block it posts to every bar; nothing is read or sent by the apps. */
#ifndef BARSIGNS_H
#define BARSIGNS_H
#include <CoreGraphics/CoreGraphics.h>
#include <objc/runtime.h>
#include <string.h>

/* The new style (BarStyle = 1). SpringBoard posts the complete bar of iOS 6, and in it this mark, behind the text of the percent (150 bytes at 0x608;
 * UIKit reads up to its 0). A program without this library knows nothing of the mark and shows the bar of iOS 6. With it, the bar's own copy of the
 * block is changed before UIKit looks at it: only item 3, left, and 6, right, stay on, and their views draw the whole two halves. The middle stays
 * free, 64 + 2 * 4 points, for the island */
enum { BAR_NEW_AT = 0x608 + 88, BAR_SERVICE = 30 };
enum { BAR_SKY_NONE, BAR_SKY_STORM, BAR_SKY_SNOW, BAR_SKY_RAIN, BAR_SKY_NIGHT, BAR_SKY_SUN, BAR_SKY_SOME, BAR_SKY_CLOUDS };
struct bar_new {
    char mark[4];               /* HD2N */
    unsigned items;             /* bit n = item n was on in Apple's block; BAR_SERVICE: name is what stands where the bars would be */
    int speed;                  /* bar_speed_word(), 0 = none */
    int sky;                    /* BAR_SKY_... */
    char degrees[8];            /* "-10", "" = no weather */
    char name[32];              /* of the Wi-Fi or the operator, whole: the one in the block is cut for the old bar */
    unsigned text;              /* set by bar_new_mark(): the word of the service text as posted. UIKit lays the overrides of leo-wifi-dhcp (Wi-Fi sign,
                                 * bars, "No Service") over the block after that; another text in a bar = it is theirs */
};
/* own block, never Apple's: writes n into it. items = Apple's, asked for before the block was changed */
void bar_new_mark(char *block, struct bar_new n);
unsigned bar_items(const char *block);

/* Once in a process, before its first bar. Changes five methods; without the mark Apple's own run as before */
void bar_new_start(void);

/* For every sign of ours. CoreGraphics is looked up when the first picture is made, so nothing more is loaded with a program */
struct bar_cg {
    __typeof__(CGColorSpaceCreateDeviceRGB) *space;
    __typeof__(CGColorSpaceRelease) *space_free;
    __typeof__(CGBitmapContextCreate) *paper;
    __typeof__(CGBitmapContextCreateImage) *image;
    __typeof__(CGImageRelease) *image_free;
    __typeof__(CGContextRelease) *done;
    __typeof__(CGContextScaleCTM) *scale;
    __typeof__(CGContextSaveGState) *save;
    __typeof__(CGContextRestoreGState) *restore;
    __typeof__(CGContextSetRGBFillColor) *color;
    __typeof__(CGContextSetShadow) *shadow;
    __typeof__(CGContextMoveToPoint) *move;
    __typeof__(CGContextAddLineToPoint) *line;
    __typeof__(CGContextAddArcToPoint) *corner;
    __typeof__(CGContextClosePath) *close;
    __typeof__(CGContextFillPath) *fill;
    __typeof__(CGContextFillRect) *box;
    __typeof__(CGContextClip) *clip;
    __typeof__(CGContextSelectFont) *font;
    __typeof__(CGContextShowTextAtPoint) *text;
    __typeof__(CGContextTranslateCTM) *shift;
    __typeof__(CGContextAddArc) *arc;
    __typeof__(CGContextAddEllipseInRect) *round;
    __typeof__(CGContextAddRect) *rect;
    __typeof__(CGContextEOClip) *without;
    __typeof__(CGContextStrokePath) *stroke;
    __typeof__(CGContextSetLineWidth) *pen;
    __typeof__(CGContextSetRGBStrokeColor) *ink;
    __typeof__(CGContextSetLineCap) *cap;
};
extern struct bar_cg bar_cg;

/* iOS draws the screen with one pixel for a point, 320 x 480; the display chip makes 480 x 800 of it. So a picture is sharp only with one pixel for a
 * point and with its edges on whole columns and rows. In pixels of the glass a column is 1.5, a row 5 / 3 */
#define BAR_COLUMN 1.5f
#define BAR_ROW (5 / 3.0f)
#define BAR_SIZE(rows) ((rows) / 0.42f)         /* the font size that makes digits so many rows high: 0.7 of it */

/* An autoreleased UIImage, wide points x 20, wide without a fraction. draw() works in pixels of the glass: 1.5 * wide across, 100 / 3 high, 0 at the bottom, round is round.
 * 0 = not possible: call Apple's method */
id bar_picture(float wide, void (*draw)(CGContextRef c, const void *what), const void *what);

/* 1 = changed. Only when the method is there with exactly these types */
float bar_whole(float x);       /* the nearest column */
/* one line, each letter begins on a column; unit = 1 / 1000 of the size for each letter. base = the row it stands on. c = 0: only its width */
float bar_letters(CGContextRef c, const char *font, float x, int base, int rows, const char *t, int (*unit)(char));
int bar_hook(const char *cls, const char *sel, const char *types, IMP mine, IMP *apple);
#endif