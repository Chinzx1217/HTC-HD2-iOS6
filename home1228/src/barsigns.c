/* Own signs in the status bar: the common part, and the new style of the whole bar. See barsigns.h.
 * Battery: 40 x 20 pixels of the glass, corners 6.2, the nub beside it. White with black digits; up to 20 % red; on the cable green with a bolt.
 * The empty part is half clear, as in iOS 27.
 * Left: clock, place, moon, turn lock, speed. On the lock screen, without a clock, the name. Right: weather, Bluetooth, alarm, bars, Wi-Fi, battery.
 * UIKit asks for a picture only after updateForNewData:actions: said that something changed: here that is a word made of all that one half shows.
 * Main thread only, like UIKit's own drawing of the bar. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <objc/message.h>
#include <stdio.h>
#include "barsigns.h"
#include "barspeed.h"

struct bar_cg bar_cg;

static int ready(void)
{
    static const char *const names[] = { "CGColorSpaceCreateDeviceRGB", "CGColorSpaceRelease", "CGBitmapContextCreate", "CGBitmapContextCreateImage", "CGImageRelease",
        "CGContextRelease", "CGContextScaleCTM", "CGContextSaveGState", "CGContextRestoreGState", "CGContextSetRGBFillColor", "CGContextSetShadow",
        "CGContextMoveToPoint", "CGContextAddLineToPoint", "CGContextAddArcToPoint", "CGContextClosePath", "CGContextFillPath", "CGContextFillRect",
        "CGContextClip", "CGContextSelectFont", "CGContextShowTextAtPoint", "CGContextTranslateCTM", "CGContextAddArc", "CGContextAddEllipseInRect",
        "CGContextAddRect", "CGContextEOClip", "CGContextStrokePath", "CGContextSetLineWidth", "CGContextSetRGBStrokeColor", "CGContextSetLineCap" };
    enum { N = sizeof names / sizeof *names };
    typedef char as_many[sizeof bar_cg == N * sizeof(void *) ? 1 : -1];
    static int state;                                  /* 1 = all there, 2 = not */
    void *p[N];
    unsigned i;

    (void)sizeof(as_many);
    if (!state) {
        for (i = 0; i < N && (p[i] = dlsym(RTLD_DEFAULT, names[i])); i++)
            ;
        state = i == N ? 1 : 2;
        if (state == 1)
            memcpy(&bar_cg, p, sizeof bar_cg);
    }
    return state == 1;
}

int bar_hook(const char *cls, const char *sel, const char *types, IMP mine, IMP *apple)
{
    Class k = (Class)objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, sel_registerName(sel)) : 0;
    const char *t = m ? method_getTypeEncoding(m) : 0;

    if (!t || strcmp(t, types))
        return 0;
    *apple = method_getImplementation(m);
    (void)method_setImplementation(m, mine);
    return 1;
}

