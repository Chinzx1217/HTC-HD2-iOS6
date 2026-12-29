/* The island (Settings > HTC HD2 > Extras, X_ISLAND, off by default). For leo-search.dylib in SpringBoard. See island.h.
 *
 * Shows only what SpringBoard really knows. Nothing going on = no timer, and a small black pill that stands still and lets every touch through
 * (X_ISLAND_ALWAYS), or nothing at all:
 *   music    title, artist, cover, position of its own now playing values, so of every player that sends them
 *   call     running, held or dialled, with SpringBoard's own time. Ringing fills the screen with Apple's page, the island is away then
 *   timer    the message the Clock app has handed over for its end. A timer that is paused has none and is not shown
 *   notice   3 s, two signs, bolt and percent, headphones and a tick, bell and a tick or cross
 * Small: tap opens the app, hold makes the music large. Large: back, play, next; a tap beside them opens the player; it closes by itself, with
 *   Home, or pushed up.
 * Away: locked, dark, any full page of SpringBoard (call, lock, voice), app switcher, an app that is turned or has no status bar. The window is
 *   below the lock screen, alerts and the notification centre (UISpringBoardLockScreenWindowLevel 1050, 1049) and only as large as the island:
 *   a touch beside it belongs to the app. While it is small the window ends with the status bar.
 *
 * Smooth: every movement is a Core Animation of a few layers, made once when it starts, and runs in the render server. No mask, no blur, no
 *   shadow, no clipping: the black shape is a colour with round corners. Pictures of cover and texts are made at their shown size, once for a
 *   song, on a queue of low priority. Digits are ready pictures that change places. While it stands: one timer, for the next thing that changes.
 *
 * Off = no method replaced, nobody listens but for the page. After three quick crashes of SpringBoard one start runs without it (extras_held()).
 * Sharp: iOS draws one pixel for a point, 320x480. Pictures have exactly the pixels they are shown with, and what stands still begins and ends on
 *   whole ones: layer() and canvas() see to it.
 * Main thread, except make() and what it calls. Inside root everything is in pixels of the 480x800 glass, from the middle of the upper edge. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <math.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "extras_choice.h"
#include "nowplaying.h"
#include "island.h"

extern int extras_held(void), extras_charge(void);
extern void UIGraphicsPushContext(CGContextRef);
extern void UIGraphicsPopContext(void);

typedef struct { float x, y; } Spot;
typedef struct { float w, h; } Extent;
typedef struct { float x, y, w, h; } Box;
typedef struct { float m[16]; } Turn;                   /* CATransform3D */

#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define SEND(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
#define STRET(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend_stret)
#define S(n) sel_registerName(n)
#define K(n) ((id)objc_getClass(n))

enum { MEDIA, INFO, PLAYING, PLAY, SKIP, MUTED, PHONE, ACTIVE, HELD, DIALLED, RINGING, CALL_TIME, APPS, APP_OF, MESSAGES, PID, NAME_OF,
       UI, ON_AC, CHARGE, CHARGING, SHOWCASE, AWAY, LOCKED, DARK, AGENT, FULL_PAGE, FRONT, TURNED, OPEN, NOW_APP, BARLESS, BAR_WAY, HOOKS,
       REVEAL = HOOKS, DISMISS, PAGE_ON, PAGE_OFF, COUNT };
static struct { char kind; const char *cls, *sel, *types; SEL name; Class owner; Method method; IMP apple; } need[COUNT] = {
    { '+', "SBMediaController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "_nowPlayingInfo", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "isPlaying", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "togglePlayPause", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "changeTrack:", "c12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBMediaController", "isRingerMuted", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBTelephonyManager", "sharedTelephonyManager", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "activeCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "heldCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "outgoingCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "incomingCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "inCallDuration", "d8@0:4", 0, 0, 0, 0 },
    { '+', "SBApplicationController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplicationController", "applicationWithDisplayIdentifier:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBApplication", "scheduledLocalNotifications", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "pid", "i8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "displayIdentifier", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBUIController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "isOnAC", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "batteryCapacityAsPercentage", "i8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "isBatteryCharging", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "isShowcaseShowing", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isLocked", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isDimmed", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBUserAgent", "sharedUserAgent", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBUserAgent", "alertIsActive", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SpringBoard", "_accessibilityFrontMostApplication", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SpringBoard", "activeInterfaceOrientation", "i8@0:4", 0, 0, 0, 0 },
    { '-', "SpringBoard", "launchApplicationWithIdentifier:suspended:", "c16@0:4@8c12", 0, 0, 0, 0 },
    { '-', "SBMediaController", "nowPlayingApplication", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "statusBarHidden", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "statusBarOrientation", "i8@0:4", 0, 0, 0, 0 },
    /* replaced when it is switched on, only to look again */
    { '-', "SBUIController", "_activateSwitcher:fromSystemGesture:", "c20@0:4d8c16", 0, 0, 0, 0 },
    { '-', "SBUIController", "_dismissShowcase:unhost:completionBlock:", "v24@0:4d8c16@?20", 0, 0, 0, 0 },
    { '-', "SBWorkspace", "alertManager:didActivateAlert:overAlerts:", "v20@0:4@8@12@16", 0, 0, 0, 0 },
    { '-', "SBWorkspace", "alertManager:didDeactivateAlert:overAlerts:", "v20@0:4@8@12@16", 0, 0, 0, 0 },
};
#define SHARED(i) SEND(id)((id)need[i].owner, need[i].name)
#define GET(i, o) SEND(id)((o), need[i].name)
#define NUM(i, o) SEND(int)((o), need[i].name)
#define IS(i, o) ((NUM(i, o) & 0xff) != 0)
static id board(void) { return SEND(id)(K("UIApplication"), S("sharedApplication")); }

/* ---- places: pixels, x from the left edge of the shape ---- */
#define COLUMN 1.5f                                     /* a point across and down */
#define ROW (5 / 3.0f)
#define TOP ROW                                         /* ISLAND_TOP on a whole row */
static float column(float x) { return roundf(x / COLUMN) * COLUMN; }
static float row(float y) { return roundf(y / ROW) * ROW; }
#define SIZE(rows) ((rows) / 0.42f)                     /* the font size of digits so many rows high */
enum { CABLE_WIDE = ISLAND_WIDE, PHONES_WIDE = 78, SOUND_WIDE = 78 };        /* the notices: 78 = 52 points, two signs only; "100%" needs the whole width */
enum { LARGE_W = 468, LARGE_H = 180, LARGE_ROUND = 42, DOT = ISLAND_HIGH, INSET = 9, SIGN_END = 11, BAR = 34,  /* 34 = 20 points */
       SMALL_ART = ISLAND_HIGH - 6, SIGN = ISLAND_HIGH - 10, DIGITS = 8 /* rows */, LEVEL = ISLAND_HIGH - 10, LEVEL_W = 4, LEVEL_STEP = 6, BIG_ART = 66, WORDS_W = 285, WORDS_H = 60, LINE_X = 78, LINE_W = 312, LINE_Y = 114, KEYS_Y = 145, KEY_W = 48 };
static const float KEY_X[3] = { 135, 234, 333 };        /* middles */
#define LINE_HIGH (4 * ROW)
static const float GROW = 0.5f, LIVES = 6, PAUSED = 10, SHORT = 3, HOLD = 0.35f;        /* seconds */

enum state { NONE, REST, MUSIC, CALL, TIMER, NOTICE, LARGE, STATES };
enum group { G_MUSIC, G_TIME, G_NOTICE, G_LARGE, GROUPS };
static const struct { int w, h, round, group; } form[STATES] = {
    { DOT, ISLAND_HIGH, ISLAND_HIGH / 2, -1 }, { 72, ISLAND_HIGH, ISLAND_HIGH / 2, -1 },     /* the pill at rest: 48 points, it grows when something comes */
    { ISLAND_WIDE, ISLAND_HIGH, ISLAND_HIGH / 2, G_MUSIC }, { ISLAND_WIDE, ISLAND_HIGH, ISLAND_HIGH / 2, G_TIME },
    { ISLAND_WIDE, ISLAND_HIGH, ISLAND_HIGH / 2, G_TIME }, { ISLAND_WIDE, ISLAND_HIGH, ISLAND_HIGH / 2, G_NOTICE }, { LARGE_W, LARGE_H, LARGE_ROUND, G_LARGE } };

enum colour { WHITE, GREEN, ORANGE, GREY, RED, COLOURS };
static const float rgb_of[COLOURS][3] = { { 1, 1, 1 }, { 48 / 255.0f, 209 / 255.0f, 88 / 255.0f }, { 1, 159 / 255.0f, 10 / 255.0f }, { 152 / 255.0f, 152 / 255.0f, 157 / 255.0f },
    { 1, 69 / 255.0f, 58 / 255.0f } };

