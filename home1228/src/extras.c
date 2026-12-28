/* Extras of the home screen and the status bar (Settings > HTC HD2 > Extras, extras_choice.h).
 * Linked into leo-search.dylib (SpringBoard) beside its other, unchanged sources.
 *
 * Status bar: SpringBoard sends one block of values to every app (+[UIStatusBarServer postStatusBarData:withActions:]). Here a copy
 *   of it goes out with other words in it, so the bar of every app follows and UIKit draws everything itself.
 *   Seconds: a timer on the full second, only while the screen is lit and the bar has a clock (the lock screen has none).
 *   Full bar: Wi-Fi name and dBm of our driver, temperature and sky of the city chosen in Weather, battery percent. Something not
 *   known, or weather older than WEATHER_AGE, is left out.
 * Dock: room for five; with four or fewer icons it is laid out as before.
 * Pages: the icons of the two pages that are seen are turned while they move (sublayerTransform, drawn by the GPU).
 * Shape: 320x480 points are shown on 480x800 pixels, 11 % too tall. The picture inside an icon view is made 10 % lower; its place and the
 *   place of the finger stay. The four rows of a page stand 79 points apart instead of 88 (iPhone 4: 88 to 76 across), what gets free goes
 *   above and below them alike; the rows of an open folder 68 instead of 76. SpringBoard takes the finger's row from the same numbers.
 * Home: SpringBoard takes "no app in front" for "Setup.app in front", because this system has no Setup.app, and then ignores Home.
 *
 * A choice that is off changes no method: the methods are replaced when it is switched on for the first time.
 * After a crash of SpringBoard (kern.leocheck) one start runs without all of this; the page is told (EXTRAS_READY).
 * Main thread only. A part with a method missing or of another type stays off; the others work. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <math.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include "extras_choice.h"
#include "leo_check.h"

extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(mach_port_t, CFStringRef, CFAllocatorRef, uint32_t);
extern kern_return_t IOObjectRelease(mach_port_t);

typedef struct { float x, y; } Spot;
typedef struct { float x, y, w, h; } Box;
typedef struct { float m[16]; } Turn;                  /* CATransform3D: m[4 * row + column] */