/* one pixel for a point, exactly the pixels iOS shows: the GPU copies it, nothing is made smaller or larger before the display chip */
id bar_picture(float wide, void (*draw)(CGContextRef, const void *), const void *what)
{
    size_t w = (size_t)(wide + 0.5f), h = 20;
    CGColorSpaceRef space;
    CGContextRef c;
    CGImageRef i;
    id picture = 0;

    if (!ready() || !(space = bar_cg.space()))
        return 0;
    c = bar_cg.paper(0, w, h, 8, w * 4, space, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    bar_cg.space_free(space);
    if (!c)
        return 0;
    bar_cg.scale(c, 1 / BAR_COLUMN, 1 / BAR_ROW);
    draw(c, what);
    i = bar_cg.image(c);
    bar_cg.done(c);
    if (i) {
        picture = ((id (*)(id, SEL, CGImageRef, float, int))objc_msgSend)((id)objc_getClass("UIImage"), sel_registerName("imageWithCGImage:scale:orientation:"), i, 1, 0);
        bar_cg.image_free(i);
    }
    return picture;
}

float bar_whole(float x) { return (float)(int)(x / BAR_COLUMN + 0.5f) * BAR_COLUMN; }

float bar_letters(CGContextRef c, const char *font, float x, int base, int rows, const char *t, int (*unit)(char))
{
    float at = 0;

    if (c)
        bar_cg.font(c, font, BAR_SIZE(rows), kCGEncodingMacRoman);
    for (; *t; t++) {
        if (c)
            bar_cg.text(c, x + bar_whole(at), base * BAR_ROW, t, 1);
        at += (float)unit(*t) * BAR_SIZE(rows) / 1000;
    }
    return bar_whole(at + 0.5f);
}

/* ---- battery ---- */
/* All shapes from here to the clock: measured on screenshots of an iPhone with iOS 27 (28 Dec 2026, home1228\shots\bar-ios27.png), drawn by us.
 * 41 of its pixels, the height of the battery, are 20 of the glass. The number in the battery and the bolt: from macOS 27 */
struct charge { int percent, cable; };
#define SHADE(c) bar_cg.shadow(c, CGSizeMake(0, -0.35f), 0.8f)          /* in columns and rows */
static int unit_of(char t);
#define WIDE 39.0f                                      /* 26 columns, 12 rows */
#define HIGH 20
#define LEFT 0.0f
#define BASE 4                                          /* the row on which battery, bars and clock stand */
#define LOW (BASE * BAR_ROW)
#define MIDST (LOW + HIGH / 2)
#define BATTERY_WIDE 43.5f                              /* with its cap */
#define FACE "HelveticaNeue-Medium"                     /* of the phone; its strokes are as thick as in iOS 27 */
#define PAST 0.5f                                       /* how much of what is not there is seen: the empty battery */
#define UNLIT 0.26f                                     /* bars and arcs without signal */

/* a corner softer than a circle: 8 short lines */
static void body(CGContextRef c)
{
    static const float in[9][2] = { { 7.595f, 0 }, { 5.551f, 0.117f }, { 4.084f, 0.468f }, { 2.858f, 1.046f }, { 1.846f, 1.846f }, { 1.046f, 2.858f }, { 0.468f, 4.084f }, { 0.117f, 5.551f }, { 0, 7.595f } };
    const float x = LEFT, X = LEFT + WIDE, y = LOW, Y = LOW + HIGH;
    int k, i;

    for (k = 0; k < 4; k++)                             /* lower right, upper right, upper left, lower left */
        for (i = 0; i < 9; i++) {
            const float *p = in[k & 1 ? 8 - i : i];

            (k || i ? bar_cg.line : bar_cg.move)(c, k == 0 || k == 1 ? X - p[0] : x + p[0], k == 0 || k == 3 ? y + p[1] : Y - p[1]);
        }
    bar_cg.close(c);
}

static void nub(CGContextRef c)                         /* a slice of a circle */
{
    const float x = LEFT + WIDE + BAR_COLUMN;

    bar_cg.move(c, x, MIDST - 3.6f);
    bar_cg.arc(c, x - 0.75f, MIDST, 3.68f, -1.365f, 1.365f, 0);
    bar_cg.close(c);
}

static void battery(CGContextRef c, const struct charge *b)
{
    static const float bolt[][2] = { { 4.7f, 0 }, { 0, 7.4f }, { 3.25f, 7.4f }, { 2.3f, 13.2f }, { 7.6f, 5.3f }, { 4.2f, 5.3f } };
    int red = !b->cable && b->percent <= 20, white = red || b->cable, i, n, rows;
    float level = WIDE * b->percent / 100.0f, step, x;
    char t[8];

    if (level < 3)
        level = 3;
    bar_cg.save(c);
    SHADE(c);                                           /* a soft edge for a light bar */
    bar_cg.color(c, 1, 1, 1, PAST);
    body(c);
    bar_cg.fill(c);
    nub(c);
    bar_cg.fill(c);
    bar_cg.restore(c);
    /* what is in it */
    bar_cg.save(c);
    body(c);
    bar_cg.clip(c);
    if (b->cable)
        bar_cg.color(c, 52 / 255.0f, 199 / 255.0f, 89 / 255.0f, 1);
    else if (red)
        bar_cg.color(c, 1, 59 / 255.0f, 48 / 255.0f, 1);
    else
        bar_cg.color(c, 1, 1, 1, 1);
    bar_cg.box(c, CGRectMake(LEFT, LOW, level, HIGH));
    bar_cg.restore(c);
    /* the number: 8 of the 12 rows, smaller only for 100 beside the bolt */
    n = snprintf(t, sizeof t, "%d", b->percent);
    rows = n > 2 && b->cable ? 6 : 8;
    step = bar_whole(0.556f * BAR_SIZE(rows));
    x = LEFT + bar_whole((WIDE - step * n - (b->cable ? 7.6f : 0)) / 2);
    if (white)
        bar_cg.color(c, 1, 1, 1, 1);
    else
        bar_cg.color(c, 0, 0, 0, 1);
    for (i = 0; i < n; i++) {
        char one[2] = { t[i], 0 };

        (void)bar_letters(c, FACE, x + step * i, BASE + (12 - rows) / 2, rows, one, unit_of);
    }
    if (b->cable) {
        x += step * n - 0.25f;
        for (i = 0; i < 6; i++)
            (i ? bar_cg.line : bar_cg.move)(c, x + bolt[i][0], MIDST + 6.6f - bolt[i][1]);
        bar_cg.close(c);
        bar_cg.fill(c);
    }
}

/* ---- the other signs: x = left edge, white, pixels of the glass ---- */
#define PI 3.14159265f
#define GREY 150 / 255.0f, 152 / 255.0f, 158 / 255.0f, 1
#define WHITE 1, 1, 1, 1

static void lines(CGContextRef c, float x, const float (*p)[2], int n)          /* up is positive, 0 = the middle */
{
    int i;

    for (i = 0; i < n; i++)
        (i ? bar_cg.line : bar_cg.move)(c, x + p[i][0], MIDST + p[i][1]);
}
static void solid(CGContextRef c, float x, const float (*p)[2], int n) { lines(c, x, p, n); bar_cg.close(c); bar_cg.fill(c); }
static void pen(CGContextRef c, float wide) { bar_cg.pen(c, wide); bar_cg.stroke(c); }

#define BARS_WIDE 27.0f                                 /* each 3 columns, 2 between; 6, 8, 10 and 12 rows */
static void bars(CGContextRef c, float x, int lit)      /* round at both ends */
{
    int i;

    for (i = 0; i < 4; i++, x += 5 * BAR_COLUMN) {
        const float y = LOW, h = (6 + 2 * i) * BAR_ROW, w = 3 * BAR_COLUMN, r = w / 2;

        bar_cg.color(c, 1, 1, 1, i < lit ? 1 : UNLIT);
        bar_cg.move(c, x + w, y + r);
        bar_cg.line(c, x + w, y + h - r);
        bar_cg.arc(c, x + r, y + h - r, r, 0, PI, 0);
        bar_cg.line(c, x, y + r);
        bar_cg.arc(c, x + r, y + r, r, PI, 2 * PI, 0);
        bar_cg.close(c);
        bar_cg.fill(c);
    }
    bar_cg.color(c, WHITE);
}

#define WIFI_WIDE 28.5f
static void wifi(CGContextRef c, float x, int lit)
{
    /* the two arcs: middle, radius, thickness, half the angle without the round ends */
    static const struct { float y, r, wide, a; } ring[2] = { { -9.81f, 10.75f, 3.94f, 0.687f }, { -9.53f, 17.77f, 3.86f, 0.741f } };
    const float X = x + WIFI_WIDE / 2, Y = MIDST - 10.95f, side = 0.84f, lean = 0.4833f, q = 1.683f, far_ = 4.82f, R = 6.503f;
    int i;

    bar_cg.save(c);
    bar_cg.cap(c, kCGLineCapRound);
    for (i = 0; i < 2; i++) {
        float from = PI / 2 - ring[i].a;

        bar_cg.ink(c, 1, 1, 1, i + 1 < lit ? 1 : UNLIT);
        bar_cg.move(c, X + ring[i].r * (i ? 0.6751f : 0.6342f), MIDST + ring[i].y + ring[i].r * (i ? 0.7378f : 0.7732f));
        bar_cg.arc(c, X, MIDST + ring[i].y, ring[i].r, from, PI - from, 0);
        pen(c, ring[i].wide);
    }
    bar_cg.restore(c);
    /* the lowest: a piece of a disc, its two upper corners very round, its point cut */
    bar_cg.color(c, 1, 1, 1, lit > 0 ? 1 : UNLIT);
    bar_cg.move(c, X + 0.65f, Y + 0.585f);
    bar_cg.arc(c, X + far_ * 0.4647f, Y + far_ * 0.8855f, q, -side, PI / 2 - lean, 0);
    bar_cg.arc(c, X, Y, R, PI / 2 - lean, PI / 2 + lean, 0);
    bar_cg.arc(c, X - far_ * 0.4647f, Y + far_ * 0.8855f, q, PI / 2 + lean, PI + side, 0);
    bar_cg.line(c, X - 0.65f, Y + 0.585f);
    bar_cg.close(c);
    bar_cg.fill(c);
    bar_cg.color(c, WHITE);
    bar_cg.ink(c, WHITE);
}

static void plane(CGContextRef c, float x)
{
    static const float p[][2] = { { 18, 0 }, { 16, 1.6f }, { 11, 1.7f }, { 5.5f, 8.5f }, { 3.3f, 8.5f }, { 6.2f, 1.7f }, { 3, 1.6f }, { 1.2f, 4 }, { -0.3f, 4 }, { 0.7f, 0 },
        { -0.3f, -4 }, { 1.2f, -4 }, { 3, -1.6f }, { 6.2f, -1.7f }, { 3.3f, -8.5f }, { 5.5f, -8.5f }, { 11, -1.7f }, { 16, -1.6f } };

    solid(c, x, p, 18);
}

static void place(CGContextRef c, float x)
{
    static const float p[][2] = { { 0, -1 }, { 12.5f, 6.5f }, { 5.5f, -6.5f }, { 5.5f, -1 } };

    solid(c, x, p, 4);
}

static void moon(CGContextRef c, float x)
{
    bar_cg.save(c);
    bar_cg.rect(c, CGRectMake(x - 4, 0, 24, 34));
    bar_cg.round(c, CGRectMake(x + 4.5f, MIDST - 2.5f, 11, 11));
    bar_cg.without(c);
    bar_cg.round(c, CGRectMake(x, MIDST - 6.5f, 13, 13));
    bar_cg.fill(c);
    bar_cg.restore(c);
}

static void turn_lock(CGContextRef c, float x)
{
    static const float p[][2] = { { 7.5f, 10 }, { 13.5f, 6.2f }, { 7.5f, 2.6f } };

    bar_cg.move(c, x + 7 + 6.2f * 0.6428f, MIDST + 6.2f * 0.766f);
    bar_cg.arc(c, x + 7, MIDST, 6.2f, PI * 50 / 180, PI * 110 / 180, 1);
    pen(c, 1.7f);
    solid(c, x, p, 3);
    bar_cg.box(c, CGRectMake(x + 4, MIDST - 4.1f, 6, 4.6f));
    bar_cg.move(c, x + 8.6f, MIDST + 0.5f);
    bar_cg.arc(c, x + 7, MIDST + 1, 1.6f, 0, PI, 0);
    bar_cg.line(c, x + 5.4f, MIDST + 0.5f);
    pen(c, 1.2f);
}

static void bluetooth(CGContextRef c, float x)
{
    static const float p[][2] = { { 0, 3.8f }, { 8, -4 }, { 4, -8 }, { 4, 8 }, { 8, 4 }, { 0, -3.8f } };

    lines(c, x, p, 6);
    pen(c, 1.7f);
}

static void alarm_(CGContextRef c, float x)
{
    static const float hands[][2] = { { 7, 3 }, { 7, -1 }, { 10, -1 } }, l[][2] = { { 0, 4.4f }, { 4, 7.8f } }, r[][2] = { { 14, 4.4f }, { 10, 7.8f } };

    bar_cg.round(c, CGRectMake(x + 1.7f, MIDST - 5.9f, 10.6f, 10.6f));
    pen(c, 1.8f);
    lines(c, x, hands, 3);
    pen(c, 1.5f);
    lines(c, x, l, 2);
    lines(c, x, r, 2);
    pen(c, 1.9f);
}

/* ---- the sky: 17 wide ---- */
#define SKY_WIDE 18
static void sun(CGContextRef c, float X, float Y, float r)
{
    int k;

    bar_cg.color(c, 1, 0.8f, 0, 1);
    bar_cg.ink(c, 1, 0.8f, 0, 1);
    bar_cg.round(c, CGRectMake(X - r * 0.52f, Y - r * 0.52f, r * 1.04f, r * 1.04f));
    bar_cg.fill(c);
    for (k = 0; k < 8; k++) {
        static const float way[8][2] = { { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f }, { -1, 0 }, { -0.7071f, -0.7071f }, { 0, -1 }, { 0.7071f, -0.7071f } };

        bar_cg.move(c, X + way[k][0] * r * 0.71f, Y + way[k][1] * r * 0.71f);
        bar_cg.line(c, X + way[k][0] * r, Y + way[k][1] * r);
    }
    pen(c, r * 0.21f);
}

static void cloud(CGContextRef c, float x, float y)     /* 17 x 10.5, one path: no shadow of one part on another */
{
    bar_cg.color(c, 0.93f, 0.95f, 0.98f, 1);
    bar_cg.round(c, CGRectMake(x, y, 7.4f, 7.4f));
    bar_cg.round(c, CGRectMake(x + 3.6f, y + 1.1f, 9.4f, 9.4f));
    bar_cg.round(c, CGRectMake(x + 9.4f, y, 7.6f, 7.6f));
    bar_cg.rect(c, CGRectMake(x + 3.7f, y, 9.5f, 5));
    bar_cg.fill(c);
}

static void heaven(CGContextRef c, float x, int kind)
{
    static const float bolt[][2] = { { 9.5f, 0 }, { 6, -5 }, { 8.4f, -5 }, { 7, -9 }, { 11.6f, -3.4f }, { 9, -3.4f }, { 10.6f, 0 } };
    int i;

    if (kind == BAR_SKY_SUN)
        sun(c, x + 8.5f, MIDST, 8.5f);
    else if (kind == BAR_SKY_NIGHT) {
        bar_cg.color(c, 1, 0.92f, 0.6f, 1);
        moon(c, x + 2);
    } else {
        if (kind == BAR_SKY_SOME)
            sun(c, x + 11.5f, MIDST + 3, 5.8f);
        cloud(c, x, kind == BAR_SKY_CLOUDS ? MIDST - 5 : kind == BAR_SKY_SOME ? MIDST - 7 : MIDST - 1.8f);
        if (kind == BAR_SKY_STORM) {
            bar_cg.color(c, 1, 0.8f, 0, 1);
            solid(c, x, bolt, 7);
        } else if (kind == BAR_SKY_RAIN) {
            for (i = 0; i < 3; i++) {
                bar_cg.move(c, x + 5 + 4 * i, MIDST - 3.4f);
                bar_cg.line(c, x + 3.4f + 4 * i, MIDST - 8);
            }
            bar_cg.ink(c, 0.35f, 0.72f, 1, 1);
            pen(c, 1.6f);
        } else if (kind == BAR_SKY_SNOW) {
            bar_cg.color(c, WHITE);
            for (i = 0; i < 3; i++)
                bar_cg.round(c, CGRectMake(x + 3 + 4 * i, MIDST - 5.8f - (i & 1) * 2.2f, 2.5f, 2.5f));
            bar_cg.fill(c);
        }
    }
    bar_cg.color(c, WHITE);
    bar_cg.ink(c, WHITE);
}

/* ---- words ---- */
/* Helvetica Neue Medium, 1/1000 of its size, letters rounded up; only what we write ourselves: digits, : . - and the degree sign of MacRoman */
static int unit_of(char t) { return t >= '0' && t <= '9' ? 556 : t == ':' ? 317 : t == '-' ? 407 : t == '.' ? 278 : t == '\xA1' ? 400 : t == 'G' ? 778 : 685; }

#define WORD 8                                          /* rows */
static float wide_of(const char *t) { return bar_letters(0, 0, 0, 0, WORD, t, unit_of); }
static void words(CGContextRef c, float x, const char *t) { (void)bar_letters(c, "HelveticaNeue-Bold", x, BASE + 2, WORD, t, unit_of); }

/* The clock: every digit the same whole number of columns, digits 11 rows high (18.5 pixels beside a battery of 20 in iOS 27). Round dots in the middle
 * of the digits, those of the letters are square and low. c = 0: only the width */
#define CLOCK 11
static float hours(CGContextRef c, float x, const char *t, int rows)
{
    const float from = x;

    for (; *t; t++) {
        char one[2] = { *t, 0 };

        if (c && *t == ':') {
            bar_cg.round(c, CGRectMake(x + BAR_COLUMN, (BASE + 1) * BAR_ROW, 3 * BAR_COLUMN, 3 * BAR_ROW));
            bar_cg.round(c, CGRectMake(x + BAR_COLUMN, (BASE + rows - 4) * BAR_ROW, 3 * BAR_COLUMN, 3 * BAR_ROW));
            bar_cg.fill(c);
        } else if (c)
            (void)bar_letters(c, FACE, x, BASE, rows, one, unit_of);
        x += *t == ':' ? 5 * BAR_COLUMN : bar_whole((float)unit_of(*t) * BAR_SIZE(rows) / 1000);
    }
    return x - from;
}

/* a name in any language: UIKit writes it, in points like every label of the phone, cut with "..." at most */
typedef struct { float w, h; } Size_;
static id letters(float size) { return ((id (*)(id, SEL, float))objc_msgSend)((id)objc_getClass("UIFont"), sel_registerName("boldSystemFontOfSize:"), size); }
static id string(const char *t) { return ((id (*)(id, SEL, const char *))objc_msgSend)((id)objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), t); }