/* ---- what is known, main thread ---- */
static int on, hooked, always;
static struct { CFStringRef title, artist; CFTypeRef art; int number, playing; double at, then, rate, length, stopped; } song;        /* number 0 = none; at = position at the time then */
static CGImageRef cover, dot, words;                    /* of this song; 0 = not ready or none */
static float tint[3] = { 1, 1, 1 };
static CGImageRef note;                                 /* the next or present notice */
static int note_wide = ISLAND_WIDE;
static double note_end, timer_end, call_since;
static int calling, on_cable, muted;                    /* calling: 1 = with a time, 2 = without */
static double cable_since;
static uint64_t bar_state;
static int bar_token = -1, on_token = -1, keys_token = -1;

/* ---- pictures ---- */
static void make_space(void *to) { *(CGColorSpaceRef *)to = CGColorSpaceCreateDeviceRGB(); }
static CGColorSpaceRef rgb(void)
{
    static CGColorSpaceRef c;
    static dispatch_once_t once;

    dispatch_once_f(&once, &c, make_space);             /* from two threads */
    return c;
}

static CGContextRef canvas(int w, int h)
{
    float columns = roundf(w / COLUMN), rows = roundf(h / ROW);
    CGContextRef c = CGBitmapContextCreate(0, (size_t)columns, (size_t)rows, 8, (size_t)columns * 4, rgb(), (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);

    if (c)
        CGContextScaleCTM(c, columns / w, rows / h);
    return c;
}
static CGImageRef finish(CGContextRef c)
{
    CGImageRef i = CGBitmapContextCreateImage(c);

    CGContextRelease(c);
    return i;
}
static void fill(CGContextRef c, int colour, float a) { CGContextSetRGBFillColor(c, rgb_of[colour][0], rgb_of[colour][1], rgb_of[colour][2], a); }

/* a path, y upwards */
static void round_box(CGContextRef c, float x, float y, float w, float h, float r)
{
    CGContextMoveToPoint(c, x + r, y);
    CGContextAddArcToPoint(c, x + w, y, x + w, y + h, r);
    CGContextAddArcToPoint(c, x + w, y + h, x, y + h, r);
    CGContextAddArcToPoint(c, x, y + h, x, y, r);
    CGContextAddArcToPoint(c, x, y, x + w, y, r);
    CGContextClosePath(c);
}

/* the cover with its round corners in it, so no layer has to clip. No cover: a note on grey */
static CGImageRef art(CGImageRef from, int n, float r)
{
    CGContextRef c = canvas(n, n);

    if (!c)
        return 0;
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    round_box(c, 0, 0, n, n, r);
    CGContextClip(c);
    if (from)
        CGContextDrawImage(c, CGRectMake(0, 0, n, n), from);
    else {
        float u = n / 20.0f;

        CGContextSetRGBFillColor(c, 0.27f, 0.27f, 0.29f, 1);
        CGContextFillRect(c, CGRectMake(0, 0, n, n));
        fill(c, WHITE, 0.9f);
        CGContextFillEllipseInRect(c, CGRectMake(4.6f * u, 4 * u, 4.6f * u, 3.8f * u));
        CGContextFillEllipseInRect(c, CGRectMake(11 * u, 5.2f * u, 4.6f * u, 3.8f * u));
        CGContextFillRect(c, CGRectMake(8 * u, 6 * u, 1.2f * u, 9 * u));
        CGContextFillRect(c, CGRectMake(14.4f * u, 7.2f * u, 1.2f * u, 9 * u));
        CGContextMoveToPoint(c, 8 * u, 15.4f * u);
        CGContextAddLineToPoint(c, 15.6f * u, 16.8f * u);
        CGContextAddLineToPoint(c, 15.6f * u, 14 * u);
        CGContextAddLineToPoint(c, 8 * u, 12.6f * u);
        CGContextFillPath(c);
    }
    return finish(c);
}

/* the middle colour of the cover, light enough to stand on black */
static void tint_of(CGImageRef from, float out[3])
{
    unsigned char p[4] = { 255, 255, 255, 255 };
    CGContextRef c = CGBitmapContextCreate(p, 1, 1, 8, 4, rgb(), (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    float most, grey;
    int i;

    out[0] = out[1] = out[2] = 1;
    if (!from || !c) {
        if (c)
            CGContextRelease(c);
        return;
    }
    CGContextSetInterpolationQuality(c, kCGInterpolationMedium);
    CGContextDrawImage(c, CGRectMake(0, 0, 1, 1), from);
    CGContextRelease(c);
    for (i = 0; i < 3; i++)
        out[i] = p[2 - i] / 255.0f;
    most = fmaxf(out[0], fmaxf(out[1], out[2]));
    if (most < 0.04f) {
        out[0] = out[1] = out[2] = 1;
        return;
    }
    grey = (out[0] + out[1] + out[2]) / 3 / most;
    for (i = 0; i < 3; i++) {
        float v = grey + (out[i] / most - grey) * 1.4f; /* a middle colour is pale */

        out[i] = 0.35f + 0.65f * (v < 0 ? 0 : v > 1 ? 1 : v);
    }
}

/* one line of text by UIKit, for every script, in points like every label of the phone. x, y from the upper left corner, points; way: 0 left, 2 right. "..." when it is too long */
static void line_of(CGContextRef c, int high, CFStringRef t, const char *font, float size, int colour, Box in, int way)
{
    id f = SEND(id, float)(K("UIFont"), S(font), size);

    CGContextSaveGState(c);
    CGContextTranslateCTM(c, 0, high);
    CGContextScaleCTM(c, COLUMN, -ROW);
    fill(c, colour, 1);
    UIGraphicsPushContext(c);
    (void)STRET(Extent, Box, id, int, int)((id)t, S("drawInRect:withFont:lineBreakMode:alignment:"), in, f, 4, way);
    UIGraphicsPopContext();
    CGContextRestoreGState(c);
}
#define BOLD "boldSystemFontOfSize:"
#define PLAIN "systemFontOfSize:"

/* what we write ourselves: digits : - % in Helvetica Bold, every letter begins on a whole column. c = 0: only the width */
static float letters(CGContextRef c, float x, int base, int rows, const char *t)
{
    const float from = x;

    for (; *t; t++) {
        if (c) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            CGContextSelectFont(c, "Helvetica-Bold", SIZE(rows), kCGEncodingMacRoman);
            CGContextShowTextAtPoint(c, x, base * ROW, t, 1);
#pragma clang diagnostic pop
        }
        x += column((*t == ':' || *t == '-' ? 0.333f : *t == '%' ? 0.889f : 0.556f) * SIZE(rows));
    }
    return x - from;
}

static void phone(CGContextRef c, float x, float y, float n)     /* a receiver, lying in the corner of its square */
{
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, x + n / 2, y + n / 2);
    CGContextRotateCTM(c, 2.356f);
    CGContextScaleCTM(c, n / 16, n / 16);
    CGContextTranslateCTM(c, 0, 1.5f);
    round_box(c, -9, -5, 5.6f, 6.4f, 1.7f);
    round_box(c, 3.4f, -5, 5.6f, 6.4f, 1.7f);
    CGContextFillPath(c);
    CGContextMoveToPoint(c, -9, -0.5f);
    CGContextAddCurveToPoint(c, -8, 5, 8, 5, 9, -0.5f);
    CGContextAddLineToPoint(c, 4.5f, -0.5f);
    CGContextAddCurveToPoint(c, 3.5f, 1.2f, -3.5f, 1.2f, -4.5f, -0.5f);
    CGContextFillPath(c);
    CGContextRestoreGState(c);
}

static void watch(CGContextRef c, float x, float y, float n)
{
    CGContextSetRGBStrokeColor(c, rgb_of[ORANGE][0], rgb_of[ORANGE][1], rgb_of[ORANGE][2], 1);
    CGContextSetLineWidth(c, 2);
    CGContextStrokeEllipseInRect(c, CGRectMake(x + 1, y + 1, n - 2, n - 2));
    CGContextMoveToPoint(c, x + n / 2, y + n - 4);
    CGContextAddLineToPoint(c, x + n / 2, y + n / 2);
    CGContextAddLineToPoint(c, x + n - 5, y + n / 2);
    CGContextStrokePath(c);
}

/* the signs of the notices, in a square of 18 parts */
enum sign { BOLT, PHONES, BELL, TICK, CROSS };
static void sign(CGContextRef c, enum sign which, int colour, float x, float y, float n)
{
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, x, y);
    CGContextScaleCTM(c, n / 18, n / 18);
    fill(c, colour, 1);
    CGContextSetRGBStrokeColor(c, rgb_of[colour][0], rgb_of[colour][1], rgb_of[colour][2], 1);
    CGContextSetLineWidth(c, which == PHONES ? 1.8f : 2.4f);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    if (which == BOLT) {
        static const CGPoint p[6] = { { 10.8f, 17.5f }, { 3.6f, 7.8f }, { 8.2f, 7.8f }, { 7.2f, 0.5f }, { 14.4f, 10.2f }, { 9.8f, 10.2f } };

        CGContextAddLines(c, p, 6);
        CGContextFillPath(c);
    } else if (which == PHONES) {
        CGContextMoveToPoint(c, 2.2f, 7);
        CGContextAddLineToPoint(c, 2.2f, 9);
        CGContextAddArc(c, 9, 9, 6.8f, 3.14159f, 0, 1);
        CGContextAddLineToPoint(c, 15.8f, 7);
        CGContextStrokePath(c);
        round_box(c, 1.3f, 1.5f, 4.2f, 7, 1.6f);
        round_box(c, 12.5f, 1.5f, 4.2f, 7, 1.6f);
        CGContextFillPath(c);
    } else if (which == BELL) {
        CGContextMoveToPoint(c, 2.4f, 4.4f);
        CGContextAddCurveToPoint(c, 4.6f, 6.2f, 4.4f, 8, 4.4f, 11);
        CGContextAddCurveToPoint(c, 4.4f, 18.4f, 13.6f, 18.4f, 13.6f, 11);
        CGContextAddCurveToPoint(c, 13.6f, 8, 13.4f, 6.2f, 15.6f, 4.4f);
        CGContextFillPath(c);
        CGContextFillEllipseInRect(c, CGRectMake(7, 0.8f, 4, 2.8f));
    } else if (which == TICK) {
        static const CGPoint p[3] = { { 3, 8.6f }, { 7.2f, 4.2f }, { 15, 13.6f } };

        CGContextAddLines(c, p, 3);
        CGContextStrokePath(c);
    } else {
        static const CGPoint p[4] = { { 4, 4 }, { 14, 14 }, { 4, 14 }, { 14, 4 } };

        CGContextStrokeLineSegments(c, p, 4);
    }
    CGContextRestoreGState(c);
}