enum { POST, MANAGER, REPOST, TIME, SERVICE, AWAY, DARK,                 /* bar */
       COLUMNS, IN_ROW, SIDE, VISIBLE,                                   /* dock */
       ICONS, SCROLLED, SCROLLER, OFFSET, LIST_AT, FRAME, LAYER, TURN, RESTED,      /* pages */
       NEW_ICON, ABOVE, BELOW, ROWS, FOLDER,                             /* shape */
       SUSPEND, SETUP,                                                   /* home */
       DOCK, DIRTY, LAYOUT, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '+', "UIStatusBarServer", "postStatusBarData:withActions:", "v16@0:4^{?=[24c][64c]ii[100c][100c][2[100c]][1024c]IiiIiI[150c]iib1b1b1[256c]b1b1b1b1}8i12", 0, 0, 0, 0 },
    { '+', "SBStatusBarDataManager", "sharedDataManager", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_postData", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_updateTimeString", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_updateServiceItem", "v8@0:4", 0, 0, 0, 0 },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isDimmed", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBDockIconListView", "iconColumnsForInterfaceOrientation:", "I12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBDockIconListView", "iconsInRowForSpacingCalculation", "I8@0:4", 0, 0, 0, 0 },
    { '-', "SBDockIconListView", "sideIconInset", "f8@0:4", 0, 0, 0, 0 },
    { '-', "SBDockIconListView", "visibleIconsInDock", "i8@0:4", 0, 0, 0, 0 },
    { '+', "SBIconController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "scrollViewDidScroll:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "scrollView", "@8@0:4", 0, 0, 0, 0 },
    { '-', "UIScrollView", "contentOffset", "{CGPoint=ff}8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "rootIconListAtIndex:", "@12@0:4i8", 0, 0, 0, 0 },
    { '-', "UIView", "frame", "{CGRect={CGPoint=ff}{CGSize=ff}}8@0:4", 0, 0, 0, 0 },
    { '-', "UIView", "layer", "@8@0:4", 0, 0, 0, 0 },
    { '-', "CALayer", "setSublayerTransform:", "v72@0:4{CATransform3D=ffffffffffffffff}8", 0, 0, 0, 0 },
    { '-', "SBIconController", "_scrollingDidFinish", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconView", "initWithDefaultSize", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "topIconInset", "f8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "bottomIconInset", "f8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "iconRowsForCurrentOrientation", "I8@0:4", 0, 0, 0, 0 },
    { '-', "SBFolderView", "_contentHeightForRows:", "f12@0:4I8", 0, 0, 0, 0 },
    { '-', "SBUIController", "_handleButtonEventToSuspendDisplays:displayWasSuspendedOut:", "c16@0:4c8^c12", 0, 0, 0, 0 },
    { '-', "SBApplicationController", "setupApplication", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "dock", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "setIconsNeedLayout", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "layoutIconsNow", "v8@0:4", 0, 0, 0, 0 },
};

#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define WEATHER CFSTR("/var/mobile/Library/Preferences/com.apple.weather")
#define WEATHER_AGE (6 * 3600.0)
#define SLOW 10                 /* seconds between two looks at Wi-Fi */
#define SKY_LOOKS 6             /* the weather file at every sixth of them */
#define TO(i, o) ((void (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define GET(i, o) ((id (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define YES_(b) (((b) & 0xff) != 0)
#define SHARED(i) GET(i, (id)need[i].owner)

static int seconds, bar, five, pages, shape;           /* the choices */
static int up;                                         /* SpringBoard has started */

/* ---- status bar ---- */
enum { ITEMS = 24, BAR_BYTES = 0x7ac, AT_TIME = 0x18, AT_NAME = 0x60, AT_CONTENT = 0x5f0, AT_RSSI = 0x5f4, AT_CHARGE = 0x600, AT_PERCENT = 0x608, AT_BITS = 0x7a8,
       SHOW_TIME = 0, SHOW_NAME = 4, SHOW_BATTERY = 6, SHOW_PERCENT = 7, SHOW_NOT_CHARGING = 8, BIT_RSSI = 0x400 };
static char net[33], sky[40];
static int dbm, clock_shown;
static CFRunLoopTimerRef beat;
static double every;

static int number(CFDictionaryRef d, CFStringRef key, int *n)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);

    return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, n);
}

/* name and strength of the network of our own Wi-Fi driver; 4 = connected */
static void look_net(void)
{
    mach_port_t s = IOServiceGetMatchingService(0, IOServiceMatching("IOS6LeoWiFiController"));
    CFTypeRef d = s ? IORegistryEntryCreateCFProperty(s, CFSTR("HD2WiFiStatus"), 0, 0) : 0;
    int state = 0;

    if (s)
        (void)IOObjectRelease(s);
    net[0] = 0;
    if (d && CFGetTypeID(d) == CFDictionaryGetTypeID() && number((CFDictionaryRef)d, CFSTR("State"), &state) && state == 4 &&
        number((CFDictionaryRef)d, CFSTR("RSSI"), &dbm)) {
        CFTypeRef name = CFDictionaryGetValue((CFDictionaryRef)d, CFSTR("SSID"));
        CFIndex n = name && CFGetTypeID(name) == CFDataGetTypeID() ? CFDataGetLength((CFDataRef)name) : 0;

        if (n > 0 && n < (CFIndex)sizeof net) {
            CFStringRef good = CFStringCreateWithBytes(0, CFDataGetBytePtr((CFDataRef)name), n, kCFStringEncodingUTF8, 0);

            if (good) {
                memcpy(net, CFDataGetBytePtr((CFDataRef)name), (size_t)n);
                net[n] = 0;
                CFRelease(good);
            }
        }
    }
    if (d)
        CFRelease(d);
}

static CFTypeRef pref(CFStringRef key, CFStringRef domain, CFTypeID type)
{
    CFTypeRef v = CFPreferencesCopyAppValue(key, domain);

    if (v && CFGetTypeID(v) != type) {
        CFRelease(v);
        v = 0;
    }
    return v;
}