static float name_wide(const char *t, float size)
{
    typedef Size_ (*Ask)(id, SEL, id);
    id s = string(t);
    Size_ z = { 0, 0 };

    if (s)
        z = ((Ask)(void *)objc_msgSend_stret)(s, sel_registerName("sizeWithFont:"), letters(size));
    return (float)(int)(z.w + 0.99f) * BAR_COLUMN;
}

static void name(CGContextRef c, float x, const char *t, float wide, float size)
{
    void (*push)(CGContextRef) = (void (*)(CGContextRef))dlsym(RTLD_DEFAULT, "UIGraphicsPushContext");
    void (*pop)(void) = (void (*)(void))dlsym(RTLD_DEFAULT, "UIGraphicsPopContext");
    void (*upright)(CGContextRef, CGAffineTransform) = (void (*)(CGContextRef, CGAffineTransform))dlsym(RTLD_DEFAULT, "CGContextSetTextMatrix");
    id s = string(t);

    if (!push || !pop || !upright || !s)
        return;
    bar_cg.save(c);
    bar_cg.shift(c, bar_whole(x), (size < 13 ? 16 : 17) * BAR_ROW);
    bar_cg.scale(c, BAR_COLUMN, -BAR_ROW);
    push(c);
    (void)((Size_ (*)(id, SEL, CGRect, id, int))(void *)objc_msgSend_stret)(s, sel_registerName("drawInRect:withFont:lineBreakMode:"), CGRectMake(0, 0, wide / BAR_COLUMN, 17), letters(size), 4);
    pop();
    bar_cg.restore(c);
    upright(c, (CGAffineTransform){ 1, 0, 0, 1, 0, 0 });        /* UIKit leaves its own, and restore() does not bring this one back: degrees and speed behind the name were a grey block */
}

