/* App switcher with previews (Settings > HTC HD2 > Extras > App Switcher, X_SWITCHER, Original by default). For a library in SpringBoard. See switcher.h.
 *
 * Apple's tray stays: its list, its pages to the left (music, volume), its way of opening, launching and closing. Only taller, and in the place of each icon
 * stands a tile: the last screen of the app, its icon at the lower edge, its badge. Above them a row: back, play, next, title, Close All.
 *   tap = open, hold = close signs like Apple's, push up = close. Closing is Apple's iconCloseBoxTapped:, so an app ends in the same way as always.
 *
 * The background is Apple's own: the bar's SBLinenView (type 1, FolderSwitcherBG from 26 points down, 334 points long) follows the height of the bar in layoutSubviews.
 *   Shadow above and below, the white line at the edge, the home screen that moves up with faded icons of its page are SBShowcaseController's and SBUIController's:
 *   they follow revealAmountForMode: and are not touched here. The row has no ground of its own.
 * The pictures are the ones the system itself keeps: every app saves its screen when it is left, and SpringBoard shows it at the next start
 *   (appSnapshotPath, Library/Caches/Snapshots). Nothing is photographed here. No picture there = the picture
 *   the app starts with, and a few looks more: the file of an app that was just left is still being written.
 *   SpringBoard makes the picture, opens the file and asks the kernel for a protection class before it writes. This kernel is built without CONFIG_PROTECT and says
 *   ENOTTY (the end of hfs_vnop_ioctl), so SpringBoard leaves every file empty (0 bytes, seen on five test disks). With Previews that one answer is taken as "no class here" and Apple's own code goes
 *   on writing: write_pictures(). Nothing gets a protection that it does not have; the answer is only not a reason to throw the picture away.
 * Privacy: while the phone is locked with a passcode no picture is read or shown. No picture is kept longer than the tray is open.
 * Memory: one picture at a time is unpacked on a queue of low priority (up to 1.5 MB for a moment) and kept at the size of the tile, 96x160 = 60 KB. Tiles are made
 *   for the page that is seen and one beside it on each side. All of it goes when the tray closes.
 * Smooth: a tile is a few small layers without mask, shadow or clipping; moving them is Core Animation or the finger. Nothing is drawn while something moves.
 *
 * Original = nothing replaced until Previews was chosen once; after that every replaced method answers with Apple's. After a crash of SpringBoard one start
 *   runs without it (extras_held()). Main thread, except make() and newest(). */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <math.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "extras_choice.h"
#include "nowplaying.h"
#include "switcher.h"

extern int extras_held(void);
extern void UIGraphicsPushContext(CGContextRef);
extern void UIGraphicsPopContext(void);

typedef struct { float x, y; } Spot;
typedef struct { float w, h; } Extent;
typedef struct { float x, y, w, h; } Box;

#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define SEND(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
#define STRET(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend_stret)
#define S(n) sel_registerName(n)
#define K(n) ((id)objc_getClass(n))

/* points. The glass is 1.5 x 1.667 pixels a point: 64 x 96 has its shape, 30 x 27 is a square on it */
enum { TALL = 158, ROW = 44, TOP = 52, WIDE = 64, HIGH = 96, SIDE = 8, OVER = 8, ICON_W = 30, ICON_H = 27, PIC_W = 96, PIC_H = 160 };

enum { SIZE, PREPARE, LAYOUT, REMOVE, RELOAD, EDIT, CLEAR, HOOKS,
       IDS = HOOKS, ICON_FOR, FIRST_PAGE, PER_PAGE, EDITING, VISIBLE, IN_VISIBLE, REFLOW, SHARED_IF, SHARED, VIEW, TAPPED, LONG, CLOSE_BOX,
       APPS, APP_OF, PATH, FOLDER, PICTURE, BADGE, AGENT, LOCKED, MEDIA, INFO, PLAYING, PLAY, SKIP, NOW_APP, NAME_OF, PHONE, ACTIVE, HELD, DIALLED, COUNT };