/* 0 back, 1 play, 2 next, 3 pause; KEY_W x 40 */
static CGImageRef key_picture(int which)
{
    CGContextRef c = canvas(KEY_W, 40);
    float m = KEY_W / 2.0f;
    int i;

    if (!c)
        return 0;
    fill(c, WHITE, 1);
    if (which == 3) {
        round_box(c, m - 7 * COLUMN, 3 * ROW, 5 * COLUMN, 18 * ROW, 2);
        round_box(c, m + 2 * COLUMN, 3 * ROW, 5 * COLUMN, 18 * ROW, 2);
    } else if (which == 1) {
        CGContextMoveToPoint(c, m - 9, 5);
        CGContextAddLineToPoint(c, m + 15, 20);
        CGContextAddLineToPoint(c, m - 9, 35);
    } else
        for (i = 0; i < 2; i++) {
            float way = which ? 1 : -1, x = m + way * (i ? 0 : 15);

            CGContextMoveToPoint(c, x, 20);
            CGContextAddLineToPoint(c, x - way * 15, 9);
            CGContextAddLineToPoint(c, x - way * 15, 31);
            CGContextClosePath(c);
        }
    CGContextFillPath(c);
    return finish(c);
}

/* ---- pictures that take time: on the queue ---- */
enum saying { SAY_CHARGING, SAY_CONNECTED, SAY_SILENT, SAY_SOUND };
typedef struct {
    int number;                                         /* of the song; 0 = a notice */
    CFStringRef title, artist;
    CFTypeRef art;
    int kind, percent, wide;                            /* of the notice; percent with the bolt only */
    CGImageRef cover, dot, words;
    float tint[3];
} Job;
static dispatch_queue_t queue;

static void take(void *job);

static void make(void *job)
{
    Job *j = job;
    id pool = SEND(id)(SEND(id)(K("NSAutoreleasePool"), S("alloc")), S("init"));
    CGContextRef c;

    if (j->number) {
        id i = j->art ? SEND(id, CFTypeRef)(K("UIImage"), S("imageWithData:"), j->art) : 0;
        CGImageRef from = i ? SEND(CGImageRef)(i, S("CGImage")) : 0;

        j->cover = art(from, BIG_ART, 12);
        j->dot = art(j->cover && from ? j->cover : 0, SMALL_ART, 7);
        tint_of(from ? j->cover : 0, j->tint);
        if ((c = canvas(WORDS_W, WORDS_H))) {
            line_of(c, WORDS_H, j->title, BOLD, 14, WHITE, (Box){ 0, j->artist ? 1 : 9, WORDS_W / COLUMN, 18 }, 0);
            if (j->artist)
                line_of(c, WORDS_H, j->artist, PLAIN, 12, GREY, (Box){ 0, 19, WORDS_W / COLUMN, 16 }, 0);
            j->words = finish(c);
        }
    } else if ((c = canvas(j->wide, ISLAND_HIGH))) {
        float y = (ISLAND_HIGH - SIGN) / 2.0f, end = j->wide - INSET;

        if (j->kind == SAY_CHARGING) {
            char t[8];

            (void)snprintf(t, sizeof t, "%d%%", j->percent);
            sign(c, BOLT, GREEN, INSET, y, SIGN);
            (void)letters(c, end - letters(0, 0, 0, DIGITS, t), 5, DIGITS, t);          /* rows 5 to 13 of 18 */
        } else {
            sign(c, j->kind == SAY_CONNECTED ? PHONES : BELL, WHITE, SIGN_END, y, SIGN);
            sign(c, j->kind == SAY_SILENT ? CROSS : TICK, j->kind == SAY_SILENT ? RED : GREEN, j->wide - SIGN_END - SIGN, y, SIGN);
        }
        j->words = finish(c);
    }
    SEND(void)(pool, S("drain"));
    dispatch_async_f(dispatch_get_main_queue(), j, take);
}

static void drop(CFTypeRef v)
{
    if (v)
        CFRelease(v);
}
static void swap_in(CGImageRef *old, CGImageRef new_)
{
    CGImageRelease(*old);
    *old = new_;
}

/* takes over title and artist */
static void order(int number, CFStringRef title, CFStringRef artist, CFTypeRef data, enum saying kind, int percent)
{
    Job *j = calloc(1, sizeof *j);

    if (!queue && (queue = dispatch_queue_create("org.htcleo.island", 0)))
        dispatch_set_target_queue(queue, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0));
    if (!j || !queue || (number && !title)) {
        free(j);
        drop(title);
        drop(artist);
        return;
    }
    j->number = number;
    j->title = title;
    j->artist = artist;
    j->art = data ? CFRetain(data) : 0;
    j->kind = kind;
    j->percent = percent;
    j->wide = kind == SAY_CHARGING ? CABLE_WIDE : kind == SAY_CONNECTED ? PHONES_WIDE : SOUND_WIDE;
    dispatch_async_f(queue, j, make);
}

/* ---- layers ---- */
static id window, root, body, shape, group[GROUPS], glyph, notice_layer, cover_layer, dot_layer, words_layer, line_back, line_done, keys[3];
static id bar_layer[2][5];                              /* small, large */
static CGImageRef plain;                                /* a note, until the cover of the song is made */
static CGImageRef key_image[4], glyph_image[2], digit[COLOURS][2][12];  /* 0-9 : -, large and with hours */
enum { MAX_DIGITS = 8, DIGIT_W = 15, DIGIT_H = 20 };   /* 10 columns, 12 rows; the digits stand on the 3rd row from below */
/* base: the row the digits stand on, from above; size and tight: their height in rows */
struct digits { id at[MAX_DIGITS]; char now[MAX_DIGITS + 1]; float x; int base, right, colour, size, tight; };
static struct digits clock_, gone_, left_;
static enum state state;
static double settle;                                   /* the window gets its size, or goes, when the movement is over */

static void begin(void)
{
    SEND(void)(K("CATransaction"), S("begin"));
    SEND(void, BOOL)(K("CATransaction"), S("setDisableActions:"), 1);
}
static void commit(void) { SEND(void)(K("CATransaction"), S("commit")); }
static void put(id l, CGImageRef i) { SEND(void, id)(l, S("setContents:"), (id)i); }
static void alpha(id l, float a) { SEND(void, float)(l, S("setOpacity:"), a); }
static void paint(id l, float r, float g, float b, float a)
{
    CGFloat v[4] = { r, g, b, a };
    CGColorRef c = CGColorCreate(rgb(), v);

    SEND(void, CGColorRef)(l, S("setBackgroundColor:"), c);
    CGColorRelease(c);
}

/* ax, ay of it at x, y; belongs to `in`. Size and corner are moved to whole points */
static id layer(id in, float x, float y, float w, float h, float ax, float ay)
{
    id l = SEND(id)(K("CALayer"), S("layer"));

    w = column(w);
    h = row(h);
    x = column(x - ax * w) + ax * w;
    y = row(y - ay * h) + ay * h;
    SEND(void, Spot)(l, S("setAnchorPoint:"), (Spot){ ax, ay });
    SEND(void, Box)(l, S("setBounds:"), (Box){ 0, 0, w, h });
    SEND(void, Spot)(l, S("setPosition:"), (Spot){ x, y });
    SEND(void, id)(in, S("addSublayer:"), l);
    return l;
}

static CFArrayRef numbers(const float *v, int n)
{
    CFMutableArrayRef a = CFArrayCreateMutable(0, n, &kCFTypeArrayCallBacks);
    int i;

    for (i = 0; i < n; i++) {
        CFNumberRef x = CFNumberCreate(0, kCFNumberFloatType, &v[i]);

        CFArrayAppendValue(a, x);
        CFRelease(x);
    }
    return a;
}