/* ---- the two halves ---- */
enum { TIME = 0, QUIET = 1, AIR = 2, BARS = 3, NAME = 4, NET = 5, BATTERY = 6, BLUE = 10, ALARM = 12, PLACE = 15, TURN = 16, ITEMS = 24, TALL = 17, BUSY = 22 };
#define HAS(h, i) ((h)->items >> (i) & 1)
#define ROOM 175.0f             /* pixels of one half beside the free middle */
#define EDGE 6.0f               /* the picture starts at 4 points; the clock at 12 pixels (owner, 28 Dec) */
#define SERVICE_ (1u << BAR_SERVICE)

struct left { unsigned items; int speed; char time[12], name[32], degrees[8]; };
struct right { unsigned items; int percent, state, bars, wifi, net, blue, sky; char degrees[8], name[32]; };
static struct left left;
static struct right right;
static int tightness(const struct right *h, float end);
static void look_right(const char *b, const struct bar_new *n);
#define NO_DEGREES 4

/* a name that was cut in the middle of a letter loses the rest of it */
static void whole(char *t, size_t size)
{
    size_t i = strlen(t), full = i == size - 1;

    while (full && i && (t[i - 1] & 0xC0) == 0x80)
        t[--i] = 0;
    if (full && i)
        t[i - 1] = 0;
}