static struct { char kind; const char *cls, *sel, *types; SEL name; Class owner; Method method; IMP apple; } need[COUNT] = {
    { '+', "SBAppSwitcherBarView", "viewSize:", "{CGSize=ff}12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "prepareForDisplay:showFirstPage:orientation:", "v20@0:4@8c12i16", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_layoutIconsInRange:minIndex:maxIndex:", "v20@0:4c8I12I16", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "removeIconWithDisplayIdentifier:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "reloadOrRemoveIconWithDisplayIdentifier:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "setEditing:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_clearIconViews", "v8@0:4", 0, 0, 0, 0 },
    /* only called */
    { '-', "SBAppSwitcherBarView", "displayIdentifiers", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_iconForDisplayIdentifier:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_firstPageOffset:", "{CGPoint=ff}16@0:4{CGSize=ff}8", 0, 0, 0, 0 },
    { '+', "SBAppSwitcherBarView", "iconsPerPage:", "I12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "isEditing", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_setVisibleIconIndexRange:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_layoutIconsInVisibleRange:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherBarView", "_adjustContentOffsetForReflow:", "v12@0:4c8", 0, 0, 0, 0 },
    { '+', "SBAppSwitcherController", "sharedInstanceIfAvailable", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBAppSwitcherController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherController", "view", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherController", "iconTapped:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherController", "iconHandleLongPress:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBAppSwitcherController", "iconCloseBoxTapped:", "v12@0:4@8", 0, 0, 0, 0 },
    { '+', "SBApplicationController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplicationController", "applicationWithDisplayIdentifier:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBApplication", "appSnapshotPath", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "path", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "getStandardIconImageForLocation:", "@12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBIcon", "badgeNumberOrString", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBUserAgent", "sharedUserAgent", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBUserAgent", "deviceIsPasscodeLocked", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBMediaController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "_nowPlayingInfo", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "isPlaying", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "togglePlayPause", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "changeTrack:", "c12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBMediaController", "nowPlayingApplication", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "displayIdentifier", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBTelephonyManager", "sharedTelephonyManager", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "activeCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "heldCallExists", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBTelephonyManager", "outgoingCallExists", "c8@0:4", 0, 0, 0, 0 },
};
#define ONE(i) SEND(id)((id)need[i].owner, need[i].name)
#define GET(i, o) SEND(id)((o), need[i].name)
#define IS(i, o) (SEND(signed char)((o), need[i].name) != 0)

static int previews, hooked;
static Ivar scroll_at;                                  /* _scrollView of the bar */
static CFMutableDictionaryRef tiles;                    /* identifier -> tile */
static id row, title_, play_;
static CGImageRef keys[4];                              /* back, play, next, pause */
static volatile int opening;                            /* counts the times it was emptied: a picture that comes too late is thrown away */
static char k_icon, k_picture, k_sign;                  /* what belongs to a tile */

static void drop(CFTypeRef v)
{
    if (v)
        CFRelease(v);
}
static id mine(id o, const char *key) { return objc_getAssociatedObject(o, key); }
static void keep(id o, const char *key, id v) { objc_setAssociatedObject(o, key, v, OBJC_ASSOCIATION_RETAIN_NONATOMIC); }
static Box bounds(id v) { return STRET(Box)(v, S("bounds")); }

/* ---- drawing, once each ---- */
static CGContextRef canvas(int w, int h)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(0, (size_t)w, (size_t)h, 8, (size_t)w * 4, rgb, (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);

    CGColorSpaceRelease(rgb);
    return c;
}
static CGImageRef finish(CGContextRef c)
{
    CGImageRef i = CGBitmapContextCreateImage(c);

    CGContextRelease(c);
    return i;
}
static void round_box(CGContextRef c, float x, float y, float w, float h, float r)
{
    CGContextMoveToPoint(c, x + r, y);
    CGContextAddArcToPoint(c, x + w, y, x + w, y + h, r);
    CGContextAddArcToPoint(c, x + w, y + h, x, y + h, r);
    CGContextAddArcToPoint(c, x, y + h, x, y, r);
    CGContextAddArcToPoint(c, x, y, x + w, y, r);
    CGContextClosePath(c);
}

static CGImageRef key_picture(int which)                /* 44 x 40 pixels */
{
    CGContextRef c = canvas(44, 40);
    int i;

    if (!c)
        return 0;
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    if (which == 3) {
        CGContextFillRect(c, CGRectMake(14, 10, 6, 20));
        CGContextFillRect(c, CGRectMake(24, 10, 6, 20));
    } else if (which == 1) {
        CGContextMoveToPoint(c, 14, 9);
        CGContextAddLineToPoint(c, 33, 20);
        CGContextAddLineToPoint(c, 14, 31);
    } else
        for (i = 0; i < 2; i++) {
            float way = which ? 1 : -1, x = 22 + way * (i ? 0 : 13);

            CGContextMoveToPoint(c, x, 20);
            CGContextAddLineToPoint(c, x - way * 13, 11);
            CGContextAddLineToPoint(c, x - way * 13, 29);
            CGContextClosePath(c);
        }
    CGContextFillPath(c);
    return finish(c);
}

/* red, white edge, white text; 25 pixels high */
static CGImageRef badge_picture(id text, int *wide)
{
    id font = SEND(id, float)(K("UIFont"), S("boldSystemFontOfSize:"), 15);
    Extent e = STRET(Extent, id)(text, S("sizeWithFont:"), font);
    int w = (int)ceilf(e.w) + 14;
    CGContextRef c;

    w = w < 25 ? 25 : w > 90 ? 90 : w;
    if (!(c = canvas(w, 25)))
        return 0;
    *wide = w;
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    round_box(c, 0, 0, w, 25, 12.4f);
    CGContextFillPath(c);
    CGContextSetRGBFillColor(c, 0.84f, 0.09f, 0.09f, 1);
    round_box(c, 2, 2, w - 4, 21, 10.4f);
    CGContextFillPath(c);
    CGContextTranslateCTM(c, 0, 25);
    CGContextScaleCTM(c, 1, -1);
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    UIGraphicsPushContext(c);
    (void)STRET(Extent, Box, id, int, int)(text, S("drawInRect:withFont:lineBreakMode:alignment:"), (Box){ 4, (25 - e.h) / 2, w - 8, e.h }, font, 4, 1);
    UIGraphicsPopContext();
    return finish(c);
}

/* ---- the pictures of the apps: on the queue ---- */
typedef struct { CFStringRef name; char path[1024], start[1024]; int opening, looks, real; CGImageRef picture; } Job;        /* start: the folder of the app */
static dispatch_queue_t queue;
static void make(void *job);
static void again(void *job) { dispatch_async_f(queue, job, make); }

static void take(void *job)
{
    Job *j = job;
    id tile = previews && j->picture && j->opening == opening ? (id)CFDictionaryGetValue(tiles, j->name) : 0, layer = tile ? mine(tile, &k_picture) : 0;

    if (layer) {
        SEND(void)(K("CATransaction"), S("begin"));
        SEND(void, double)(K("CATransaction"), S("setAnimationDuration:"), 0.15);
        SEND(void, id)(layer, S("setContents:"), (id)j->picture);
        SEND(void, float)(layer, S("setOpacity:"), 1);
        SEND(void)(K("CATransaction"), S("commit"));
    }
    CGImageRelease(j->picture);
    j->picture = 0;
    if (previews && !j->real && j->opening == opening && ++j->looks < 5) {      /* 0.4, 0.8, 1.2, 1.6 s later, while the tray is open */
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, j->looks * 400000000LL), dispatch_get_main_queue(), j, again);
        return;
    }
    CFRelease(j->name);
    free(j);
}