static int choice(CFStringRef key, int otherwise, int end)
{
    CFTypeRef v = CFPreferencesCopyAppValue(key, HD2_DOMAIN);
    int n = otherwise;

    if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
        n = CFBooleanGetValue((CFBooleanRef)v);
    else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n);
    if (v)
        CFRelease(v);
    return n >= 0 && n < end ? n : otherwise;
}

/* Yahoo's numbers for the sky, the ones Weather keeps in BigIcon */
static const char *sign(int code)
{
    if (code <= 4 || (code >= 37 && code <= 39) || code == 45 || code == 47)
        return "\xE2\x9A\xA1";                         /* storm */
    if ((code >= 5 && code <= 8) || (code >= 13 && code <= 18) || (code >= 41 && code <= 43) || code == 46 || code == 25)
        return "\xE2\x9B\x84";                         /* snow, ice */
    if ((code >= 9 && code <= 12) || code == 35 || code == 40)
        return "\xE2\x98\x94";                         /* rain */
    if (code == 31 || code == 33)
        return "\xF0\x9F\x8C\x99";                     /* clear night */
    if (code == 32 || code == 34 || code == 36)
        return "\xE2\x98\x80\xEF\xB8\x8F";             /* sun */
    if (code == 28 || code == 30 || code == 44)
        return "\xE2\x9B\x85";                         /* sun and clouds */
    return code >= 19 && code <= 29 ? "\xE2\x98\x81\xEF\xB8\x8F" : "";
}

/* what Weather itself saved for the city it shows */
static void look_sky(void)
{
    CFTypeRef list, active, shown, unit, t, when;
    CFDictionaryRef city = 0;
    int i = 0, is_c = 0, want_c, code = -1;
    double degrees = 0;
    char text[16];

    sky[0] = 0;
    (void)CFPreferencesAppSynchronize(WEATHER);
    list = pref(CFSTR("Cities"), WEATHER, CFArrayGetTypeID());
    active = pref(CFSTR("ActiveCity"), WEATHER, CFNumberGetTypeID());
    if (active) {
        (void)CFNumberGetValue((CFNumberRef)active, kCFNumberIntType, &i);
        CFRelease(active);
    }
    if (list && CFArrayGetCount((CFArrayRef)list) > 0) {
        shown = CFArrayGetValueAtIndex((CFArrayRef)list, i >= 0 && i < CFArrayGetCount((CFArrayRef)list) ? i : 0);
        if (shown && CFGetTypeID(shown) == CFDictionaryGetTypeID())
            city = (CFDictionaryRef)shown;
    }
    t = city ? CFDictionaryGetValue(city, CFSTR("Temperature")) : 0;
    when = city ? CFDictionaryGetValue(city, CFSTR("UpateTime")) : 0;           /* Apple's own spelling */
    if (t && when && CFGetTypeID(when) == CFDateGetTypeID() && fabs(CFAbsoluteTimeGetCurrent() - CFDateGetAbsoluteTime((CFDateRef)when)) < WEATHER_AGE) {
        int good = 0;

        if (CFGetTypeID(t) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)t, text, sizeof text, kCFStringEncodingUTF8)) {
            char *end;

            degrees = strtod(text, &end);
            good = end != text;
        } else if (CFGetTypeID(t) == CFNumberGetTypeID()) {
            good = CFNumberGetValue((CFNumberRef)t, kCFNumberDoubleType, &degrees);
        }
        (void)number(city, CFSTR("BigIcon"), &code);
        unit = CFDictionaryGetValue(city, CFSTR("DataIsCelsius"));
        if (unit && CFGetTypeID(unit) == CFBooleanGetTypeID())
            is_c = CFBooleanGetValue((CFBooleanRef)unit);
        else
            (void)number(city, CFSTR("DataIsCelsius"), &is_c);
        want_c = CFPreferencesGetAppBooleanValue(CFSTR("Celsius"), WEATHER, 0);
        if (want_c && !is_c)
            degrees = (degrees - 32) / 1.8;
        else if (!want_c && is_c)
            degrees = degrees * 1.8 + 32;
        if (good && degrees > -200 && degrees < 200)
            (void)snprintf(sky, sizeof sky, "%d\xC2\xB0%s", (int)floor(degrees + 0.5), sign(code));
    }
    if (list)
        CFRelease(list);
}