static void look_left(const char *b, const struct bar_new *n)
{
    const char *t = b + 0x18;
    size_t i = 0;

    memset(&left, 0, sizeof left);
    left.items = n->items & (1u << TIME | 1u << QUIET | 1u << PLACE | 1u << TURN);
    left.speed = n->speed;
    if (HAS(&left, TIME)) {                             /* "9:41:07 AM": only the digits, like the newest iOS */
        while (*t && (*t < '0' || *t > '9'))
            t++;
        while (i + 1 < sizeof left.time && ((*t >= '0' && *t <= '9') || *t == ':' || *t == '.'))
            left.time[i++] = *t++;
    } else if (n->items >> NAME & 1) {
        (void)strlcpy(left.name, n->name, sizeof left.name);
        whole(left.name, sizeof left.name);
    }
    if (n->degrees[0] && HAS(&left, TIME)) {
        look_right(b, n);
        if (tightness(&right, 0) == NO_DEGREES)
            (void)strlcpy(left.degrees, n->degrees, sizeof left.degrees);
    }
}

static void look_right(const char *b, const struct bar_new *n)
{
#define INT(at) (*(const int *)(const void *)(b + (at)))
    memset(&right, 0, sizeof right);
    right.items = n->items & (1u << AIR | 1u << BARS | 1u << NET | 1u << BATTERY | 1u << BLUE | 1u << ALARM | 1u << BUSY);
    right.percent = INT(0x600) < 0 ? 0 : INT(0x600) > 100 ? 100 : INT(0x600);
    right.state = INT(0x604) != 0;                      /* 1 = charging, 2 = full on the cable */
    if (HAS(&right, BARS))
        right.bars = (INT(0x5c) * 4 + 4) / 5;
    if (HAS(&right, NET)) {
        right.net = INT(0x5fc);
        right.wifi = right.net == 5 ? INT(0x5f8) : 0;
    }
    right.blue = HAS(&right, BLUE) ? INT(0x7a8) >> 8 & 1 : 0;
    right.sky = n->sky;
    (void)strlcpy(right.degrees, n->degrees, sizeof right.degrees);
    if (n->items & SERVICE_ && !HAS(&right, BARS) && !HAS(&right, AIR)) {           /* No SIM, No Service, Searching */
        (void)strlcpy(right.name, n->name, sizeof right.name);
        whole(right.name, sizeof right.name);
    }
}