/* the picture the app starts with */
static int first_picture(const char *folder, char *path, size_t n)
{
    static const char *const names[] = { "Default~iphone.png", "Default.png" };
    struct stat s;
    unsigned i;

    for (i = 0; folder[0] && i < sizeof names / sizeof *names; i++)
        if (snprintf(path, n, "%s/%s", folder, names[i]) < (int)n && !stat(path, &s) && S_ISREG(s.st_mode) && s.st_size)
            return 1;
    return 0;
}

/* the newest picture in the folder; the app writes one for each way it was held */
static int newest(char *path, size_t n)
{
    DIR *d = opendir(path);
    struct dirent *e;
    struct stat s;
    char full[1024], best[1024] = "";
    time_t when = 0;

    while (d && (e = readdir(d))) {
        size_t l = strlen(e->d_name);

        if (l < 5 || (strcmp(e->d_name + l - 4, ".png") && strcmp(e->d_name + l - 4, ".jpg")) ||
            snprintf(full, sizeof full, "%s/%s", path, e->d_name) >= (int)sizeof full || stat(full, &s) || !S_ISREG(s.st_mode) || !s.st_size || s.st_size > 8 << 20)
            continue;
        if (!best[0] || s.st_mtime > when) {
            when = s.st_mtime;
            (void)strlcpy(best, full, sizeof best);
        }
    }
    if (d)
        (void)closedir(d);
    return best[0] && strlcpy(path, best, n) < n;
}

static void make(void *job)
{
    Job *j = job;
    char path[1024];

    (void)strlcpy(path, j->path, sizeof path);
    if (j->opening == opening && ((j->real = newest(path, sizeof path)) || (!j->looks && first_picture(j->start, path, sizeof path)))) {
        CGDataProviderRef from = CGDataProviderCreateWithFilename(path);
        CGImageRef i = !from ? 0 : strstr(path, ".png") ? CGImageCreateWithPNGDataProvider(from, 0, 0, kCGRenderingIntentDefault) :
            CGImageCreateWithJPEGDataProvider(from, 0, 0, kCGRenderingIntentDefault);
        float w = i ? CGImageGetWidth(i) : 0, h = i ? CGImageGetHeight(i) : 0, z;
        CGContextRef c = w >= 1 && h >= 1 ? canvas(PIC_W, PIC_H) : 0;

        if (c) {
            if (fabsf(w / h - 2 / 3.0f) < 0.02f)        /* 320x480: the whole screen in other pixels than the glass has */
                w = PIC_W, h = PIC_H;
            z = fmaxf(PIC_W / w, PIC_H / h);            /* fills the tile: in the middle, from the upper edge */
            w *= z;
            h *= z;
            CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
            round_box(c, 0, 0, PIC_W, PIC_H, 7);
            CGContextClip(c);
            CGContextDrawImage(c, CGRectMake((PIC_W - w) / 2, PIC_H - h, w, h), i);
            j->picture = finish(c);
        }
        j->real = j->real && j->picture;                /* half a file: once more */
        CGImageRelease(i);
        CGDataProviderRelease(from);
    }
    dispatch_async_f(dispatch_get_main_queue(), j, take);
}

static void order(CFStringRef name)
{
    id agent = ONE(AGENT), apps = ONE(APPS), app = apps ? SEND(id, CFStringRef)(apps, need[APP_OF].name, name) : 0;
    CFStringRef path;
    Job *j;

    if (!agent || IS(LOCKED, agent) || !app)            /* no answer = no picture */
        return;
    path = (CFStringRef)GET(PATH, app);
    if (!queue && (queue = dispatch_queue_create("org.htcleo.switcher", 0)))
        dispatch_set_target_queue(queue, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0));
    if (!path || !queue || !(j = calloc(1, sizeof *j)))
        return;
    if (!CFStringGetFileSystemRepresentation(path, j->path, sizeof j->path)) {
        free(j);
        return;
    }
    path = (CFStringRef)GET(FOLDER, app);
    if (!path || CFGetTypeID(path) != CFStringGetTypeID() || !CFStringGetFileSystemRepresentation(path, j->start, sizeof j->start))
        j->start[0] = 0;
    j->name = CFStringCreateCopy(0, name);
    j->opening = opening;
    dispatch_async_f(queue, j, make);
}