/* values in equal parts of `took` seconds. back_ = there and back for ever */
static void run(id l, CFStringRef path, const float *v, const float *at, int n, double took, int back_)
{
    id a = SEND(id, CFStringRef)(K("CAKeyframeAnimation"), S("animationWithKeyPath:"), path);
    CFArrayRef list = numbers(v, n);

    SEND(void, CFArrayRef)(a, S("setValues:"), list);
    CFRelease(list);
    if (at) {
        list = numbers(at, n);
        SEND(void, CFArrayRef)(a, S("setKeyTimes:"), list);
        CFRelease(list);
    }
    SEND(void, double)(a, S("setDuration:"), took);
    if (took > 5)
        SEND(void, double)(a, S("setFrameInterval:"), 0.2);      /* the line of the song: about one pixel in a second */
    if (back_) {
        SEND(void, float)(a, S("setRepeatCount:"), 1e9f);
        SEND(void, BOOL)(a, S("setAutoreverses:"), 1);
        SEND(void, double)(a, S("setFrameInterval:"), 0.05);     /* 20 pictures a second: each one makes the render server compose the screen again */
    }
    SEND(void, id, CFStringRef)(l, S("addAnimation:forKey:"), a, path);
}
static void halt(id l, CFStringRef path) { SEND(void, CFStringRef)(l, S("removeAnimationForKey:"), path); }

/* like something on a spring: a little too far, then back. The way is counted here once, the render server only follows it */
enum { STEPS = 24 };
static void spring(id l, CFStringRef path, float from, float to)
{
    static float way[STEPS];
    float v[STEPS];
    int i;

    if (way[STEPS - 1] < 0.5f)
        for (i = 0; i < STEPS; i++) {
            float t = GROW * i / (STEPS - 1), w = 6.2832f / 0.40f, z = 0.78f, d = w * sqrtf(1 - z * z);

            way[i] = i == STEPS - 1 ? 1 : 1 - expf(-z * w * t) * (cosf(d * t) + z * w / d * sinf(d * t));
        }
    if (fabsf(from - to) < 0.001f)
        return;
    for (i = 0; i < STEPS; i++)
        v[i] = from + (to - from) * way[i];
    run(l, path, v, 0, STEPS, GROW, 0);
}

/* ---- digits ---- */
static int digit_index(char c) { return c == ':' ? 10 : c == '-' ? 11 : c - '0'; }

static CGImageRef digit_picture(int colour, char ch, int size, int tight)
{
    CGImageRef *i = &digit[colour][tight][digit_index(ch)];
    CGContextRef c;

    if (!*i && (c = canvas(DIGIT_W, DIGIT_H))) {
        const char t[2] = { ch, 0 };

        fill(c, colour, 1);
        (void)letters(c, 0, 3, size, t);
        *i = finish(c);
    }
    return *i;
}

/* only what is different is touched */
static void write_digits(struct digits *d, id in, const char *t, int colour)
{
    int i, n = (int)strlen(t);
    int tight = n > 5 && d->tight, size = tight ? d->tight : d->size;
    float x = d->x, y = (d->base - 9 - (tight ? 1 : 0)) * ROW;      /* smaller ones: still in the middle */

    if (n > MAX_DIGITS || (!strcmp(t, d->now) && colour == d->colour))
        return;
    if (d->right)
        x -= letters(0, 0, 0, size, t);
    for (i = 0; i < MAX_DIGITS; i++) {
        CGImageRef p = i < n ? digit_picture(colour, t[i], size, tight) : 0;

        if (!d->at[i]) {
            if (i >= n)
                break;
            d->at[i] = layer(in, 0, 0, DIGIT_W, DIGIT_H, 0, 0);
        }
        if (p) {
            const char one[2] = { t[i], 0 };

            SEND(void, Spot)(d->at[i], S("setPosition:"), (Spot){ x, y });
            x += letters(0, 0, 0, size, one);
        }
        put(d->at[i], p);
    }
    (void)strlcpy(d->now, t, sizeof d->now);
    d->colour = colour;
}

static void time_text(char *t, size_t n, double seconds, const char *before)
{
    int s = seconds > 0 ? (int)seconds : 0;

    if (s > 359999)
        s = 359999;
    if (s >= 3600)
        (void)snprintf(t, n, "%s%d:%02d:%02d", s >= 36000 ? "" : before, s / 3600, s / 60 % 60, s % 60);
    else
        (void)snprintf(t, n, "%s%d:%02d", before, s / 60, s % 60);
}

/* ---- the window ---- */
static void think(void);
static void touched(id self, SEL name, id touches, id event);
static void dragged(id self, SEL name, id touches, id event);
static void lifted(id self, SEL name, id touches, id event);
static void lost(id self, SEL name, id touches, id event);
static signed char never(id self, SEL name) { (void)self, (void)name; return 0; }
static signed char stays(id self, SEL name, int way) { (void)self, (void)name; return way == 1; }

static void size_window(int w, int h)
{
    float x = (320 - w / 1.5f) / 2;

    SEND(void, Box)(window, S("setFrame:"), (Box){ x, 0, w / 1.5f, roundf((h == ISLAND_HIGH ? BAR : TOP + h) * 0.6f) });
    SEND(void, Spot)(root, S("setPosition:"), (Spot){ w / 3.0f, TOP * 0.6f });
}