/* "9:41 AM" -> "9:41:07 AM": behind the two digits of the minutes; other digits than 0-9 stay as they are */
static void put_seconds(char *t)
{
    char rest[64];
    size_t i, n = strnlen(t, 64);
    int s = (int)fmod(floor(CFAbsoluteTimeGetCurrent() + 0.02), 60);

#define DIGIT(c) ((c) >= '0' && (c) <= '9')
    for (i = 1; i + 2 < n; i++)
        if (DIGIT(t[i - 1]) && (t[i] == ':' || t[i] == '.') && DIGIT(t[i + 1]) && DIGIT(t[i + 2]))
            break;
    if (i + 2 >= n || n + 3 >= 64 || s < 0)
        return;
    strlcpy(rest, t + i + 3, sizeof rest);
    (void)snprintf(t + i + 3, 64 - (i + 3), "%c%02d%s", t[i], s, rest);
}

static void run_beat(void);

static void post(id self, SEL name, const char *data, int actions)
{
    static union { char b[BAR_BYTES]; int word[BAR_BYTES / 4]; } own;
    char was[150];

    clock_shown = data[SHOW_TIME] != 0;
    if (seconds || bar) {
        run_beat();
        memcpy(own.b, data, sizeof own.b);
        if (seconds && clock_shown)
            put_seconds(own.b + AT_TIME);
        if (bar && net[0]) {
            own.b[SHOW_NAME] = 1;
            strlcpy(own.b + AT_NAME, net, 100);
            own.word[AT_CONTENT / 4] = 0;
            own.word[AT_RSSI / 4] = dbm;
            own.word[AT_BITS / 4] |= BIT_RSSI;
        }
        if (bar && own.b[SHOW_BATTERY] && !own.b[SHOW_NOT_CHARGING]) {
            if (own.b[SHOW_PERCENT])
                strlcpy(was, own.b + AT_PERCENT, sizeof was);
            else
                (void)snprintf(was, sizeof was, "%d%%", own.word[AT_CHARGE / 4]);
            (void)snprintf(own.b + AT_PERCENT, 150, "%s%s%s", sky, sky[0] ? "  " : "", was);
            own.b[SHOW_PERCENT] = 1;
        }
        data = own.b;
    }
    ((void (*)(id, SEL, const void *, int))need[POST].imp)(self, name, data, actions);
}

static void stop_beat(void)
{
    if (beat) {
        CFRunLoopTimerInvalidate(beat);
        CFRelease(beat);
    }
    beat = 0;
}

static int lit(void)
{
    id away = SHARED(AWAY);

    return away && !YES_(((int (*)(id, SEL))objc_msgSend)(away, need[DARK].name));
}

static void tick(CFRunLoopTimerRef t, void *info)
{
    static int count, looks;
    id manager;

    (void)t, (void)info;
    if (!lit() || !(clock_shown || bar)) {
        stop_beat();
        return;
    }
    manager = SHARED(MANAGER);
    if (bar && (every > 1 || ++count >= SLOW)) {
        count = 0;
        look_net();
        if (++looks >= SKY_LOOKS) {
            looks = 0;
            look_sky();
        }
    }
    if (seconds && (int)fmod(floor(CFAbsoluteTimeGetCurrent() + 0.02), 60) == 0)
        TO(TIME, manager);              /* the new minute first; SpringBoard's own timer comes a little later */
    TO(REPOST, manager);
}

/* on the full second. One beat for all: 1 s with seconds, SLOW without. Default mode only: nothing in between while a finger moves
 * the home screen, the clock goes on when the finger is up */