/* ---- a tile: a view with a margin around, so that the signs at its corners take touches ---- */
static id add_layer(id view, Box b, id contents)
{
    id l = SEND(id)(K("CALayer"), S("layer"));

    SEND(void, Box)(l, S("setFrame:"), b);
    if (contents)
        SEND(void, id)(l, S("setContents:"), contents);
    SEND(void, id)(SEND(id)(view, S("layer")), S("addSublayer:"), l);
    return l;
}
static id grey(float white, float a) { return SEND(id, float, float)(K("UIColor"), S("colorWithWhite:alpha:"), white, a); }
static void ground(id layer, id colour) { SEND(void, CGColorRef)(layer, S("setBackgroundColor:"), SEND(CGColorRef)(colour, S("CGColor"))); }

static id recognize(id view, const char *cls, SEL what)
{
    id g = SEND(id, id, SEL)(SEND(id)(K(cls), S("alloc")), S("initWithTarget:action:"), view, what);

    SEND(void, id)(view, S("addGestureRecognizer:"), g);
    SEND(void)(g, S("release"));                        /* the view has it */
    return g;
}

static void show_sign(id tile, int yes)
{
    id sign = mine(tile, &k_sign), i;

    if (yes && !sign && (i = SEND(id, CFStringRef)(K("UIImage"), S("imageNamed:"), CFSTR("SwitcherQuitBox"))))
        keep(tile, &k_sign, sign = add_layer(tile, (Box){ 0, 0, 27, 24 }, SEND(id)(i, S("CGImage"))));
    if (sign)
        SEND(void, BOOL)(sign, S("setHidden:"), !yes);
}

static id new_tile(id bar, CFStringRef name)
{
    id icon = SEND(id, CFStringRef)(bar, need[ICON_FOR].name, name), t, l, i, pull;
    CFTypeRef badge;

    if (!icon || !(t = SEND(id, Box)(SEND(id)(K("LeoTile"), S("alloc")), S("initWithFrame:"), (Box){ 0, 0, WIDE + 2 * SIDE, HIGH + OVER })))
        return 0;
    keep(t, &k_icon, icon);
    l = add_layer(t, (Box){ SIDE, OVER, WIDE, HIGH }, 0);           /* what stands there without a picture */
    ground(l, grey(0.29f, 1));
    SEND(void, float)(l, S("setCornerRadius:"), 4);
    l = add_layer(t, (Box){ SIDE, OVER, WIDE, HIGH }, 0);
    SEND(void, float)(l, S("setOpacity:"), 0);
    keep(t, &k_picture, l);
    if ((i = SEND(id, int)(icon, need[PICTURE].name, 2)))           /* 2 = the place "switcher" of SpringBoard */
        (void)add_layer(t, (Box){ SIDE + (WIDE - ICON_W) / 2, OVER + HIGH - ICON_H - 4, ICON_W, ICON_H }, SEND(id)(i, S("CGImage")));
    badge = (CFTypeRef)GET(BADGE, icon);
    if (badge && CFGetTypeID(badge) == CFNumberGetTypeID())
        badge = (CFTypeRef)SEND(id)((id)badge, S("stringValue"));
    if (badge && CFGetTypeID(badge) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)badge) && !CFEqual(badge, CFSTR("0"))) {
        int w = 25;
        CGImageRef p = badge_picture((id)badge, &w);

        (void)add_layer(t, (Box){ 2 * SIDE + WIDE - w / 1.5f, 0, w / 1.5f, 15 }, (id)p);
        CGImageRelease(p);
    }
    (void)recognize(t, "UITapGestureRecognizer", S("leoTap:"));
    (void)recognize(t, "UILongPressGestureRecognizer", S("leoHold:"));
    pull = recognize(t, "UIPanGestureRecognizer", S("leoPull:"));
    /* the pages wait until the tile has said that this is not upwards; it says so with the first movement */
    SEND(void, id)(SEND(id)(object_getIvar(bar, scroll_at), S("panGestureRecognizer")), S("requireGestureRecognizerToFail:"), pull);
    return t;
}

/* sideways belongs to the pages, upwards to the tile */
static signed char may_begin(id self, SEL name, id g)
{
    Spot v;

    (void)name;
    if (!SEND(BOOL, id)(g, S("isKindOfClass:"), K("UIPanGestureRecognizer")))
        return 1;
    v = STRET(Spot, id)(g, S("velocityInView:"), self);
    return v.y < 0 && fabsf(v.y) > fabsf(v.x);
}

static id icon_of(id self, SEL name)                    /* like a view of an icon, for the three methods of Apple's controller */
{
    (void)name;
    return mine(self, &k_icon);
}

static void close_tile(id tile) { SEND(void, id)(ONE(SHARED), need[CLOSE_BOX].name, tile); }

static void tap(id self, SEL name, id g)
{
    Spot p = STRET(Spot, id)(g, S("locationInView:"), self);
    id controller = ONE(SHARED), bar = GET(VIEW, controller);

    (void)name;
    if (!IS(EDITING, bar))
        SEND(void, id)(controller, need[TAPPED].name, self);
    else if (p.x < 36 && p.y < 36)
        close_tile(self);
}

static void hold(id self, SEL name, id g)
{
    (void)name;
    if (SEND(int)(g, S("state")) == 1)
        SEND(void, id)(ONE(SHARED), need[LONG].name, self);
}