static int build(void)
{
    static const Turn pixels = { { 1 / 1.5f, 0, 0, 0, 0, 0.6f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };
    CGContextRef c;
    Class k;
    int i, g;

    if (window)
        return 1;
    if (!(k = (Class)objc_getClass("LeoIslandWindow"))) {
        if (!(k = objc_allocateClassPair((Class)objc_getClass("UIWindow"), "LeoIslandWindow", 0)))
            return 0;
        (void)class_addMethod(k, S("touchesBegan:withEvent:"), (IMP)touched, "v16@0:4@8@12");
        (void)class_addMethod(k, S("touchesMoved:withEvent:"), (IMP)dragged, "v16@0:4@8@12");
        (void)class_addMethod(k, S("touchesEnded:withEvent:"), (IMP)lifted, "v16@0:4@8@12");
        (void)class_addMethod(k, S("touchesCancelled:withEvent:"), (IMP)lost, "v16@0:4@8@12");
        (void)class_addMethod(k, S("_canBecomeKeyWindow"), (IMP)never, "c8@0:4");               /* the keyboard stays with the app */
        (void)class_addMethod(k, S("_shouldAutorotateToInterfaceOrientation:"), (IMP)stays, "c12@0:4i8");
        objc_registerClassPair(k);
    }
    window = SEND(id, Box)(SEND(id)((id)k, S("alloc")), S("initWithFrame:"), (Box){ 128, 0, 64, 20 });
    if (!window)
        return 0;
    SEND(void, float)(window, S("setWindowLevel:"), 1040);      /* above every status bar (1000), below the notification centre (1049) and the lock screen (1050) */
    SEND(void, id)(window, S("setBackgroundColor:"), 0);
    SEND(void, BOOL)(window, S("setOpaque:"), 0);
    begin();
    root = layer(SEND(id)(window, S("layer")), 0, 0, 0, 0, 0, 0);
    SEND(void, Turn)(root, S("setTransform:"), pixels);
    /* whose touch it is, is decided by layers: by the frame of the window */
    SEND(void, BOOL)(SEND(id)(window, S("layer")), S("setHitTestsAsOpaque:"), 1);
    SEND(void, BOOL)(root, S("setAllowsHitTesting:"), 0);
    body = layer(root, 0, 0, 0, 0, 0, 0);
    shape = layer(body, 0, 0, DOT, ISLAND_HIGH, 0.5f, 0);
    paint(shape, 0, 0, 0, 1);
    for (g = 0; g < GROUPS; g++) {
        int w = g == G_LARGE ? LARGE_W : ISLAND_WIDE, h = g == G_LARGE ? LARGE_H : ISLAND_HIGH;

        group[g] = layer(body, 0, 0, w, h, 0.5f, 0);
        alpha(group[g], 0);
    }
    dot_layer = layer(group[G_MUSIC], 7, (ISLAND_HIGH - SMALL_ART) / 2, SMALL_ART, SMALL_ART, 0, 0);
    glyph = layer(group[G_TIME], INSET - 1, (ISLAND_HIGH - SIGN) / 2, SIGN, SIGN, 0, 0);
    notice_layer = layer(group[G_NOTICE], ISLAND_WIDE / 2, 0, ISLAND_WIDE, ISLAND_HIGH, 0.5f, 0);
    cover_layer = layer(group[G_LARGE], 26, 22, BIG_ART, BIG_ART, 0, 0);
    words_layer = layer(group[G_LARGE], 108, 25, WORDS_W, WORDS_H, 0, 0);
    line_back = layer(group[G_LARGE], LINE_X, LINE_Y, LINE_W, LINE_HIGH, 0, 0.5f);
    paint(line_back, 0.27f, 0.27f, 0.29f, 1);
    line_done = layer(group[G_LARGE], LINE_X, LINE_Y, 0, LINE_HIGH, 0, 0.5f);
    paint(line_done, 1, 1, 1, 1);
    SEND(void, float)(line_back, S("setCornerRadius:"), 3);
    SEND(void, float)(line_done, S("setCornerRadius:"), 3);
    plain = art(0, SMALL_ART, 7);
    for (i = 0; i < 4; i++)
        key_image[i] = key_picture(i);
    for (i = 0; i < 3; i++) {
        keys[i] = layer(group[G_LARGE], KEY_X[i], KEYS_Y, KEY_W, 40, 0.5f, 0.5f);
        put(keys[i], key_image[i]);
    }
    for (i = 0; i < 5; i++) {
        bar_layer[0][i] = layer(group[G_MUSIC], ISLAND_WIDE - INSET - LEVEL_W / 2.0f - LEVEL_STEP * (4 - i), ISLAND_HIGH / 2, LEVEL_W, LEVEL, 0.5f, 0.5f);
        bar_layer[1][i] = layer(group[G_LARGE], 410 + 7.5f * i, 55, 4, 28, 0.5f, 0.5f);
        SEND(void, float)(bar_layer[0][i], S("setCornerRadius:"), LEVEL_W / 2.0f);
        SEND(void, float)(bar_layer[1][i], S("setCornerRadius:"), 2);
    }
    for (i = 0; i < 2; i++)
        if ((c = canvas(SIGN, SIGN))) {
            fill(c, GREEN, 1);
            if (i)
                watch(c, 1, 1, SIGN - 2);
            else
                phone(c, 1, 1, SIGN - 2);
            glyph_image[i] = finish(c);
        }
    clock_ = (struct digits){ { 0 }, "", ISLAND_WIDE - INSET, 13, 1, -1, DIGITS, 6 };
    gone_ = (struct digits){ { 0 }, "", 25.5f, 71, 0, -1, 6, 0 };
    left_ = (struct digits){ { 0 }, "", LARGE_W - 25.5f, 71, 1, -1, 6, 0 };
    commit();
    return 1;
}

/* ---- what stands in it ---- */
static const float rest[5] = { 0.35f, 0.6f, 0.8f, 0.5f, 0.3f };
static int dancing = -1;                                /* the set of bars that moves */

static void dance(int which)                            /* -1 = none */
{
    static const float low[5] = { 0.25f, 0.4f, 0.3f, 0.35f, 0.2f }, high[5] = { 0.7f, 1, 0.85f, 1, 0.65f };
    static const double took[5] = { 0.43, 0.35, 0.51, 0.39, 0.47 };
    int i, k;

    if (which == dancing)
        return;
    for (k = 0; k < 2; k++)
        for (i = 0; i < 5; i++) {
            if (k == dancing) {                         /* from where it is seen to its rest */
                id seen = SEND(id)(bar_layer[k][i], S("presentationLayer"));
                CFTypeRef n = seen ? (CFTypeRef)SEND(id, CFStringRef)(seen, S("valueForKeyPath:"), CFSTR("transform.scale.y")) : 0;
                float v[2] = { rest[i], rest[i] };

                if (n && CFGetTypeID(n) == CFNumberGetTypeID())
                    (void)CFNumberGetValue((CFNumberRef)n, kCFNumberFloatType, v);
                run(bar_layer[k][i], CFSTR("transform.scale.y"), v, 0, 2, 0.25, 0);
            }
            if (k == which) {
                float v[4] = { rest[i], high[i], low[i], (high[i] + low[i]) / 2 };

                run(bar_layer[k][i], CFSTR("transform.scale.y"), v, 0, 4, took[i] * 2, 1);
            }
        }
    dancing = which;
}

static double position(double now)
{
    double at = song.at + (song.playing ? (now - song.then) * song.rate : 0);

    return at < 0 ? 0 : song.length > 0 && at > song.length ? song.length : at;
}

/* the line fills by itself until the end of the song; set again only when the player says something new */
static void set_line(double now)
{
    double at = position(now);
    float from = song.length > 0 ? (float)(at / song.length) * LINE_W : 0, v[2] = { from, LINE_W };
    int runs = state == LARGE && song.playing && song.length > at + 0.2;

    halt(line_done, CFSTR("bounds.size.width"));
    SEND(void, Box)(line_done, S("setBounds:"), (Box){ 0, 0, runs ? LINE_W : from, LINE_HIGH });
    if (runs)
        run(line_done, CFSTR("bounds.size.width"), v, 0, 2, (song.length - at) / song.rate, 0);
}

static void song_pictures(void)
{
    int k, i;

    put(cover_layer, cover);
    put(dot_layer, dot ? dot : plain);
    put(words_layer, words);
    for (k = 0; k < 2; k++)
        for (i = 0; i < 5; i++) {
            Turn t = { { 1, 0, 0, 0, 0, rest[i], 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };

            paint(bar_layer[k][i], tint[0], tint[1], tint[2], 1);
            SEND(void, Turn)(bar_layer[k][i], S("setTransform:"), t);
        }
}

static void show_note(void)
{
    put(notice_layer, note);
    SEND(void, Box)(notice_layer, S("setBounds:"), (Box){ 0, 0, note_wide, ISLAND_HIGH });
}

static void take(void *job)
{
    Job *j = job;

    if (!on || (j->number && j->number != song.number)) {
        CGImageRelease(j->cover);
        CGImageRelease(j->dot);
        CGImageRelease(j->words);
    } else if (j->number) {
        swap_in(&cover, j->cover);
        swap_in(&dot, j->dot);
        swap_in(&words, j->words);
        memcpy(tint, j->tint, sizeof tint);
        if (window) {
            begin();
            song_pictures();
            commit();
        }
        think();
    } else if (j->words) {
        swap_in(&note, j->words);
        note_wide = j->wide;
        note_end = CFAbsoluteTimeGetCurrent() + SHORT;
        if (window) {
            begin();
            show_note();
            commit();
        }
        think();
    }
    drop(j->title);
    drop(j->artist);
    drop(j->art);
    free(j);
}

/* from one form to another. Every value is set to its end at once; the animations go from where things are seen now */
static int seen_wide, down;                             /* down: a finger is on it */
static void let_go(void);
static int wide_of(enum state s) { return s == NOTICE ? note_wide : form[s].w; }

static void go(enum state to)
{
    enum state was = state;
    int w0 = was == NONE ? DOT : seen_wide, w1 = wide_of(to);
    int gone = was == NONE ? -1 : form[was].group, comes = to == NONE ? -1 : form[to].group, g;
    id seen = was == NONE ? 0 : SEND(id)(shape, S("presentationLayer"));
    Box b = seen ? STRET(Box)(seen, S("bounds")) : (Box){ 0, 0, w0, form[was].h };
    float r = seen ? SEND(float)(seen, S("cornerRadius")) : form[was].round;

    begin();
    state = to;
    if (was == NONE)
        SEND(void, BOOL)(window, S("setHidden:"), 0);
    if (to == REST && down > 0)                         /* what the finger was on is over */
        let_go();
    /* the pill at rest takes no touch: the status bar under it does */
    SEND(void, BOOL)(window, S("setUserInteractionEnabled:"), to != REST);
    SEND(void, BOOL)(SEND(id)(window, S("layer")), S("setAllowsHitTesting:"), to != REST);
    if (was == NONE || form[to].h > form[was].h || w1 > w0)
        size_window(w1, form[to].h);            /* larger at once, smaller when it is over */
    seen_wide = w1;
    settle = CFAbsoluteTimeGetCurrent() + GROW;
    SEND(void, Box)(shape, S("setBounds:"), (Box){ 0, 0, w1, form[to].h });
    SEND(void, float)(shape, S("setCornerRadius:"), form[to].round);
    spring(shape, CFSTR("bounds.size.width"), b.w, w1);
    spring(shape, CFSTR("bounds.size.height"), b.h, form[to].h);
    spring(shape, CFSTR("cornerRadius"), r, form[to].round);
    if (was == NONE || to == NONE) {
        static const float in[2] = { 0, 1 }, out[3] = { 1, 1, 0 }, late[3] = { 0, 0.5f, 1 };

        alpha(shape, to != NONE);
        run(shape, CFSTR("opacity"), to == NONE ? out : in, to == NONE ? late : 0, to == NONE ? 3 : 2, to == NONE ? 0.35 : 0.12, 0);
    }
    if (was != NONE && to == NOTICE && abs(w1 - w0) < 10) {     /* hardly anything grows then: a short swell says that there is something new */
        static const float swell[3] = { 1, 1.08f, 1 };

        run(body, CFSTR("transform.scale"), swell, 0, 3, 0.3, 0);
    }
    for (g = 0; g < GROUPS; g++) {
        float w = STRET(Box)(group[g], S("bounds")).w;

        if (g == comes && g != gone) {
            static const float v[3] = { 0, 0, 1 }, at[3] = { 0, 0.25f, 1 };

            alpha(group[g], 1);
            run(group[g], CFSTR("opacity"), v, at, 3, 0.32, 0);
            spring(group[g], CFSTR("transform.scale"), fminf(b.w / w, 1.6f), 1);        /* it grows with the shape, so nothing stands out of it */
        } else if (g == gone && g != comes) {
            static const float v[2] = { 1, 0 };

            alpha(group[g], 0);
            run(group[g], CFSTR("opacity"), v, 0, 2, 0.14, 0);
            spring(group[g], CFSTR("transform.scale"), 1, fminf(w1 / w, 1.6f));
        }
    }
    commit();
}

/* ---- may it be seen? ---- */
/* An app says how its bar is when it has become active, seconds after its start on this phone. Until then SpringBoard's own word counts: what the app said
 * the last time, or its Info.plist. An app that says nothing within 8 s has no library of ours: Apple's clock stands in this place, no island over it */
static CFMutableDictionaryRef speaks;                   /* identifier: true, or false = silent */
static CFStringRef guessed;                             /* the app in front that is waited for */
static double guess_end;

static void no_guess(void)
{
    if (guessed)
        CFRelease(guessed);
    guessed = 0;
    guess_end = 0;
}

static int guess(id front)
{
    CFStringRef name = (CFStringRef)GET(NAME_OF, front);
    double now = CFAbsoluteTimeGetCurrent();
    CFTypeRef known;

    if (!name)
        return 0;
    if (!speaks) {
        speaks = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(speaks, CFSTR("com.apple.mobileslideshow"), kCFBooleanFalse);
        CFDictionarySetValue(speaks, CFSTR("com.apple.camera"), kCFBooleanFalse);
    }
    known = CFDictionaryGetValue(speaks, name);
    if (known == kCFBooleanFalse) {
        no_guess();
        return 0;
    }
    if (known)
        no_guess();
    else if (!guessed || !CFEqual(guessed, name)) {
        no_guess();
        guessed = CFStringCreateCopy(0, name);
        guess_end = now + 8;
    } else if (now >= guess_end) {
        CFDictionarySetValue(speaks, name, kCFBooleanFalse);
        no_guess();
        return 0;
    }
    return !IS(BARLESS, front) && NUM(BAR_WAY, front) == 1;
}

static void has_said(id front)
{
    CFStringRef name = (CFStringRef)GET(NAME_OF, front);

    no_guess();
    if (name && speaks && CFDictionaryGetValue(speaks, name) != kCFBooleanTrue)
        CFDictionarySetValue(speaks, name, kCFBooleanTrue);
}

static int may_show(void)
{
    id app = board(), away = SHARED(AWAY), agent = SHARED(AGENT), ui = SHARED(UI), phone_ = SHARED(PHONE), front = app ? GET(FRONT, app) : 0;

    if (!app || !away || IS(LOCKED, away) || IS(DARK, away) || (agent && IS(FULL_PAGE, agent)) || (phone_ && IS(RINGING, phone_)) || (ui && IS(SHOWCASE, ui)))
        return 0;
    if (!front) {
        no_guess();
        return NUM(TURNED, app) == 1;
    }
    if (bar_state >> 8 == (uint64_t)(unsigned)NUM(PID, front)) {
        has_said(front);
        return !(bar_state & (BAR_HIDDEN | BAR_TURNED));
    }
    return guess(front);
}

/* Is a keyboard on the screen? UIKit keeps this state for every app: 1 when its keyboard comes, 0 when it goes or the app is left. Nobody is told of a
 * change, so it is asked once a second while the bars would move. An app that ended with its keyboard open leaves the 1 behind until the next
 * keyboard goes: on the home screen only SpringBoard's own keyboard counts. */
extern BOOL UIKeyboardAutomaticIsOnScreen(void);
static int keys_shown(void)
{
    id app = board();
    uint64_t is = 0;

    if (!app || !GET(FRONT, app))
        return UIKeyboardAutomaticIsOnScreen();
    return keys_token >= 0 && !notify_get_state(keys_token, &is) && (is & 1);
}

/* ---- one look at everything, one timer for the next change ---- */
static CFRunLoopTimerRef next;
static int large;
static double large_end;

static void no_timer(void)
{
    if (next) {
        CFRunLoopTimerInvalidate(next);
        CFRelease(next);
        next = 0;
    }
}

static void rang(CFRunLoopTimerRef t, void *o)
{
    (void)t, (void)o;
    think();
}

/* full seconds of a time that runs, seen from now */
static double to_next(double running) { return 1.005 - (running - floor(running)); }

static void think(void)
{
    double now = CFAbsoluteTimeGetCurrent(), wake = 1e9, d;
    enum state want = NONE;
    int music, shown;
    char t[MAX_DIGITS + 1];

    no_timer();
#define AFTER(x) do { double x_ = (x); if (x_ < wake) wake = x_; } while (0)
    if (!on)
        return;
    if (timer_end && timer_end <= now)
        timer_end = 0;
    music = song.number && (song.playing || (song.stopped && now < song.stopped + PAUSED) || (large && state == LARGE));
    shown = may_show();
    if (large && (!music || !shown || (!down && now >= large_end)))
        large = 0;
    if (shown)
        want = note && now < note_end ? NOTICE : large ? LARGE : calling ? CALL : timer_end && (!music || timer_end - now < 60) ? TIMER : music ? MUSIC : always ? REST : NONE;
    if (want != state || (want == NOTICE && seen_wide != note_wide)) {      /* or the next notice has another width */
        if (!build())
            return;
        if (want == LARGE || want == MUSIC) {
            begin();
            song_pictures();
            commit();
        }
        if (want == NOTICE) {
            begin();
            show_note();
            commit();
        }
        if (!shown) {                                   /* a page has come over it: away at once */
            dance(-1);
            state = NONE;
            settle = 0;
            begin();
            for (int g = 0; g < GROUPS; g++)
                alpha(group[g], 0);
            alpha(shape, 0);
            SEND(void, Box)(shape, S("setBounds:"), (Box){ 0, 0, DOT, ISLAND_HIGH });
            SEND(void, BOOL)(window, S("setHidden:"), 1);
            commit();
        } else {
            go(want);
            if (want == LARGE) {
                begin();
                set_line(now);
                commit();
            }
        }
    }
    if (!window)
        return;
    if (guess_end > now)
        AFTER(guess_end - now + 0.02);
    begin();
    if (settle && now >= settle) {
        settle = 0;
        if (state == NONE)
            SEND(void, BOOL)(window, S("setHidden:"), 1);
        else
            size_window(wide_of(state), form[state].h);
    } else if (settle)
        AFTER(settle - now + 0.01);
    if (song.playing && (state == MUSIC || state == LARGE)) {       /* endless pictures: the keys need them more */
        dance(keys_shown() ? -1 : state == LARGE);
        AFTER(1);
    } else
        dance(-1);
    if (state == CALL) {
        put(glyph, glyph_image[0]);
        t[0] = 0;
        if (calling == 1) {
            time_text(t, sizeof t, now - call_since, "");
            AFTER(to_next(now - call_since));
        }
        write_digits(&clock_, group[G_TIME], t, GREEN);
    } else if (state == TIMER) {
        put(glyph, glyph_image[1]);
        time_text(t, sizeof t, ceil(timer_end - now), "");
        write_digits(&clock_, group[G_TIME], t, ORANGE);
        AFTER(timer_end - now - floor(timer_end - now) + 0.005);
    } else if (state == MUSIC && !song.playing)
        AFTER(song.stopped + PAUSED - now + 0.01);
    else if (state == NOTICE)
        AFTER(note_end - now + 0.01);
    else if (state == LARGE) {
        put(keys[1], key_image[song.playing ? 3 : 1]);
        d = position(now);
        time_text(t, sizeof t, d, "");
        write_digits(&gone_, group[G_LARGE], t, GREY);
        if (song.length > 0)
            time_text(t, sizeof t, ceil(song.length - d), "-");
        else
            t[0] = 0;
        write_digits(&left_, group[G_LARGE], t, GREY);
        if (song.playing)
            AFTER(to_next(d) / song.rate);
        if (!down)
            AFTER(large_end - now + 0.01);
    }
    if (state == MUSIC && timer_end)
        AFTER(timer_end - 60 - now + 0.01);
    commit();
    if (wake < 1e8 && (next = CFRunLoopTimerCreate(0, now + (wake > 0.03 ? wake : 0.03), 0, 0, 0, rang, 0)))
        CFRunLoopAddTimer(CFRunLoopGetMain(), next, kCFRunLoopCommonModes);
}

/* SpringBoard is in the middle of something: look now and when its movement is over */
static CFRunLoopTimerRef looks;                         /* 0.15, 0.4 and 0.65 s after the last message, then it is gone */
static int looks_left;
static void no_looks(void)
{
    if (looks) {
        CFRunLoopTimerInvalidate(looks);
        CFRelease(looks);
        looks = 0;
    }
}
static void late(CFRunLoopTimerRef t, void *o)
{
    (void)t, (void)o;
    if (--looks_left <= 0)
        no_looks();
    think();
}
static void soon(void)
{
    think();
    no_looks();
    looks_left = 3;
    if ((looks = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 0.15, 0.25, 0, 0, late, 0)))
        CFRunLoopAddTimer(CFRunLoopGetMain(), looks, kCFRunLoopCommonModes);
}

/* ---- finger ---- */
static CFRunLoopTimerRef holding;
static Spot first;
static int pressed = -1;                                /* a key of the large one */
static int grew;                                        /* this touch has made it large: nothing more when it ends */

static Spot spot_of(id touches)
{
    id t = SEND(id)(touches, S("anyObject"));
    Spot p = t ? STRET(Spot, id)(t, S("locationInView:"), window) : (Spot){ 0, 0 };

    return (Spot){ p.x * 1.5f, p.y / 0.6f - TOP };
}

static void press(float to)                             /* the whole island gives a little under the finger */
{
    Turn t = { { to, 0, 0, 0, 0, to, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };
    float v[2] = { to > 1 ? 1 : 1.05f, to };

    begin();
    SEND(void, Turn)(body, S("setTransform:"), t);
    run(body, CFSTR("transform.scale"), v, 0, 2, 0.15, 0);
    commit();
}

static void no_hold(void)
{
    if (holding) {
        CFRunLoopTimerInvalidate(holding);
        CFRelease(holding);
        holding = 0;
    }
}

static void held(CFRunLoopTimerRef t, void *o)
{
    (void)t, (void)o;
    no_hold();
    if (state != MUSIC || !dot)                         /* its pictures are not made yet */
        return;
    large = grew = 1;
    large_end = CFAbsoluteTimeGetCurrent() + LIVES;
    think();
}

static void key_alpha(float a)
{
    if (pressed >= 0) {
        begin();
        alpha(keys[pressed], a);
        commit();
    }
}

static void touched(id self, SEL name, id touches, id event)
{
    int i;

    (void)self, (void)name, (void)event;
    first = spot_of(touches);
    down = 1;
    grew = 0;
    pressed = -1;
    press(1.05f);
    if (state == LARGE) {
        for (i = 0; i < 3; i++)
            if (fabsf(first.x - KEY_X[i]) < 44 && first.y > KEYS_Y - 26)
                pressed = i;
        key_alpha(0.4f);
    } else if (state == MUSIC) {
        no_hold();
        if ((holding = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + HOLD, 0, 0, 0, held, 0)))
            CFRunLoopAddTimer(CFRunLoopGetMain(), holding, kCFRunLoopCommonModes);
    }
}

static void let_go(void)
{
    no_hold();
    key_alpha(1);
    pressed = -1;
    press(1);
    down = 0;
    large_end = CFAbsoluteTimeGetCurrent() + LIVES;
}

static void dragged(id self, SEL name, id touches, id event)
{
    Spot p = spot_of(touches);

    (void)self, (void)name, (void)event;
    if (down && state == LARGE && first.y - p.y > 40) {          /* pushed up */
        let_go();
        down = -1;                                      /* the rest of this touch does nothing */
        large = 0;
        think();
    }
}

static void lost(id self, SEL name, id touches, id event)
{
    (void)self, (void)name, (void)touches, (void)event;
    let_go();
    think();
}

static void open_app(CFStringRef id_)
{
    if (id_)
        (void)SEND(int, CFStringRef, int)(board(), need[OPEN].name, id_, 0);
}

static void lifted(id self, SEL name, id touches, id event)
{
    int key = pressed, ignore = down < 0 || grew, before = state;
    Spot p = spot_of(touches);
    id media = SHARED(MEDIA), app;

    (void)self, (void)name, (void)event;
    let_go();
    if (ignore || fabsf(p.x - first.x) > 60 || fabsf(p.y - first.y) > 60) {
        think();
        return;
    }
    if (before == LARGE && key >= 0) {
        if (key == 1)
            (void)NUM(PLAY, media);
        else
            (void)SEND(int, int)(media, need[SKIP].name, key ? 1 : -1);
    } else if (before == CALL)
        open_app(CFSTR("com.apple.mobilephone"));
    else if (before == TIMER)
        open_app(CFSTR("com.apple.mobiletimer"));
    else if ((before == MUSIC || before == LARGE) && ((app = GET(NOW_APP, media)) || (app = leo_playing_app()))) {
        large = 0;
        open_app((CFStringRef)GET(NAME_OF, app));
    }
    think();
}

/* ---- the sources ---- */
static double value(CFDictionaryRef d, CFStringRef key, double otherwise)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);
    double n;

    return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &n) ? n : otherwise;
}
static CFStringRef text_in(CFDictionaryRef d, CFStringRef key)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);

    return v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)v) ? (CFStringRef)v : 0;
}
static int alike(CFTypeRef a, CFTypeRef b) { return a == b || (a && b && CFEqual(a, b)); }