static void run_beat(void)
{
    double want = seconds && clock_shown ? 1 : bar ? SLOW : 0;

    if (!up || (beat && want == every))
        return;
    if (!want || !lit()) {
        stop_beat();
        return;
    }
    stop_beat();
    if (bar) {
        look_net();
        look_sky();
    }
    every = want;
    beat = CFRunLoopTimerCreate(0, floor(CFAbsoluteTimeGetCurrent()) + 1.005, want, 0, 0, tick, 0);
    if (beat)
        CFRunLoopAddTimer(CFRunLoopGetMain(), beat, kCFRunLoopDefaultMode);
}

/* ---- dock ---- */
static int in_dock(id dock) { return ((int (*)(id, SEL))objc_msgSend)(dock, need[VISIBLE].name); }
static unsigned columns(id self, SEL name, int way)
{
    unsigned n = ((unsigned (*)(id, SEL, int))need[COLUMNS].imp)(self, name, way);

    return five && n == 4 ? 5 : n;
}
static unsigned in_row(id self, SEL name)
{
    unsigned n = ((unsigned (*)(id, SEL))need[IN_ROW].imp)(self, name);

    return five && n == 5 && in_dock(self) <= 4 ? 4 : n;
}
static float side(id self, SEL name)
{
    return five && in_dock(self) > 4 ? 4 : ((float (*)(id, SEL))need[SIDE].imp)(self, name);
}

/* ---- pages ---- */
static const Turn flat = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };

static Turn times(Turn a, Turn b)                       /* a first, then b */
{
    Turn r;
    int i, k;

    for (i = 0; i < 4; i++)
        for (k = 0; k < 4; k++)
            r.m[4 * i + k] = a.m[4 * i] * b.m[k] + a.m[4 * i + 1] * b.m[4 + k] + a.m[4 * i + 2] * b.m[8 + k] + a.m[4 * i + 3] * b.m[12 + k];
    return r;
}
static Turn move(float x, float z) { Turn t = flat; t.m[12] = x; t.m[14] = z; return t; }
static Turn size(float s) { Turn t = flat; t.m[0] = t.m[5] = s; return t; }
static Turn about_y(float a) { Turn t = flat; t.m[0] = t.m[10] = cosf(a); t.m[2] = -sinf(a); t.m[8] = sinf(a); return t; }

/* off: how far the page is from its place, in pages; -1 left, 0 there, 1 right */
static Turn look_of(int effect, float off, float w)
{
    static const float pi = 3.14159265f;
    Turn eye = flat, t = flat;
    float far = off < 0 ? -off : off;

    eye.m[11] = -1.0f / 700;
    switch (effect) {
    case PAGES_FLIP:            /* one sheet that turns in its place: the other side is the next page */
        if (far >= 0.5f)
            return size(0);
        t = times(times(about_y(off * pi), eye), move(-off * w, 0));
        break;
    case PAGES_CUBE:            /* two sides of a box */
        t = times(times(times(move(0, w / 2), about_y(off * pi / 2)), move(0, -w / 2)), eye);
        t = times(t, move(-off * w, 0));
        if (far >= 0.999f)
            return flat;
        break;
    case PAGES_CARDS:           /* the page that goes stays below and gets smaller, the other slides over it */
        if (off < 0)
            t = times(size(1 - 0.35f * far), move(-off * w * 0.75f, 0));
        break;
    case PAGES_SHRINK:
        t = size(1 - 0.5f * far);
        break;
    }
    return t;
}

static int turned;              /* pages may stand turned */

static void turn(id icons, id scroller, int effect)
{
    Spot at = ((Spot (*)(id, SEL))objc_msgSend_stret)(scroller, need[OFFSET].name);
    int i;

    for (i = 0; i < 32; i++) {
        id list = ((id (*)(id, SEL, int))objc_msgSend)(icons, need[LIST_AT].name, i);
        Box f;
        float off;
        Turn t = flat;

        if (!list)
            break;
        f = ((Box (*)(id, SEL))objc_msgSend_stret)(list, need[FRAME].name);
        off = f.w > 0 ? (f.x - at.x) / f.w : 0;
        if (effect && off > -1 && off < 1 && (off < -0.002f || off > 0.002f))
            t = look_of(effect, off, f.w);
        ((void (*)(id, SEL, Turn))objc_msgSend)(GET(LAYER, list), need[TURN].name, t);
    }
    turned = effect != 0;
}