static void begin(double took, id tile)                 /* tile = it goes: gone() at the end */
{
    SEND(void, id, void *)(K("UIView"), S("beginAnimations:context:"), 0, tile);
    SEND(void, double)(K("UIView"), S("setAnimationDuration:"), took);
    SEND(void, BOOL)(K("UIView"), S("setAnimationBeginsFromCurrentState:"), 1);
    if (tile) {
        SEND(void, id)(K("UIView"), S("setAnimationDelegate:"), tile);
        SEND(void, SEL)(K("UIView"), S("setAnimationDidStopSelector:"), S("leoGone:finished:context:"));
    }
}
static void commit(void) { SEND(void)(K("UIView"), S("commitAnimations")); }

static void gone(id self, SEL name, id what, id finished, void *tile)
{
    (void)self, (void)name, (void)what, (void)finished;
    SEND(void)((id)tile, S("removeFromSuperview"));
    SEND(void)((id)tile, S("release"));
}

static void lift(id tile, float y)
{
    CGAffineTransform t = { 1, 0, 0, 1, 0, y };

    SEND(void, CGAffineTransform)(tile, S("setTransform:"), t);
    SEND(void, float)(tile, S("setAlpha:"), y < 0 ? fmaxf(0, 1 + y / 110) : 1);
}

static void pull(id self, SEL name, id g)
{
    float y = fminf(0, STRET(Spot, id)(g, S("translationInView:"), SEND(id)(self, S("superview"))).y);
    int s = SEND(int)(g, S("state"));                   /* 1 begins, 2 moves, 3 ends, more = taken away */

    (void)name;
    if (s == 1 || s == 2) {
        lift(self, y);
        return;
    }
    if (s == 3 && (y < -45 || STRET(Spot, id)(g, S("velocityInView:"), self).y < -400)) {
        close_tile(self);
        return;
    }
    begin(0.2, 0);
    lift(self, 0);
    commit();
}

/* ---- Apple's bar ---- */
static CFArrayRef list_of(id bar)
{
    CFArrayRef a = bar ? (CFArrayRef)GET(IDS, bar) : 0;

    return a && CFGetTypeID(a) == CFArrayGetTypeID() ? a : 0;
}

static void layout(id bar, SEL name, signed char moves, unsigned first, unsigned last)
{
    CFArrayRef a;
    id in = object_getIvar(bar, scroll_at);
    Box b;
    float start, step;
    int i, n, per, edits;

    if (!previews) {
        ((void (*)(id, SEL, int, unsigned, unsigned))need[LAYOUT].apple)(bar, name, moves, first, last);
        return;
    }
    if (!in || !(a = list_of(bar)))
        return;
    b = bounds(bar);
    per = SEND(int, int)((id)need[PER_PAGE].owner, need[PER_PAGE].name, b.w > 400 ? 3 : 1);
    if (per < 1)
        return;
    start = STRET(Spot, Extent)(bar, need[FIRST_PAGE].name, (Extent){ b.w, b.h }).x;
    step = b.w / per;
    n = (int)CFArrayGetCount(a);
    if (last > (unsigned)n)
        last = (unsigned)n;                             /* also "none" */
    edits = IS(EDITING, bar);
    if (moves)
        begin(0.25, 0);
    for (i = 0; i < n; i++) {
        CFStringRef id_ = CFArrayGetValueAtIndex(a, i);
        id t = (id)CFDictionaryGetValue(tiles, id_);
        Spot at = { start + step * (i + 0.5f), TOP - OVER + (HIGH + OVER) / 2.0f };

        if (t) {
            SEND(void, Spot)(t, S("setCenter:"), at);
            continue;
        }
        if (i + per < (int)first || i > (int)last + per || !(t = new_tile(bar, id_)))
            continue;
        SEND(void, BOOL)(K("UIView"), S("setAnimationsEnabled:"), 0);
        SEND(void, Spot)(t, S("setCenter:"), at);
        SEND(void, id)(in, S("addSubview:"), t);
        show_sign(t, edits);
        SEND(void, BOOL)(K("UIView"), S("setAnimationsEnabled:"), 1);
        CFDictionarySetValue(tiles, id_, t);
        SEND(void)(t, S("release"));
        order(id_);
    }
    if (moves)
        commit();
}

static void remove_(id bar, SEL name, CFStringRef id_)
{
    CFArrayRef a;
    CFIndex i;
    id t;

    if (!previews) {
        ((void (*)(id, SEL, CFStringRef))need[REMOVE].apple)(bar, name, id_);
        return;
    }
    if (!id_ || !(a = list_of(bar)) || (i = CFArrayGetFirstIndexOfValue(a, CFRangeMake(0, CFArrayGetCount(a)), id_)) < 0)
        return;
    if ((t = (id)CFDictionaryGetValue(tiles, id_))) {
        (void)SEND(id)(t, S("retain"));                 /* until gone() */
        CFDictionaryRemoveValue(tiles, id_);
        SEND(void, BOOL)(t, S("setUserInteractionEnabled:"), 0);
        begin(0.22, t);
        lift(t, -110);
        commit();
    }
    SEND(void, unsigned)((id)a, S("removeObjectAtIndex:"), (unsigned)i);        /* the bar's own array, as in Apple's method */
    SEND(void, int)(bar, need[VISIBLE].name, 0);
    SEND(void, int)(bar, need[IN_VISIBLE].name, 1);
    SEND(void, int)(bar, need[REFLOW].name, 1);
}