/* width in pixels; drawn when c is there. Not all in: smaller gaps */
static float left_half(CGContextRef c, const struct left *h)
{
    static void (*const sign[])(CGContextRef, float) = { place, moon, turn_lock };
    static const struct { int item; float wide; } s[] = { { PLACE, 13.5f }, { QUIET, 13.5f }, { TURN, 15 } };
    float rest = (h->speed ? BAR_SPEED_WIDE * 1.5f : 0), x = EDGE, first = 7.5f, gap = 6, w = hours(0, 0, h->time, CLOCK);
    int i, n = h->speed != 0, rows = CLOCK;

    for (i = 0; i < 3; i++)
        if (HAS(h, s[i].item))
            rest += s[i].wide, n++;
    if (h->name[0]) {
        float most = ROOM - rest - gap * n;

        w = name_wide(h->name, 13);
        if (w > most)
            w = (float)(int)(most / BAR_COLUMN) * BAR_COLUMN;
        if (c)
            name(c, x, h->name, w, 13);
    } else if (h->time[0]) {
        if (w + first + rest + gap * (n - 1) > ROOM)
            first = gap = 4.5f;
        while (rows > 8 && w + first + rest + gap * (n - 1) > ROOM)     /* seconds, speed and signs together: smaller digits, never into the island */
            w = hours(0, 0, h->time, --rows);
        if (c)
            (void)hours(c, x, h->time, rows);
    }
    if (w > 0)
        x += w + first;
    for (i = 0; i < 3; i++)
        if (HAS(h, s[i].item) && x + s[i].wide <= ROOM + EDGE) {
            if (c)
                sign[i](c, x);
            x += s[i].wide + gap;
        }
    if (h->speed && x + BAR_SPEED_WIDE * 1.5f <= ROOM + EDGE + 3) {
        if (c) {
            bar_cg.save(c);
            bar_cg.shift(c, x, 0);
            bar_speed_draw(c, h->speed, 0);
            bar_cg.restore(c);
        }
        x += BAR_SPEED_WIDE * 1.5f + gap;
    }
    if (h->degrees[0]) {                                /* no place left on the other side */
        char t[12];

        (void)snprintf(t, sizeof t, "%s\xA1", h->degrees);
        if (x + wide_of(t) <= ROOM + EDGE) {
            if (c)
                words(c, x, t);
            x += wide_of(t) + gap;
        }
    }
    return x;
}

static float wheel_at;
/* from the right; the answer: where it starts. tight: 0 = distances of iOS 27, 1 = small ones, 2 = and no picture of the sky, 3 = and still smaller, 4 = and no degrees */
static float right_part(CGContextRef c, const struct right *h, float end, int tight)
{
    static const char *const nets[] = { "GPRS", "E", "3G", "4G", "LTE" };
    const float gap = tight == 3 ? 4.5f : 6, by_battery = tight ? gap : 12, by_net = tight ? gap : 10.5f, size = tight == 3 ? 12 : 13;
    float x = end;

    if (HAS(h, BATTERY)) {
        struct charge b = { h->percent, h->state };

        x -= BATTERY_WIDE;
        if (c) {
            bar_cg.save(c);
            bar_cg.shift(c, x - LEFT, 0);
            battery(c, &b);
            bar_cg.restore(c);
        }
    }
    if (c) {
        SHADE(c);
        bar_cg.color(c, WHITE);
        bar_cg.ink(c, WHITE);
    }
    if (HAS(h, BUSY)) {                                 /* something loads: the wheel, a layer of its own, stands where the Wi-Fi sign was */
        x -= by_battery + WIFI_WIDE;
        wheel_at = x + WIFI_WIDE / 2;
    } else if (HAS(h, NET) && h->net >= 0 && h->net < 5) {
        const char *t = h->net ? nets[h->net] : "G";

        x -= by_battery + wide_of(t);
        if (c)
            words(c, x, t);
    } else if (HAS(h, NET)) {                           /* 5 = Wi-Fi, 6 = the net of another iPhone */
        x -= by_battery + WIFI_WIDE;
        if (c)
            wifi(c, x, h->net == 5 ? h->wifi : 3);
    }
    if (h->name[0]) {                                   /* in the place of the bars */
        float most = ROOM + 5 - (end - x) - by_net - (HAS(h, ALARM) ? 20 : 0) - (HAS(h, BLUE) ? 14 : 0), w = name_wide(h->name, size);

        if (w > most)
            w = (float)(int)(most / BAR_COLUMN) * BAR_COLUMN;
        x -= by_net + w;
        if (c)
            name(c, x, h->name, w, size);
    } else {
        x -= by_net + (HAS(h, AIR) ? 18 : BARS_WIDE);
    }
    if (c && !h->name[0]) {
        if (HAS(h, AIR))
            plane(c, x);
        else
            bars(c, x, h->bars);                        /* no service: four grey ones */
    }
    if (HAS(h, ALARM)) {
        x -= gap + 15;
        if (c)
            alarm_(c, x);
    }
    if (HAS(h, BLUE)) {
        x -= gap + 9;
        if (c) {
            if (!h->blue)
                bar_cg.ink(c, GREY);
            bluetooth(c, x);
            bar_cg.ink(c, WHITE);
        }
    }
    if (h->degrees[0] && tight < NO_DEGREES) {
        char t[12];
        float w;

        (void)snprintf(t, sizeof t, "%s\xA1", h->degrees);
        w = wide_of(t);
        if (h->sky && tight < 2) {
            x -= 6 + SKY_WIDE;
            if (c)
                heaven(c, x, h->sky);
            x -= 1.5f + w;
        } else
            x -= gap + w;                               /* the picture of the sky gives way, never the number */
        if (c)
            words(c, x, t);
    }
    return x;
}

static int tightness(const struct right *h, float end)
{
    int tight = 0;

    while (tight < NO_DEGREES && end - right_part(0, h, end, tight) > ROOM + 5)
        tight++;
    return tight;
}
static float right_half(CGContextRef c, const struct right *h, float end) { return right_part(c, h, end, tightness(h, end)); }

static void draw_left(CGContextRef c, const void *what)
{
    SHADE(c);
    bar_cg.color(c, WHITE);
    bar_cg.ink(c, WHITE);
    (void)left_half(c, what);
}
static float right_wide;
static void draw_right(CGContextRef c, const void *what) { (void)right_half(c, what, right_wide * 1.5f - 1.5f); }