static void scrolled(id self, SEL name, id scroller)
{
    ((void (*)(id, SEL, id))need[SCROLLED].imp)(self, name, scroller);
    if (scroller && (pages || turned) && scroller == GET(SCROLLER, self))
        turn(self, scroller, pages);
}

static void rested(id self, SEL name)
{
    ((void (*)(id, SEL))need[RESTED].imp)(self, name);
    if (turned && GET(SCROLLER, self))
        turn(self, GET(SCROLLER, self), 0);
}

/* ---- shape ---- */
static id new_icon(id self, SEL name)
{
    id icon = ((id (*)(id, SEL))need[NEW_ICON].imp)(self, name);
    Turn t = flat;

    t.m[5] = 0.9f;              /* 480 / 320 : 800 / 480 */
    if (icon && shape)
        ((void (*)(id, SEL, Turn))objc_msgSend)(GET(LAYER, icon), need[TURN].name, t);
    return icon;
}

/* 3 gaps of 9 points less = 13 + 14, whole points: SpringBoard rounds down. Dock, folder and Newsstand are classes of their own that come
 * here too */
static float inset(id self, SEL name, int which, float more)
{
    float f = ((float (*)(id, SEL))need[which].imp)(self, name);

    return object_getClass(self) == need[ABOVE].owner && ((unsigned (*)(id, SEL))objc_msgSend)(self, need[ROWS].name) == 4 ? f + more : f;
}
static float above(id self, SEL name) { return inset(self, name, ABOVE, 13); }
static float below(id self, SEL name) { return inset(self, name, BELOW, 14); }
static float folder_height(id self, SEL name, unsigned rows)
{
    float f = ((float (*)(id, SEL, unsigned))need[FOLDER].imp)(self, name, rows);

    return object_getClass(self) == need[FOLDER].owner && rows > 1 && rows < 5 ? f - 8 * (float)(rows - 1) : f;
}

/* ---- home ---- */
static int asked;

/* SpringBoard's own "the setup assistant has to run" (0xc3be0; only that file has it, so its code is compared first). While it is
 * true the answer of setupApplication would be opened as an app: then nothing is changed. */
static int (*setup_needed)(void);
static int find_setup_needed(void)
{
    static const unsigned char code[16] = { 0x4c, 0xf2, 0xc4, 0x00, 0xc0, 0xf2, 0x1a, 0x00, 0x78, 0x44, 0x90, 0xf9, 0x00, 0x00, 0x70, 0x47 };
    Dl_info file;
    uintptr_t at;

    if (!dladdr((const void *)need[SUSPEND].imp, &file) || ((uintptr_t)need[SUSPEND].imp & ~(uintptr_t)1) - (uintptr_t)file.dli_fbase != 0x144cc)
        return 0;                       /* another file, or somebody else has replaced it already */
    at = (uintptr_t)file.dli_fbase + 0xc2be0;
    if (memcmp((const void *)at, code, sizeof code))
        return 0;
    setup_needed = (int (*)(void))(at | 1);
    return 1;
}
static id setup(id self, SEL name)
{
    id app = ((id (*)(id, SEL))need[SETUP].imp)(self, name);

    if (!app && asked) {
        asked = 0;
        return self;            /* only compared with the app in front there; no app is equal to it */
    }
    return app;
}
static int suspend(id self, SEL name, int event, char *was)
{
    int r;

    asked = !YES_(setup_needed());
    r = ((int (*)(id, SEL, int, char *))need[SUSPEND].imp)(self, name, event, was);
    asked = 0;
    return r;
}

/* ---- start ---- */
static int bar_on, dock_on, pages_on, held;             /* possible here; held = this start runs without */

#define HOOK(i, f) method_setImplementation(need[i].method, (IMP)(f))