static void reload(id bar, SEL name, CFStringRef id_)
{
    id t;

    if (!previews) {
        ((void (*)(id, SEL, CFStringRef))need[RELOAD].apple)(bar, name, id_);
        return;
    }
    if (!id_)
        return;
    if (!SEND(id, CFStringRef)(bar, need[ICON_FOR].name, id_))
        remove_(bar, need[REMOVE].name, id_);
    else if ((t = (id)CFDictionaryGetValue(tiles, id_))) {          /* its icon has changed: made anew */
        SEND(void)(t, S("removeFromSuperview"));
        CFDictionaryRemoveValue(tiles, id_);
        SEND(void, int)(bar, need[IN_VISIBLE].name, 0);
    }
}

/* 0 = close signs off, 1 = on, 2 = all tiles away */
static void each_tile(int what)
{
    CFIndex i, n = tiles ? CFDictionaryGetCount(tiles) : 0;
    const void **v = n ? malloc((size_t)n * sizeof *v) : 0;

    if (!v)
        return;
    CFDictionaryGetKeysAndValues(tiles, 0, v);
    for (i = 0; i < n; i++)
        if (what == 2)
            SEND(void)((id)v[i], S("removeFromSuperview"));
        else
            show_sign((id)v[i], what);
    free(v);
    if (what == 2)
        CFDictionaryRemoveAllValues(tiles);
}

static void edit(id bar, SEL name, signed char yes)
{
    ((void (*)(id, SEL, int))need[EDIT].apple)(bar, name, yes);
    each_tile(yes != 0);
}

static void clear(id bar, SEL name)
{
    ((void (*)(id, SEL))need[CLEAR].apple)(bar, name);
    opening++;
    each_tile(2);
}

static Extent size(id self, SEL name, int way)
{
    Extent e = ((Extent (*)(id, SEL, int))need[SIZE].apple)(self, name, way);

    if (previews)
        e.h = TALL;
    return e;
}

/* ---- the row above ---- */
static CFStringRef all_text(void)
{
    static const char *const all[4] = { "Close All", "\xe5\x85\xa8\xe9\x83\xa8\xe5\x85\xb3\xe9\x97\xad", "\xe5\x85\xa8\xe9\x83\xa8\xe9\x97\x9c\xe9\x96\x89",
        "\xe3\x81\x99\xe3\x81\xb9\xe3\x81\xa6\xe9\x96\x89\xe3\x81\x98\xe3\x82\x8b" };      /* en, zh-Hans, zh-Hant, ja */
    CFArrayRef a = CFLocaleCopyPreferredLanguages();
    CFStringRef l = a && CFArrayGetCount(a) ? (CFStringRef)CFArrayGetValueAtIndex(a, 0) : 0;
    int k = !l ? 0 : CFStringHasPrefix(l, CFSTR("zh-Hant")) || CFStringHasPrefix(l, CFSTR("zh-TW")) || CFStringHasPrefix(l, CFSTR("zh-HK")) ? 2 :
        CFStringHasPrefix(l, CFSTR("zh")) ? 1 : CFStringHasPrefix(l, CFSTR("ja")) ? 3 : 0;

    drop(a);
    return CFStringCreateWithCString(0, all[k], kCFStringEncodingUTF8);
}

static void song(void)
{
    id media = ONE(MEDIA);
    CFDictionaryRef d = media ? (CFDictionaryRef)leo_playing_info(media) : 0;
    CFTypeRef t = d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(d, CFSTR("title")) : 0;

    SEND(void, id)(title_, S("setText:"), t && CFGetTypeID(t) == CFStringGetTypeID() ? (id)t : 0);
    SEND(void, id)(SEND(id)(play_, S("layer")), S("setContents:"), (id)keys[media && IS(PLAYING, media) ? 3 : 1]);
}
static void song_changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (previews && row && SEND(id)(row, S("window")))  /* only while it is seen; it is asked again when the tray opens */
        song();
}

static void key(id self, SEL name, id button)
{
    id media = ONE(MEDIA);
    int which = SEND(int)(button, S("tag"));

    (void)self, (void)name;
    if (!media)
        return;
    if (which == 1)
        (void)SEND(int)(media, need[PLAY].name);
    else
        (void)SEND(int, int)(media, need[SKIP].name, which ? 1 : -1);
}

/* everything but what is in use: the player while it plays, the phone during a call */
static void close_all(id self, SEL name, id button)
{
    id bar = GET(VIEW, ONE(SHARED)), media = ONE(MEDIA), phone = ONE(PHONE), player = media && IS(PLAYING, media) ? GET(NOW_APP, media) : 0,
        other = media && IS(PLAYING, media) ? leo_playing_app() : 0;
    CFArrayRef a = list_of(bar), copy = a ? CFArrayCreateCopy(0, a) : 0;
    CFStringRef stays = player ? (CFStringRef)GET(NAME_OF, player) : 0, stays2 = other ? (CFStringRef)GET(NAME_OF, other) : 0;
    int call = phone && (IS(ACTIVE, phone) || IS(HELD, phone) || IS(DIALLED, phone));
    CFIndex i;

    (void)self, (void)name, (void)button;
    for (i = 0; copy && i < CFArrayGetCount(copy); i++) {
        CFStringRef id_ = CFArrayGetValueAtIndex(copy, i);
        id t = (id)CFDictionaryGetValue(tiles, id_);
        int fresh = !t;                                 /* a page that was not seen yet has no tile */

        if ((stays && CFEqual(stays, id_)) || (stays2 && CFEqual(stays2, id_)) || (call && CFEqual(id_, CFSTR("com.apple.mobilephone"))) || (fresh && !(t = new_tile(bar, id_))))
            continue;
        if (!fresh)
            (void)SEND(id)(t, S("retain"));
        close_tile(t);
        SEND(void)(t, S("release"));
    }
    drop(copy);
}