static void look_song(void)
{
    static int count;
    id media = SHARED(MEDIA);
    CFDictionaryRef d = media ? (CFDictionaryRef)leo_playing_info(media) : 0;
    CFStringRef t = d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? text_in(d, CFSTR("title")) : 0, a;
    CFTypeRef data, then;
    double now = CFAbsoluteTimeGetCurrent();
    int was = song.playing;

    if (!t) {
        drop(song.title);
        drop(song.artist);
        drop(song.art);
        memset(&song, 0, sizeof song);
        return;
    }
    a = text_in(d, CFSTR("artist"));
    data = CFDictionaryGetValue(d, CFSTR("artworkData"));
    if (data && (CFGetTypeID(data) != CFDataGetTypeID() || !CFDataGetLength((CFDataRef)data)))
        data = 0;
    if (!alike(t, song.title) || !alike(a, song.artist) || !alike(data, song.art)) {
        CFTypeRef old = song.art;

        drop(song.title);
        drop(song.artist);
        song.title = CFStringCreateCopy(0, t);
        song.artist = a ? CFStringCreateCopy(0, a) : 0;
        song.art = data ? CFRetain(data) : 0;
        drop(old);
        song.number = ++count;
        if (state != MUSIC && state != LARGE) {         /* nobody sees the song before: nothing of it with this one */
            swap_in(&cover, 0);
            swap_in(&dot, 0);
            swap_in(&words, 0);
            tint[0] = tint[1] = tint[2] = 1;
        }
        order(count, CFStringCreateCopy(0, t), a ? CFStringCreateCopy(0, a) : 0, data, 0, 0);        /* the old pictures stay until the new ones are there */
    }
    song.playing = IS(PLAYING, media);
    if (was && !song.playing)
        song.stopped = now;
    song.rate = value(d, CFSTR("playbackRate"), 1);
    if (!(song.rate > 0.05 && song.rate < 20))
        song.rate = 1;
    song.length = value(d, CFSTR("trackDuration"), 0);
    song.at = value(d, CFSTR("trackElapsedTime"), 0);
    then = CFDictionaryGetValue(d, CFSTR("timestamp"));
    song.then = then && CFGetTypeID(then) == CFDateGetTypeID() ? CFDateGetAbsoluteTime((CFDateRef)then) : now;
    if (window && state == LARGE) {
        begin();
        set_line(now);
        commit();
    }
}