/* the types are compared with the phone's UIKit when this is built */
static const struct { char kind; const char *cls, *sel, *types; } asked[] = {
    { '-', "UIStatusBarSignalStrengthItemView", "contentsImageForStyle:", "@12@0:4i8" },
    { '-', "UIStatusBarSignalStrengthItemView", "updateForNewData:actions:", "c16@0:4@8i12" },
    { '-', "UIStatusBarBatteryItemView", "contentsImageForStyle:", "@12@0:4i8" },
    { '-', "UIStatusBarBatteryItemView", "updateForNewData:actions:", "c16@0:4@8i12" },
    { '-', "UIStatusBarComposedData", "initWithRawData:", "@12@0:4r^{?=[24c][64c]ii[100c][100c][2[100c]][1024c]IiiIiI[150c]iib1b1b1[256c]b1b1b1b1}8" },
    { '-', "UIStatusBarComposedData", "rawData", "^{?=[24c][64c]ii[100c][100c][2[100c]][1024c]IiiIiI[150c]iib1b1b1[256c]b1b1b1b1}8@0:4" },
    { '+', "UIImage", "imageWithCGImage:scale:orientation:", "@20@0:4^{CGImage=}8f12i16" },
};
enum { SETS = 5 };
static IMP apple[SETS];                                 /* like the first five */
static char ours;                                       /* on the view: the word of what it shows, 0 = Apple's */

static unsigned word_of(const void *p, size_t n)
{
    const unsigned char *b = p;
    unsigned w = 2166136261u;

    while (n--)
        w = (w ^ *b++) * 16777619u;
    return w ? w : 1;
}

/* the service text of a block, at 0x60, at most 100 bytes */
static unsigned text_of(const char *b)
{
    size_t n = 0;

    while (n < 100 && b[0x60 + n])
        n++;
    return word_of(b + 0x60, n);
}

/* The mark was made before the server laid the overrides over the block, so it knows nothing of them. What is really on comes from the block; only
 * the items that extras.c itself switches for the old bar (name, percent, not charging, speed) stay as the mark says */
static void with_overrides(struct bar_new *n, const char *b)
{
    const unsigned own = 1u << NAME | 1u << 7 | 1u << 8 | 1u << BAR_SPEED_ITEM, all = (1u << ITEMS) - 1;
    unsigned now = bar_items(b);

    n->items = (n->items & (own | ~all)) | (now & all & ~own);
    if (!(now >> NAME & 1))
        n->items &= ~SERVICE_;
    else if (n->text && n->text != text_of(b)) {
        (void)strlcpy(n->name, b + 0x60, sizeof n->name);
        n->items |= 1u << NAME;
        n->items = now >> TIME & 1 ? n->items | SERVICE_ : n->items & ~SERVICE_;       /* look_right() leaves it out beside bars and the aeroplane */
    }
}

static signed char news(int half, id self, SEL sel, id data, int actions)
{
    signed char r = ((signed char (*)(id, SEL, id, int))apple[2 * half + 1])(self, sel, data, actions);
    const char *b = data ? ((const char *(*)(id, SEL))objc_msgSend)(data, sel_registerName(asked[SETS].sel)) : 0;
    unsigned was = (unsigned)(uintptr_t)objc_getAssociatedObject(self, &ours), now = 0;
    struct bar_new n;

    if (b) {
        memcpy(&n, b + BAR_NEW_AT, sizeof n);
        if (!memcmp(n.mark, "HD2N", 4)) {
            n.degrees[sizeof n.degrees - 1] = n.name[sizeof n.name - 1] = 0;
            if (half)
                look_right(b, &n);
            else
                look_left(b, &n);
            now = half ? word_of(&right, sizeof right) : word_of(&left, sizeof left);
        }
    }
    if (!now && !was)
        return r;                                       /* the old style: Apple's answer */
    if (now != was)
        objc_setAssociatedObject(self, &ours, (id)(uintptr_t)now, OBJC_ASSOCIATION_ASSIGN);
    return now != was;
}
static signed char left_news(id self, SEL sel, id data, int actions) { return news(0, self, sel, data, actions); }
static signed char right_news(id self, SEL sel, id data, int actions) { return news(1, self, sel, data, actions); }

/* every bar makes one of these from each block it gets, before it looks which items are on */
static id composed(id self, SEL sel, const char *block)
{
    union { char b[0x7ac]; int word; } own;
    struct bar_new n;
    int i;

    if (block && !memcmp(block + BAR_NEW_AT, "HD2N", 4)) {
        memcpy(own.b, block, sizeof own.b);
        memcpy(&n, block + BAR_NEW_AT, sizeof n);
        with_overrides(&n, block);
        memcpy(own.b + BAR_NEW_AT, &n, sizeof n);
        for (i = 0; i < ITEMS; i++)
            if (i != TALL)                              /* the tall bar of a call stays Apple's */
                own.b[i] = i == BARS || i == BATTERY;
        block = own.b;
    }
    return ((id (*)(id, SEL, const char *))apple[4])(self, sel, block);
}

static id left_sign(id self, SEL sel, int style)
{
    id picture = 0;

    if (objc_getAssociatedObject(self, &ours))
        picture = bar_picture((float)(int)(left_half(0, &left) / 1.5f + 2), draw_left, &left);
    return picture ? picture : ((id (*)(id, SEL, int))apple[0])(self, sel, style);
}