static id label(Box b, float points, id text, int way)
{
    id l = SEND(id, Box)(SEND(id)(K("UILabel"), S("alloc")), S("initWithFrame:"), b);

    SEND(void, id)(l, S("setBackgroundColor:"), SEND(id)(K("UIColor"), S("clearColor")));
    SEND(void, id)(l, S("setTextColor:"), SEND(id)(K("UIColor"), S("whiteColor")));
    SEND(void, id)(l, S("setFont:"), SEND(id, float)(K("UIFont"), S("boldSystemFontOfSize:"), points));
    SEND(void, int)(l, S("setTextAlignment:"), way);
    SEND(void, id)(l, S("setText:"), text);
    return l;
}

static id button_at(Box b, SEL what, int tag)
{
    id k = SEND(id, int)(K("UIButton"), S("buttonWithType:"), 0);

    SEND(void, Box)(k, S("setFrame:"), b);
    SEND(void, int)(k, S("setTag:"), tag);
    SEND(void, BOOL)(k, S("setShowsTouchWhenHighlighted:"), 1);
    SEND(void, id, SEL, unsigned)(k, S("addTarget:action:forControlEvents:"), row, what, 1 << 6);
    SEND(void, id)(row, S("addSubview:"), k);
    return k;
}

static int make_row(float w)
{
    id k;
    CFStringRef t;
    CFArrayRef a;
    int i;

    if (row)
        return 1;
    if (!(row = SEND(id, Box)(SEND(id)(K("LeoSwitchRow"), S("alloc")), S("initWithFrame:"), (Box){ 0, 0, w, ROW })))
        return 0;
    SEND(void, int)(row, S("setAutoresizingMask:"), 2);
    for (i = 0; i < 4; i++)
        keys[i] = key_picture(i);
    for (i = 0; i < 3; i++) {
        k = button_at((Box){ 6 + 40 * i, 2, 40, 40 }, S("leoKey:"), i);
        if (i == 1) {                                   /* a view over its button: its picture changes */
            play_ = SEND(id, Box)(SEND(id)(K("UIView"), S("alloc")), S("initWithFrame:"), (Box){ 5.3f, 8, 29.3f, 24 });
            SEND(void, BOOL)(play_, S("setUserInteractionEnabled:"), 0);
            SEND(void, id)(k, S("addSubview:"), play_);
        } else
            (void)add_layer(k, (Box){ 5.3f, 8, 29.3f, 24 }, (id)keys[i]);
    }
    title_ = label((Box){ 130, 2, w - 130 - 92, 40 }, 12, 0, 0);
    SEND(void, int)(title_, S("setAutoresizingMask:"), 2);
    SEND(void, id)(row, S("addSubview:"), title_);
    /* Close All is drawn by UIKit: a segmented control of one part in the style of the bars, dark, that springs back = Apple's dark glossy button */
    t = all_text();
    if ((a = CFArrayCreate(0, (const void **)&t, 1, &kCFTypeArrayCallBacks))) {
        k = SEND(id, CFArrayRef)(SEND(id)(K("UISegmentedControl"), S("alloc")), S("initWithItems:"), a);
        SEND(void, int)(k, S("setSegmentedControlStyle:"), 2);
        SEND(void, id)(k, S("setTintColor:"), grey(0.2f, 1));
        SEND(void, BOOL)(k, S("setMomentary:"), 1);
        SEND(void, BOOL)(k, S("setApportionsSegmentWidthsByContent:"), 0);
        SEND(void, Box)(k, S("setFrame:"), (Box){ w - 88, 7, 78, 30 });
        SEND(void, int)(k, S("setAutoresizingMask:"), 1);
        SEND(void, id, SEL, unsigned)(k, S("addTarget:action:forControlEvents:"), row, S("leoAll:"), 1 << 12);      /* value changed */
        SEND(void, id)(row, S("addSubview:"), k);
        SEND(void)(k, S("release"));
        CFRelease(a);
    }
    drop(t);
    return 1;
}

static void show_row(id bar)
{
    Box b = bounds(bar);

    if (!previews || !make_row(b.w)) {
        if (row)
            SEND(void)(row, S("removeFromSuperview"));
        return;
    }
    SEND(void, Box)(row, S("setFrame:"), (Box){ 0, 0, b.w, ROW });
    SEND(void, id)(bar, S("addSubview:"), row);         /* above the pages */
    song();
}

static void prepare(id bar, SEL name, id ids, signed char first, int way)
{
    show_row(bar);
    ((void (*)(id, SEL, id, int, int))need[PREPARE].apple)(bar, name, ids, first, way);
}

/* ---- the pictures reach their files ---- */
static int allowed(int f, int what, void *with)
{
    int r = fcntl(f, what, with), why = errno;
    char path[1024];

    if (r != -1 || what != F_SETPROTECTIONCLASS)
        return r;
    if ((why == ENOTTY || why == EINVAL) && previews && fcntl(f, F_GETPATH, path) != -1 && strstr(path, "/Library/Caches/Snapshots/"))
        return 0;                                       /* a picture of an app, nothing else */
    errno = why;
    return r;
}