static void hook(void)
{
    static int bar_done, dock_done, pages_done;

    if ((seconds || bar) && !bar_done++)
        HOOK(POST, post);
    if (five && !dock_done++) {
        HOOK(COLUMNS, columns);
        HOOK(IN_ROW, in_row);
        HOOK(SIDE, side);
    }
    if (pages && !pages_done++) {
        HOOK(SCROLLED, scrolled);
        HOOK(RESTED, rested);
    }
}

static void read_choices(void)
{
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    seconds = bar_on ? choice(CFSTR(X_SECONDS), 0, 2) : 0;
    bar = bar_on ? choice(CFSTR(X_BAR), 0, 2) : 0;
    five = dock_on ? choice(CFSTR(X_DOCK), 0, 2) : 0;
    pages = pages_on ? choice(CFSTR(X_PAGES), 0, PAGES_END) : 0;
    hook();
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    int was = five, bar_was = seconds || bar;
    id dock;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    read_choices();
    if (was && !five && (dock = GET(DOCK, SHARED(ICONS))) && in_dock(dock) > 4)
        five = 1;                       /* the fifth icon keeps its place until SpringBoard starts again */
    if (bar_was || seconds || bar) {
        stop_beat();                    /* run_beat() looks at Wi-Fi and weather when it starts */
        TO(REPOST, SHARED(MANAGER));
    }
    if (was != five && (dock = GET(DOCK, SHARED(ICONS)))) {
        TO(DIRTY, dock);
        TO(LAYOUT, dock);
    }
}

static int all(int from, int to)
{
    for (; from <= to; from++)
        if (!need[from].imp)
            return 0;
    return 1;
}

/* 1 = SpringBoard crashed since the last start that asked here. The mark is a number in a file: written after a crash only */
static int crashed(void)
{
    static const char mark[] = "/tmp/leo-extras-crash";
    struct leo_check_state now;
    size_t bytes = sizeof now;
    unsigned seen = 0;
    FILE *f;

    if (sysctlbyname("kern.leocheck", &now, &bytes, 0, 0) || bytes != sizeof now || now.version != LEO_CHECK_VERSION)
        return 0;
    if (!now.board_crashes) {
        (void)unlink(mark);             /* from an earlier start of the phone */
        return 0;
    }
    if ((f = fopen(mark, "r"))) {
        if (fscanf(f, "%u", &seen) != 1)
            seen = 0;
        (void)fclose(f);
    }
    if (seen == now.board_crashes)
        return 0;
    if (!(f = fopen(mark, "w")))
        return 0;                       /* no mark, no pause: it would never end */
    (void)fprintf(f, "%u", now.board_crashes);
    return !fclose(f);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    int token;

    if (done++)
        return;
    up = 1;
    if (!held) {
        if (seconds || bar)
            TO(REPOST, SHARED(MANAGER));
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &beat, changed, CFSTR(EXTRAS_CHANGED), 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
    }
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (!notify_register_check(EXTRAS_READY, &token))
        (void)notify_set_state(token, EXTRAS_VERSION | (held ? EXTRAS_HELD : 0));
}

/* before the first icon is made: when the library is loaded, the classes of SpringBoard are there */
__attribute__((constructor)) static void start(void)
{
    int i;

    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &every, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
    held = crashed();
    if (held)
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].owner = k;
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        need[i].imp = types && !strcmp(types, need[i].types) ? method_getImplementation(need[i].method) : 0;
    }
    bar_on = all(POST, DARK);
    dock_on = all(COLUMNS, VISIBLE) && all(DOCK, LAYOUT) && need[ICONS].imp;
    pages_on = all(ICONS, RESTED);
    read_choices();
    shape = need[NEW_ICON].imp && need[LAYER].imp && need[TURN].imp ? choice(CFSTR(X_SHAPE), 1, 2) : 0;
    if (shape) {
        HOOK(NEW_ICON, new_icon);
        if (all(ABOVE, FOLDER)) {
            HOOK(ABOVE, above);
            HOOK(BELOW, below);
            HOOK(FOLDER, folder_height);
        }
    }
    if (all(SUSPEND, SETUP) && find_setup_needed()) {
        HOOK(SUSPEND, suspend);
        HOOK(SETUP, setup);
    }
}