static void look_call(void)
{
    id t = SHARED(PHONE);

    calling = 0;
    if (!t)
        return;
    if (IS(ACTIVE, t) || IS(HELD, t)) {
        double d = SEND(double)(t, need[CALL_TIME].name);

        calling = d >= 0 && d < 360000 ? 1 : 2;
        call_since = CFAbsoluteTimeGetCurrent() - d;
    } else if (IS(DIALLED, t))
        calling = 2;
}

/* the message of the Clock app for the end of its timer: the one with a timerId */
static void look_timer(void)
{
    id apps = SHARED(APPS), app = apps ? SEND(id, CFStringRef)(apps, need[APP_OF].name, CFSTR("com.apple.mobiletimer")) : 0;
    CFArrayRef list = app ? (CFArrayRef)GET(MESSAGES, app) : 0;
    double now = CFAbsoluteTimeGetCurrent();
    CFIndex i, n = list && CFGetTypeID(list) == CFArrayGetTypeID() ? CFArrayGetCount(list) : 0;

    timer_end = 0;
    for (i = 0; i < n; i++) {
        id m = (id)CFArrayGetValueAtIndex(list, i);
        CFDictionaryRef info = (CFDictionaryRef)SEND(id)(m, S("userInfo"));
        CFDateRef when = (CFDateRef)SEND(id)(m, S("fireDate"));

        if (info && CFGetTypeID(info) == CFDictionaryGetTypeID() && text_in(info, CFSTR("timerId")) && when && CFGetTypeID(when) == CFDateGetTypeID() &&
            CFDateGetAbsoluteTime(when) > now)
            timer_end = CFDateGetAbsoluteTime(when);
    }
}