/* SpringBoard's own pointer to fcntl, in the main program only; its frameworks and the apps keep theirs */
static void write_pictures(void)
{
    const struct mach_header *top = _dyld_get_image_header(0);
    uintptr_t slide = (uintptr_t)_dyld_get_image_vmaddr_slide(0), link = 0;
    const struct load_command *c;
    const struct symtab_command *names = 0;
    const struct dysymtab_command *order_ = 0;
    uint32_t i, k, n;
    int pass;

    if (!top || top->magic != MH_MAGIC || top->filetype != MH_EXECUTE)
        return;
    for (pass = 0; pass < 2; pass++)
        for (i = 0, c = (const void *)(top + 1); i < top->ncmds; i++, c = (const void *)((const char *)c + c->cmdsize)) {
            const struct segment_command *s = (const void *)c;
            const struct section *part = (const void *)(s + 1);

            if (!pass && c->cmd == LC_SYMTAB)
                names = (const void *)c;
            else if (!pass && c->cmd == LC_DYSYMTAB)
                order_ = (const void *)c;
            else if (!pass && c->cmd == LC_SEGMENT && !strcmp(s->segname, SEG_LINKEDIT))
                link = slide + s->vmaddr - s->fileoff;
            else if (pass && link && names && order_ && c->cmd == LC_SEGMENT && !strcmp(s->segname, SEG_DATA))
                for (k = 0; k < s->nsects; k++) {
                    const uint32_t *which = (const uint32_t *)(link + order_->indirectsymoff) + part[k].reserved1;
                    void **to = (void **)(slide + part[k].addr);

                    if ((part[k].flags & SECTION_TYPE) != S_LAZY_SYMBOL_POINTERS && (part[k].flags & SECTION_TYPE) != S_NON_LAZY_SYMBOL_POINTERS)
                        continue;
                    for (n = 0; n < part[k].size / sizeof *to; n++)
                        if (which[n] < names->nsyms &&
                            !strcmp((const char *)(link + names->stroff) + ((const struct nlist *)(link + names->symoff))[which[n]].n_un.n_strx, "_fcntl"))
                            to[n] = (void *)allowed;
                }
        }
}

/* ---- the choice ---- */
static int classes(void)
{
    Class view = (Class)objc_getClass("UIView"), t = objc_allocateClassPair(view, "LeoTile", 0), r = objc_allocateClassPair(view, "LeoSwitchRow", 0);

    if (!t || !r)
        return 0;
    (void)class_addMethod(t, S("icon"), (IMP)icon_of, "@8@0:4");
    (void)class_addMethod(t, S("leoTap:"), (IMP)tap, "v12@0:4@8");
    (void)class_addMethod(t, S("leoHold:"), (IMP)hold, "v12@0:4@8");
    (void)class_addMethod(t, S("leoPull:"), (IMP)pull, "v12@0:4@8");
    (void)class_addMethod(t, S("leoGone:finished:context:"), (IMP)gone, "v20@0:4@8@12^v16");
    (void)class_addMethod(t, S("gestureRecognizerShouldBegin:"), (IMP)may_begin, "c12@0:4@8");
    objc_registerClassPair(t);
    (void)class_addMethod(r, S("leoKey:"), (IMP)key, "v12@0:4@8");
    (void)class_addMethod(r, S("leoAll:"), (IMP)close_all, "v12@0:4@8");
    objc_registerClassPair(r);
    return 1;
}

static void switched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static const IMP ours[HOOKS] = { (IMP)size, (IMP)prepare, (IMP)layout, (IMP)remove_, (IMP)reload, (IMP)edit, (IMP)clear };
    CFTypeRef v;
    int now = 0, i;
    id controller, bar;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    v = CFPreferencesCopyAppValue(CFSTR(X_SWITCHER), HD2_DOMAIN);
    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &now);
    drop(v);
    now = now == SWITCHER_PREVIEWS;
    if (now == previews)
        return;
    if (!hooked) {
        if (!(tiles = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks)) || !classes())
            return;
        for (i = 0; i < HOOKS; i++) {
            need[i].apple = method_getImplementation(need[i].method);
            (void)method_setImplementation(need[i].method, ours[i]);
        }
        hooked = 1;
        write_pictures();
        CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &row, song_changed, CFSTR("SBMediaNowPlayingChangedNotification"), 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
    }
    controller = ONE(SHARED_IF);
    bar = controller ? GET(VIEW, controller) : 0;
    if (bar)
        clear(bar, need[CLEAR].name);                   /* what stands in it is of the other kind */
    previews = now;
    if (bar) {                                          /* it lives as long as SpringBoard: its height follows here, not when it opens */
        Box b = STRET(Box)(bar, S("frame"));

        b.h = STRET(Extent, int)((id)need[SIZE].owner, need[SIZE].name, b.w > 400 ? 3 : 1).h;
        SEND(void, Box)(bar, S("setFrame:"), b);
        show_row(bar);
    }
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    if (done++)
        return;
    switched(c, o, n, obj, info);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &previews, switched, CFSTR(EXTRAS_CHANGED), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}

/* For the state of EXTRAS_READY (bit 0x400): 1 = all methods are as expected and this start is not held back. Right after the constructors, not before. */
int switcher_ready(void) { return scroll_at != 0; }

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
    if (!(scroll_at = class_getInstanceVariable(need[PREPARE].owner, "_scrollView")))
        return;
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &hooked, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