/* The turning wheel: eight ready pictures in turn, one round a second, on whole pixels; the GPU only copies them. at = its middle in points, < 0 = away */
static void wheel(id view, float at)
{
    typedef struct { float x, y, w, h; } Box;
#define SAY(o, n) ((id (*)(id, SEL))objc_msgSend)((id)(o), sel_registerName(n))
#define SAY_ID(o, n, a) ((void (*)(id, SEL, id))objc_msgSend)((id)(o), sel_registerName(n), (id)(a))
    enum { SIDE = 12 };                                 /* points */
    static char key;
    static CFMutableArrayRef steps;
    id frame = objc_getAssociatedObject(view, &key), how;
    Class layers = (Class)objc_getClass("CALayer"), change = (Class)objc_getClass("CATransaction");
    int i, k;

    if (at < 0) {
        if (frame) {
            (void)SAY(frame, "removeFromSuperlayer");
            objc_setAssociatedObject(view, &key, 0, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
        return;
    }
    if (!layers || !change || !ready())
        return;
    if (!steps && (steps = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks))) {
        CGColorSpaceRef space = bar_cg.space();

        for (k = 0; space && k < 8; k++) {
            static const float way[8][2] = { { 0, 1 }, { 0.7071f, 0.7071f }, { 1, 0 }, { 0.7071f, -0.7071f }, { 0, -1 }, { -0.7071f, -0.7071f }, { -1, 0 }, { -0.7071f, 0.7071f } };
            CGContextRef c = bar_cg.paper(0, SIDE, SIDE, 8, SIDE * 4, space, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
            CGImageRef one;

            if (!c)
                break;
            for (i = 0; i < 8; i++) {                   /* the first is the brightest, what is behind it fades; the glass makes everything 11 % taller */
                int n = (i - k) & 7;

                bar_cg.move(c, 6 + way[i][0] * 3, 6 + way[i][1] * 2.7f);
                bar_cg.line(c, 6 + way[i][0] * 5.7f, 6 + way[i][1] * 5.13f);
                bar_cg.ink(c, 1, 1, 1, n ? 0.2f + 0.1f * n : 1);
                bar_cg.pen(c, 1.35f);
                bar_cg.stroke(c);
            }
            one = bar_cg.image(c);
            bar_cg.done(c);
            if (one) {
                CFArrayAppendValue(steps, one);
                bar_cg.image_free(one);
            }
        }
        if (space)
            bar_cg.space_free(space);
    }
    if (!steps || !CFArrayGetCount(steps))
        return;
    (void)SAY(change, "begin");
    ((void (*)(id, SEL, signed char))objc_msgSend)((id)change, sel_registerName("setDisableActions:"), 1);
    if (!frame) {
        frame = SAY(layers, "layer");
        SAY_ID(frame, "setContents:", CFArrayGetValueAtIndex(steps, 0));
        SAY_ID(SAY(view, "layer"), "addSublayer:", frame);
        objc_setAssociatedObject(view, &key, frame, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        how = ((id (*)(id, SEL, id))objc_msgSend)((id)objc_getClass("CAKeyframeAnimation"), sel_registerName("animationWithKeyPath:"), (id)CFSTR("contents"));
        if (how) {
            SAY_ID(how, "setValues:", steps);
            SAY_ID(how, "setCalculationMode:", CFSTR("discrete"));
            ((void (*)(id, SEL, double))objc_msgSend)(how, sel_registerName("setDuration:"), 1);
            ((void (*)(id, SEL, float))objc_msgSend)(how, sel_registerName("setRepeatCount:"), 1e9f);
            ((void (*)(id, SEL, signed char))objc_msgSend)(how, sel_registerName("setRemovedOnCompletion:"), 0);     /* still there when the app comes back */
            ((void (*)(id, SEL, id, id))objc_msgSend)(frame, sel_registerName("addAnimation:forKey:"), how, (id)CFSTR("turn"));
        }
    }
    ((void (*)(id, SEL, Box))objc_msgSend)(frame, sel_registerName("setFrame:"), (Box){ (float)(int)(at - 5.5f), 4, SIDE, SIDE });
    (void)SAY(change, "commit");
}

static id right_sign(id self, SEL sel, int style)
{
    id picture = 0;

    if (objc_getAssociatedObject(self, &ours)) {
        right_wide = (float)(int)(-right_half(0, &right, 0) / 1.5f + 3);
        picture = bar_picture(right_wide, draw_right, &right);
    }
    wheel(self, picture && HAS(&right, BUSY) ? wheel_at / 1.5f : -1);
    return picture ? picture : ((id (*)(id, SEL, int))apple[2])(self, sel, style);
}

void bar_new_start(void)
{
    static const IMP mine[SETS] = { (IMP)left_sign, (IMP)left_news, (IMP)right_sign, (IMP)right_news, (IMP)composed };
    static int done;
    Method m[SETS];
    Class d = (Class)objc_getClass(asked[SETS].cls);
    int i;

    if (done++ || !d || !class_getInstanceMethod(d, sel_registerName(asked[SETS].sel)))
        return;                                         /* a program without a bar too */
    for (i = 0; i < SETS; i++) {                        /* all or none */
        Class k = (Class)objc_getClass(asked[i].cls);
        const char *t;

        m[i] = k ? class_getInstanceMethod(k, sel_registerName(asked[i].sel)) : 0;
        t = m[i] ? method_getTypeEncoding(m[i]) : 0;
        if (!t || strcmp(t, asked[i].types))
            return;
        apple[i] = method_getImplementation(m[i]);
    }
    for (i = 0; i < SETS; i++)
        (void)method_setImplementation(m[i], mine[i]);
}

unsigned bar_items(const char *b)
{
    unsigned items = 0;
    int i;

    for (i = 0; i < ITEMS; i++)
        items |= (b[i] != 0) << i;
    return items;
}

#ifndef BAR_DRAW_ONLY
void bar_new_mark(char *b, struct bar_new n)
{
    typedef char fits[sizeof n + BAR_NEW_AT <= 0x608 + 150 ? 1 : -1];

    (void)sizeof(fits);
    memcpy(n.mark, "HD2N", 4);
    n.text = text_of(b);
    b[BAR_NEW_AT - 1] = 0;
    memcpy(b + BAR_NEW_AT, &n, sizeof n);
}
#endif