/* ---- notices ---- */
static void look_cable(void)
{
    id ui = SHARED(UI);
    int now = ui && IS(ON_AC, ui), percent;

    if (now && !on_cable)
        cable_since = CFAbsoluteTimeGetCurrent();
    on_cable = now;
    if (!now)
        cable_since = 0;
    if (!cable_since)
        return;
    if (CFAbsoluteTimeGetCurrent() - cable_since > 8)   /* on the cable, but it does not charge: nothing is said */
        cable_since = 0;
    else if (IS(CHARGING, ui)) {
        cable_since = 0;
        if ((percent = extras_charge()) < 0)            /* the same number as in the bar */
            percent = NUM(CHARGE, ui);
        percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
        if (may_show())
            order(0, 0, 0, 0, SAY_CHARGING, percent);
    }
}

static void look_sound(void)
{
    id media = SHARED(MEDIA);
    int now = media && IS(MUTED, media);

    if (now != muted && may_show())
        order(0, 0, 0, 0, now ? SAY_SILENT : SAY_SOUND, 0);
    muted = now;
}

/* ---- messages ---- */
enum { M_ANY, M_SONG, M_CALL, M_TIMER, M_CABLE, M_BLUETOOTH, M_SOUND, M_BAR, M_HOME };
static const struct { const char *name; int what, darwin; } heard[] = {
    { "SBFrontmostDisplayChangedNotification", M_ANY, 0 }, { "SBAwayViewDimmedNotification", M_ANY, 0 }, { "SBAwayViewAnimatedOutNotification", M_ANY, 0 },
    { "SBAwayViewActivatedNotification", M_ANY, 0 }, { "SBAwayControllerFrontLockedNotification", M_ANY, 0 }, { "SBUIAppSwitcherDidShowNotification", M_ANY, 0 },
    { "SBMediaNowPlayingChangedNotification", M_SONG, 0 }, { "SBMediaNowPlayingAppChangedNotification", M_SONG, 0 },
    { "SBCallCountChangedNotification", M_CALL, 0 }, { "SBActiveCallStateChangedNotification", M_CALL, 0 },
    { "SBUIACStatusChangedNotification", M_CABLE, 0 }, { "SBUIBatteryStatusChangedNotification", M_CABLE, 0 },
    { "BluetoothDeviceConnectSuccessNotification", M_BLUETOOTH, 0 }, { "SBRingerChangedNotification", M_SOUND, 0 }, { "SBMenuButtonPressedNotification", M_HOME, 0 },
    { "com.apple.mobiletimer.local-notifications-changed", M_TIMER, 1 }, { "com.apple.mobiletimer.user-preferences-and-local-notifications-changed", M_TIMER, 1 },
    { ISLAND_BAR, M_BAR, 1 },
};
enum { HEARD = sizeof heard / sizeof *heard };
static CFStringRef heard_name[HEARD];
static char me;                                         /* the observer */

static void message(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    unsigned i;

    (void)c, (void)o, (void)obj, (void)info;
    if (!on)
        return;
    for (i = 0; i < HEARD && !CFEqual(heard_name[i], n); i++)
        ;
    switch (i < HEARD ? heard[i].what : M_ANY) {
    case M_SONG:
        look_song();
        think();
        return;
    case M_CALL:
        look_call();
        break;
    case M_TIMER:
        look_timer();
        break;
    case M_CABLE:
        look_cable();
        break;
    case M_SOUND:
        look_sound();
        break;
    case M_BAR:
        (void)notify_get_state(bar_token, &bar_state);
        break;
    case M_HOME:
        large = 0;
        break;
    case M_BLUETOOTH:
        if (obj && may_show() && SEND(BOOL, SEL)((id)obj, S("respondsToSelector:"), S("majorClass"))) {
            unsigned kind = SEND(unsigned)((id)obj, S("majorClass"));

            if (kind == 4 || kind == 4 << 8)            /* sound; a keyboard is no pair of headphones */
                order(0, 0, 0, 0, SAY_CONNECTED, 0);
        }
        break;
    }
    soon();
}

static signed char reveal(id self, SEL name, double took, signed char by_hand)
{
    signed char r = ((signed char (*)(id, SEL, double, int))need[REVEAL].apple)(self, name, took, by_hand);

    if (on)
        soon();
    return r;
}
static void dismiss(id self, SEL name, double took, signed char unhost, id then)
{
    ((void (*)(id, SEL, double, int, id))need[DISMISS].apple)(self, name, took, unhost, then);
    if (on)
        soon();
}
static void page_on(id self, SEL name, id manager, id page, id over)
{
    ((void (*)(id, SEL, id, id, id))need[PAGE_ON].apple)(self, name, manager, page, over);
    if (on)
        soon();
}
static void page_off(id self, SEL name, id manager, id page, id over)
{
    ((void (*)(id, SEL, id, id, id))need[PAGE_OFF].apple)(self, name, manager, page, over);
    if (on)
        soon();
}

/* ---- the switch ---- */
static void listen(int yes)
{
    unsigned i;

    if (!yes) {
        CFNotificationCenterRemoveEveryObserver(CFNotificationCenterGetLocalCenter(), &me);
        CFNotificationCenterRemoveEveryObserver(CFNotificationCenterGetDarwinNotifyCenter(), &me);
        return;
    }
    for (i = 0; i < HEARD; i++) {
        const CFStringRef *own = dlsym(RTLD_DEFAULT, heard[i].name);        /* some are constants of SpringBoard's libraries */

        if (!heard_name[i])
            heard_name[i] = own && *own ? (CFStringRef)CFRetain(*own) : CFStringCreateWithCString(0, heard[i].name, kCFStringEncodingASCII);

        CFNotificationCenterAddObserver(heard[i].darwin ? CFNotificationCenterGetDarwinNotifyCenter() : CFNotificationCenterGetLocalCenter(), &me, message, heard_name[i], 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
    }
}

static int chosen(CFStringRef key, int otherwise)
{
    CFTypeRef v = CFPreferencesCopyAppValue(key, HD2_DOMAIN);
    int n = otherwise;

    if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
        n = CFBooleanGetValue((CFBooleanRef)v);
    else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n);
    drop(v);
    return n == 1;
}

static void ready(void *unused)                         /* window, layers and signs are made in a quiet moment, hidden, not when the first thing happens */
{
    (void)unused;
    if (on)
        (void)build();
}

static void switched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static const IMP mine[] = { (IMP)reveal, (IMP)dismiss, (IMP)page_on, (IMP)page_off };
    int now, i, was = always;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    now = chosen(CFSTR(X_STYLE), 0) && chosen(CFSTR(X_ISLAND), 0);    /* the bar of iOS 6 has its clock in this place */
    (void)notify_set_state(on_token, (uint64_t)now);   /* also when nothing changes: it outlives a SpringBoard that ended */
    always = chosen(CFSTR(X_ISLAND_ALWAYS), 1);
    if (now == on) {
        if (on && always != was)
            think();
        return;
    }
    if (now) {
        on = 1;
        if (!hooked++)
            for (i = HOOKS; i < COUNT; i++) {
                need[i].apple = method_getImplementation(need[i].method);
                (void)method_setImplementation(need[i].method, mine[i - HOOKS]);
            }
        listen(1);
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 3 * 1000000000LL), dispatch_get_main_queue(), 0, ready);
        on_cable = IS(ON_AC, SHARED(UI));
        muted = IS(MUTED, SHARED(MEDIA));
        (void)notify_get_state(bar_token, &bar_state);
        look_song();
        look_call();
        look_timer();
        think();
        return;
    }
    listen(0);
    no_timer();
    no_looks();
    no_guess();
    no_hold();
    if (window) {
        dance(-1);
        begin();
        SEND(void, BOOL)(window, S("setHidden:"), 1);
        commit();
        SEND(void)(window, S("release"));                /* and all its layers with it */
        window = 0;
        memset(&clock_, 0, sizeof clock_);
        memset(&gone_, 0, sizeof gone_);
        memset(&left_, 0, sizeof left_);
        for (i = 0; i < 4; i++)
            swap_in(&key_image[i], 0);
        for (i = 0; i < 2; i++)
            swap_in(&glyph_image[i], 0);
        swap_in(&plain, 0);
    }
    on = large = down = calling = 0;
    state = NONE;
    settle = note_end = timer_end = cable_since = 0;
    swap_in(&cover, 0);
    swap_in(&dot, 0);
    swap_in(&words, 0);
    swap_in(&note, 0);
    drop(song.title);
    drop(song.artist);
    drop(song.art);
    memset(&song, 0, sizeof song);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    if (done++)
        return;
    if (notify_register_check(ISLAND_ON, &on_token) || notify_register_check(ISLAND_BAR, &bar_token))
        return;
    if (notify_register_check("com.apple.keyboard.isOnScreen", &keys_token))
        keys_token = -1;                /* then the bars move as before */
    switched(c, o, n, obj, info);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &on, switched, CFSTR(EXTRAS_CHANGED), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}

__attribute__((constructor)) static void start(void)
{
    int i;

    if (extras_held())
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].owner = k;
        need[i].name = S(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        if (!types || strcmp(types, need[i].types))
            return;
    }
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &hooked, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
