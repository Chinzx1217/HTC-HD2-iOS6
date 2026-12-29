/* Extras of the home screen and the status bar (Settings > HTC HD2 > Extras, extras_choice.h).
 * Linked into leo-search.dylib (SpringBoard) beside its other, unchanged sources.
 *
 * Status bar: SpringBoard sends one block of values to every app (+[UIStatusBarServer postStatusBarData:withActions:]). Here a copy
 *   of it goes out with other words in it, so the bar of every app follows and UIKit draws everything itself.
 *   Seconds: a timer on the full second, only while the screen is lit and the bar has a clock (the lock screen has none).
 *   Left: Wi-Fi name and dBm of our driver. Right: temperature and sky of the city chosen in Weather, then Apple's battery percent. Something not
 *   known, or weather older than WEATHER_AGE, is left out. UIKit drops a whole item that does not fit beside the clock (the percent first),
 *   so the words are measured here before: the name is cut with "...", the weather loses its gaps, then its sign, then goes.
 *   Every app draws its own bar, so the sign has to be a letter: UIKit asks for emoji there (0x32f4a0aa), they come in their own colours.
 *   Older than SKY_NEW: weather_renew() of htcclock.c asks for new weather, for the clock and the bar together.
 *   Speed: a sign of its own behind the Wi-Fi sign (barspeed.c), every 2 s. No room for all: the dBm go first, then the name is cut.
 *   New style: the block tells every bar to draw two halves of ours (barsigns.c, in leo-back.dylib for the apps) in the place of Apple's items;
 *   a program without that library knows nothing of it and shows the bar of iOS 6, which is in the same block.
 * Dock: five, like the HD2 with iOS in the picture of the owner: five equal places, App Store, Messages, Music, Safari, Mail, and the icons as
 *   seen from inside a drum: the outer ones nearer. Filled once, when it is switched on; the old dock comes back when it is switched off.
 *   In the dock an app let go on an app makes no folder in iOS 6 (0x11b30e); it goes in at that place.
 * Pages: the two pages that are seen, or every icon on them, are turned while they move (sublayerTransform, drawn by the GPU). Not while icons
 *   are being arranged.
 * Shape: 320x480 points are shown on 480x800 pixels, 11 % too tall. The picture inside an icon view is made 10 % lower; its place and the
 *   place of the finger stay, and so do the rows (owner, 28 Dec: closer rows leave too much empty above and below).
 * Home: SpringBoard takes "no app in front" for "Setup.app in front", because this system has no Setup.app, and then ignores Home.
 *
 * A choice that is off changes no method: the methods are replaced when it is switched on for the first time.
 * After a crash of SpringBoard everything comes back as it was set. Only three quick ones in a row bring one start without all of this (crashcount.h):
 *   the page is told (EXTRAS_READY) and so is the owner, who can end the pause with one tap.
 * Battery: the number of our driver, the one the page "Hardware Check" shows. Apple's bar shows more: UIKit bends the number (_UIDeviceBatteryDisplayLevel,
 *   0.20 0.20, 0.90 1.00), 34 becomes 36.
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
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <syslog.h>
#include <unistd.h>
#include "barsigns.h"
#include "barspeed.h"
#include "crashcount.h"
#include "dockcopy.h"
#include "extras_choice.h"
#include "leo_check.h"
#include "leo_gps.h"
#ifdef HAS_SWITCHER
#include "switcher.h"
#else
#define switcher_ready() 0
#endif

extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(mach_port_t, CFStringRef, CFAllocatorRef, uint32_t);
extern kern_return_t IOObjectRelease(mach_port_t);

typedef struct { float x, y; } Spot;
typedef struct { float x, y, w, h; } Box;
typedef struct { float m[16]; } Turn;                  /* CATransform3D: m[4 * row + column] */

enum { POST, MANAGER, REPOST, TIME, SERVICE, AWAY, DARK,                 /* bar */
       COLUMNS, SIDE, VISIBLE,                                           /* dock */
       ICONS, SCROLLED, SCROLLER, OFFSET, LIST_AT, FRAME, LAYER, TURN, RESTED,      /* pages */
       NEW_ICON,                                                         /* shape */
       KIDS, MIDDLE, ALPHA, EDITING,                                     /* pages, more */
       SUSPEND, SETUP,                                                   /* home */
       DOCK, DIRTY, LAYOUT, FIT, IMPORT, MODEL, ROOT, STATE, FOLDER_OPEN, SAVED, COUNT };
int extras_held(void);
int extras_wifi(void);
int extras_charge(void);
extern int weather_celsius(void);                       /* htcclock.c */
extern void weather_renew(void);                       /* htcclock.c */
extern CFDictionaryRef weather_city(void);             /* the city Weather shows, also the local one; htcclock.c */
extern int weather_code_now(CFDictionaryRef city, int code);

static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '+', "UIStatusBarServer", "postStatusBarData:withActions:", "v16@0:4^{?=[24c][64c]ii[100c][100c][2[100c]][1024c]IiiIiI[150c]iib1b1b1[256c]b1b1b1b1}8i12", 0, 0, 0, 0 },
    { '+', "SBStatusBarDataManager", "sharedDataManager", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_postData", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_updateTimeString", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBStatusBarDataManager", "_updateServiceItem", "v8@0:4", 0, 0, 0, 0 },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isDimmed", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBDockIconListView", "iconColumnsForInterfaceOrientation:", "I12@0:4i8", 0, 0, 0, 0 },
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
    { '-', "UIView", "subviews", "@8@0:4", 0, 0, 0, 0 },
    { '-', "UIView", "center", "{CGPoint=ff}8@0:4", 0, 0, 0, 0 },
    { '-', "UIView", "setAlpha:", "v12@0:4f8", 0, 0, 0, 0 },
    { '-', "SBIconController", "isEditing", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "_handleButtonEventToSuspendDisplays:displayWasSuspendedOut:", "c16@0:4c8^c12", 0, 0, 0, 0 },
    { '-', "SBApplicationController", "setupApplication", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "dock", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "setIconsNeedLayout", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "layoutIconsNow", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "layoutIconsIfNeeded:domino:", "f16@0:4f8c12", 0, 0, 0, 0 },
    { '-', "SBIconController", "importIconState:", "c12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "model", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconModel", "rootFolder", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBRootFolder", "representation", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "hasOpenFolder", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "didSaveIconState:", "v12@0:4@8", 0, 0, 0, 0 },
};

#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define WEATHER_AGE (6 * 3600.0)
#define SKY_NEW 3600.0          /* from this age on new weather is asked for */
#define SLOW 10                 /* seconds between two looks at Wi-Fi */
#define QUICK 2                 /* and at the counters of the speed */
#define WEATHER_FILE "/var/mobile/Library/Preferences/com.apple.weather.plist"
#define SKY_LOOKS 6             /* the weather at every sixth of them; at once when its file is a new one */
#define TO(i, o) ((void (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define GET(i, o) ((id (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define YES_(b) (((b) & 0xff) != 0)
#define SHARED(i) GET(i, (id)need[i].owner)

static int seconds, bar, fresh, five, pages, shape;    /* the choices; bar = the four below */
enum { NAME = 1, SIGNAL = 2, WEATHER_ = 4, SPEED = 16 };
static int up;                                         /* SpringBoard has started */

/* ---- status bar ---- */
enum { ITEMS = 24, BAR_BYTES = 0x7ac, AT_TIME = 0x18, AT_NAME = 0x60, AT_CONTENT = 0x5f0, AT_RSSI = 0x5f4, AT_CHARGE = 0x600, AT_PERCENT = 0x608, AT_BITS = 0x7a8,
       SHOW_TIME = 0, SHOW_LEFT = 1, SHOW_BARS = 3, SHOW_NAME = 4, SHOW_NET = 5, SHOW_BATTERY = 6, SHOW_PERCENT = 7, SHOW_NOT_CHARGING = 8, SHOW_PLACE = 15, BIT_RSSI = 0x400, BIT_FENCE = 0x800 };
static char net[33], sky[40];
static int dbm, clock_shown;
static CFRunLoopTimerRef beat;
static double every;

/* The arrow. iOS shows it itself when an app asks for the place (locationd -> CLGetStatusBarIconState -> item 15). The switch "GPS (Test)" of our page
 * starts the receiver in the kernel, past locationd, so nobody tells iOS. Here the kernel is asked, by a call without any work of the receiver:
 * the same arrow while it really runs, and not while it rests, failed or is off */
static int runs, place;                                 /* the receiver at the last look; the arrow is ours */
static double place_until;                              /* the page has just changed something: the daemon and the receiver take some seconds */
static int receiver(void)
{
    struct leo_gps_state s;
    size_t n = sizeof s;

    return !sysctlbyname("kern.leogps", &s, &n, 0, 0) && n == sizeof s && s.version == LEO_GPS_VERSION && s.state >= LEO_GPS_STARTING && s.state <= LEO_GPS_FIX;
}
static int has_receiver(void)
{
    static int has = -1;
    struct leo_gps_state s;
    size_t n = sizeof s;

    if (has < 0)
        has = !sysctlbyname("kern.leogps", &s, &n, 0, 0) && n == sizeof s && s.version == LEO_GPS_VERSION && (s.have & LEO_GPS_RECEIVER);
    return has;
}

static int number(CFDictionaryRef d, CFStringRef key, int *n)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);

    return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, n);
}

/* what our own Wi-Fi driver says while it is connected (4), else 0. The caller releases it */
static CFTypeRef net_status(void)
{
    mach_port_t s = IOServiceGetMatchingService(0, IOServiceMatching("IOS6LeoWiFiController"));
    CFTypeRef d = s ? IORegistryEntryCreateCFProperty(s, CFSTR("HD2WiFiStatus"), 0, 0) : 0;
    int state = 0;

    if (s)
        (void)IOObjectRelease(s);
    if (d && (CFGetTypeID(d) != CFDictionaryGetTypeID() || !number((CFDictionaryRef)d, CFSTR("State"), &state) || state != 4)) {
        CFRelease(d);
        d = 0;
    }
    return d;
}

int extras_wifi(void)
{
    CFTypeRef d = net_status();

    if (d)
        CFRelease(d);
    return d != 0;
}

/* percent of the battery as our driver knows it, -1 = it does not. Asked at most every 5 s */
int extras_charge(void)
{
    static double at;
    static int last = -1;
    double now = CFAbsoluteTimeGetCurrent();
    mach_port_t s;
    CFTypeRef valid, v = 0;
    int n;

    if (fabs(now - at) < 5)
        return last;
    at = now;
    last = -1;
    if (!(s = IOServiceGetMatchingService(0, IOServiceMatching("IOS6LeoBatteryTelemetry"))))
        return last;
    valid = IORegistryEntryCreateCFProperty(s, CFSTR("CapacityEstimateValid"), 0, 0);
    if (valid == kCFBooleanTrue)
        v = IORegistryEntryCreateCFProperty(s, CFSTR("EstimatedPercentHundredths"), 0, 0);
    if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n) && n >= 0)
        last = n > 10000 ? 100 : n / 100;
    if (v)
        CFRelease(v);
    if (valid)
        CFRelease(valid);
    (void)IOObjectRelease(s);
    return last;
}

/* name and strength of the network */
static void look_net(void)
{
    CFTypeRef d = net_status();

    net[0] = 0;
    if (d && number((CFDictionaryRef)d, CFSTR("RSSI"), &dbm)) {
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

static struct stat sky_file;
static int sky_file_new(void)
{
    struct stat s;

    return !stat(WEATHER_FILE, &s) && (s.st_ino != sky_file.st_ino || s.st_mtime != sky_file.st_mtime || s.st_size != sky_file.st_size);
}

/* what Weather itself saved for the city it shows; the clock of the home screen reads the same, in the same unit */
static void look_sky(void)
{
    CFTypeRef unit, t, when;
    CFDictionaryRef city;
    int is_c = 0, want_c, code = -1;
    double degrees = 0, age = 1e9;
    char text[16];

    sky[0] = 0;
    if (stat(WEATHER_FILE, &sky_file))      /* before it is read: what is saved meanwhile is seen at the next look */
        memset(&sky_file, 0, sizeof sky_file);
    city = weather_city();
    t = city ? CFDictionaryGetValue(city, CFSTR("Temperature")) : 0;
    when = city ? CFDictionaryGetValue(city, CFSTR("UpateTime")) : 0;           /* Apple's own spelling */
    if (when && CFGetTypeID(when) == CFDateGetTypeID())
        age = fabs(CFAbsoluteTimeGetCurrent() - CFDateGetAbsoluteTime((CFDateRef)when));
    if (t && age < WEATHER_AGE) {
        int good = 0;

        if (CFGetTypeID(t) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)t, text, sizeof text, kCFStringEncodingUTF8)) {
            char *end;

            degrees = strtod(text, &end);
            good = end != text;
        } else if (CFGetTypeID(t) == CFNumberGetTypeID()) {
            good = CFNumberGetValue((CFNumberRef)t, kCFNumberDoubleType, &degrees);
        }
        if (number(city, CFSTR("BigIcon"), &code))
            code = weather_code_now(city, code);
        unit = CFDictionaryGetValue(city, CFSTR("DataIsCelsius"));
        if (unit && CFGetTypeID(unit) == CFBooleanGetTypeID())
            is_c = CFBooleanGetValue((CFBooleanRef)unit);
        else
            (void)number(city, CFSTR("DataIsCelsius"), &is_c);
        want_c = weather_celsius();
        if (want_c && !is_c)
            degrees = (degrees - 32) / 1.8;
        else if (!want_c && is_c)
            degrees = degrees * 1.8 + 32;
        if (good && degrees > -200 && degrees < 200)
            (void)snprintf(sky, sizeof sky, "%d\xC2\xB0%s", (int)floor(degrees + 0.5), sign(code));
    }
    if (city)
        CFRelease(city);
    if (city && age >= SKY_NEW)
        weather_renew();                /* the answer is in the file at one of the next looks */
}

/* "9:41 AM" -> "9:41:07 AM": behind the two digits of the minutes; other digits than 0-9 stay as they are */
static void put_seconds(char *t)
{
    char rest[64];
    size_t i, n = strnlen(t, 64);
    int s = ((int)floor(CFAbsoluteTimeGetCurrent() + 0.02) % 60 + 60) % 60;            /* before 2001 the time is negative */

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

/* ---- does it fit? ----
 * Points of a text in the bar: Helvetica Bold 14, 1/1000 of the size for ' ' to '~'. Anything else counts as a full square */
static float points(const char *t)
{
    static const unsigned short w[95] = {
        278, 333, 474, 556, 556, 889, 722, 238, 333, 333, 389, 584, 278, 333, 278, 278, 556, 556, 556, 556, 556, 556, 556, 556, 556, 556, 333, 333,
        584, 584, 584, 611, 975, 722, 722, 722, 722, 667, 611, 778, 722, 278, 556, 722, 611, 833, 722, 778, 667, 778, 722, 667, 611, 722, 667, 944,
        667, 667, 611, 333, 278, 333, 584, 556, 333, 556, 611, 556, 611, 556, 333, 611, 611, 278, 278, 556, 278, 889, 611, 611, 611, 611, 389, 556,
        333, 611, 556, 778, 556, 556, 500, 389, 280, 389, 584 };
    float n = 0;

    for (; *t; t++) {
        unsigned char c = (unsigned char)*t;

        if (c >= ' ' && c <= '~')
            n += w[c - ' '];
        else if (c == 0xC2 && (unsigned char)t[1] == 0xB0)                  /* degree sign */
            n += 400;
        else if (c == 0xE2 && (unsigned char)t[1] == 0x80 && (unsigned char)t[2] == 0xA6)       /* "..." as one sign */
            n += 1000;
        else if (c >= 0xC0 && !(c == 0xEF && (unsigned char)t[1] == 0xB8))  /* first byte of a sign; not the "as a picture" mark */
            n += 1180;
    }
    return n * 0.014f;
}

/* UIKit: 6 points between two items, 160 to each side of the middle, 3 stay free beside the clock */
#define GAP 6
#define SIGN 17                 /* a small sign (Bluetooth, alarm, place, ...) with its gap */
static float room(const char *b)
{
    return 160 - 3 - (b[SHOW_TIME] ? points(b + AT_TIME) / 2 : 0);
}

#define LEAST 31                /* a name gets at least this: one Chinese sign and the "..." */

/* named: the name of the Wi-Fi, else the text that is there. The dBm and the speed are already in b */
static void put_left(char *b, int named)
{
    float free_ = room(b) - GAP - (b[SHOW_BARS] ? 23 : 0) - SIGN * ((b[1] != 0) + (b[2] != 0)) - (b[BAR_SPEED_ITEM] ? BAR_SPEED_WIDE + GAP : 0), need_, least, most;
    int *bits = (int *)(void *)(b + AT_BITS);
    char from[100], t[120];
    size_t n;

    from[0] = 0;
    if (named)
        (void)strlcpy(from, net, sizeof from);
    else if (b[SHOW_NAME])
        (void)strlcpy(from, b + AT_NAME, sizeof from);
    need_ = points(from);
    least = need_ < LEAST ? need_ : LEAST;
    if (b[SHOW_NET] && *bits & BIT_RSSI && free_ - points("-100") - 3 < least)
        *bits &= ~BIT_RSSI;
    free_ -= !b[SHOW_NET] ? 0 : *bits & BIT_RSSI ? points("-100") + 3 : 23;
    most = b[1] && b[SHOW_NET] ? 55 : 75;               /* UIKit gives this text no more (0x32f3fe2a) */
    if (free_ > most)
        free_ = most;
    n = strlen(from);
    (void)strlcpy(t, from, sizeof t);
    while (n && points(t) > free_) {
        while (n && ((unsigned char)from[--n] & 0xC0) == 0x80)
            ;
        while (n && from[n - 1] == ' ')
            n--;
        memcpy(t, from, n);
        strcpy(t + n, "\xE2\x80\xA6");
    }
    if (n) {
        strlcpy(b + AT_NAME, t, 100);
        b[SHOW_NAME] = 1;
        *(int *)(void *)(b + AT_CONTENT) = 0;
    }
}

static void put_right(char *b, const char *percent)
{
    float free_ = room(b) - GAP - 30;                   /* the battery */
    char t[150], bare[16];
    int i;

    for (i = SHOW_NOT_CHARGING + 1; i < ITEMS; i++)
        if (b[i] && i != 17 && i != 22 && i != BAR_SPEED_ITEM)     /* the tall bar, the activity wheel and the speed (left) are no signs of this side */
            free_ -= SIGN;
    (void)strlcpy(t, percent, sizeof t);
    if (sky[0]) {
        const char *end = strstr(sky, "\xC2\xB0");
        const char *gap = percent[0] ? "  " : "";

        (void)strlcpy(bare, sky, sizeof bare);
        if (end && end - sky + 3 <= (long)sizeof bare)
            bare[end - sky + 2] = 0;
        (void)snprintf(t, sizeof t, "%s%s%s%s%s", bare, end && end[2] ? " " : "", end ? end + 2 : "", gap, percent);     /* 26 degrees, sun, 75% */
        if (points(t) > free_)
            (void)snprintf(t, sizeof t, "%s%s%s", sky, gap, percent);
        if (points(t) > free_)
            (void)snprintf(t, sizeof t, "%s%s%s", sky, gap[0] ? " " : "", percent);
        if (points(t) > free_)
            (void)snprintf(t, sizeof t, "%s%s%s", bare, gap[0] ? " " : "", percent);
        if (points(t) > free_)
            (void)strlcpy(t, percent, sizeof t);
    }
    if (points(t) > free_ && t[0] && t[strlen(t) - 1] == '%')
        t[strlen(t) - 1] = 0;           /* four signs of Apple and the seconds: 100 instead of nothing at all */
    if (t[0]) {
        strlcpy(b + AT_PERCENT, t, 150);
        b[SHOW_PERCENT] = 1;
    }
}

static void old_style(char *b)
{
    int *word = (int *)(void *)b, with_speed;
    char was[150] = "";

    if (net[0] && (bar & SIGNAL)) {
        word[AT_CONTENT / 4] = 0;
        word[AT_RSSI / 4] = dbm;
        word[AT_BITS / 4] |= BIT_RSSI;
    }
    with_speed = (bar & SPEED) && !fresh && bar_speed_fill(b);         /* new: a program without our library would show a black square */
    if (with_speed || (net[0] && (bar & NAME)))
        put_left(b, net[0] && (bar & NAME));
    if ((bar & WEATHER_) && sky[0] && b[SHOW_BATTERY]) {
        int percent = b[SHOW_PERCENT];

        if (percent)
            strlcpy(was, b + AT_PERCENT, sizeof was);
        put_right(b, was);
        if (b[SHOW_NOT_CHARGING]) {                     /* no room for both beside the clock: the weather in the place of these words, if it fits */
            if (strstr(b + AT_PERCENT, "\xC2\xB0"))
                b[SHOW_NOT_CHARGING] = 0;
            else {
                strlcpy(b + AT_PERCENT, was, 150);
                b[SHOW_PERCENT] = percent;
            }
        }
    }
}

/* the bar of iOS 6 stays in the block for programs that cannot draw the new one; b = before that was made ready */
static struct bar_new new_style(const char *b)
{
    /* the order of BAR_SKY_... */
    static const char *const signs[] = { "\xE2\x9A\xA1", "\xE2\x9B\x84", "\xE2\x98\x94", "\xF0\x9F\x8C\x99", "\xE2\x98\x80", "\xE2\x9B\x85", "\xE2\x98\x81" };
    struct bar_new n;
    const char *end = (bar & WEATHER_) && sky[0] ? strstr(sky, "\xC2\xB0") : 0;
    int i;

    memset(&n, 0, sizeof n);
    if (end && end - sky < (long)sizeof n.degrees) {
        memcpy(n.degrees, sky, (size_t)(end - sky));
        for (i = 0; i < 7; i++)
            if (!strncmp(end + 2, signs[i], strlen(signs[i])))
                n.sky = BAR_SKY_STORM + i;
    }
    if (bar & SPEED)
        n.speed = bar_speed_word();
    n.items = bar_items(b);
    if (!(net[0] && (bar & NAME)) && b[SHOW_TIME] && (n.items & (1u << 2 | 1u << 3 | 1u << SHOW_NAME)) == 1u << SHOW_NAME) {
        /* clock, no aeroplane, no bars: "No SIM" and the like, in their place. With the name of the Wi-Fi the old bar has no such word either */
        strlcpy(n.name, b + AT_NAME, sizeof n.name);
        n.items |= 1u << BAR_SERVICE;
    } else if (net[0] && (bar & NAME)) {                       /* seen on the lock screen */
        strlcpy(n.name, net, sizeof n.name);
        n.items |= 1u << SHOW_NAME;
    } else
        strlcpy(n.name, b + AT_NAME, sizeof n.name);
    return n;
}

static int charge_shown = -1;
static void post(id self, SEL name, const char *data, int actions)
{
    static union { char b[BAR_BYTES]; int word[BAR_BYTES / 4]; } own;
    struct bar_new n;
    int charge = extras_charge();       /* always ours: Apple's own figure goes through UIKit's display curve, up to 6 more than the battery has */

    clock_shown = data[SHOW_TIME] != 0;
    runs = has_receiver() && receiver();
    place = runs && !data[SHOW_PLACE];
    if (seconds || bar || fresh || place || place_until > 0)
        run_beat();
    if (seconds || bar || fresh || place || charge >= 0) {
        memcpy(own.b, data, sizeof own.b);
        if (place) {
            own.b[SHOW_PLACE] = 1;
            *(int *)(void *)(own.b + AT_BITS) &= ~BIT_FENCE;           /* the full arrow, not the one of a fence */
        }
        if (seconds && clock_shown)
            put_seconds(own.b + AT_TIME);
        if ((charge_shown = charge) >= 0) {
            size_t end = strnlen(own.b + AT_PERCENT, 150);

            *(int *)(void *)(own.b + AT_CHARGE) = charge_shown;
            if (own.b[SHOW_PERCENT] && end && end < 150 && own.b[AT_PERCENT + end - 1] == '%')
                (void)snprintf(own.b + AT_PERCENT, 150, "%d%%", charge_shown);
        }
        if (fresh)
            n = new_style(own.b);
        old_style(own.b);
        if (fresh)
            bar_new_mark(own.b, n);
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
    static int looks;
    static double slow, quick;
    int news = seconds;
    id manager;

    (void)t, (void)info;
    if (!lit() || !(clock_shown || bar || fresh || place || place_until > 0)) {
        stop_beat();
        return;
    }
    manager = SHARED(MANAGER);
    if (has_receiver() && receiver() != runs)
        news = 1;                       /* post() looks again whether iOS shows it already */
    if (place_until > 0 && CFAbsoluteTimeGetCurrent() > place_until) {
        place_until = 0;
        news = 1;                       /* a slower beat, or none */
    }
    if ((bar || fresh) && (slow += every) >= SLOW) {
        slow = 0;
        news |= bar || extras_charge() != charge_shown;
        if (bar & (NAME | SIGNAL))
            look_net();
        if ((bar & WEATHER_) && (++looks >= SKY_LOOKS || sky_file_new())) {
            looks = 0;
            look_sky();
        }
    }
    if ((bar & SPEED) && (quick += every) >= QUICK) {
        quick = 0;
        news |= bar_speed_count();
    }
    if (seconds && (int)fmod(floor(CFAbsoluteTimeGetCurrent() + 0.02), 60) == 0)
        TO(TIME, manager);              /* the new minute first; SpringBoard's own timer comes a little later */
    if (news)
        TO(REPOST, manager);
}

/* on the full second. One beat for all: 1 s with seconds, QUICK with the speed, else SLOW. Default mode only: nothing in between while a finger moves
 * the home screen, the clock goes on when the finger is up */
static void run_beat(void)
{
    double want = seconds && clock_shown ? 1 : bar & SPEED || place || place_until > 0 ? QUICK : bar || fresh ? SLOW : 0;

    if (!up || (beat && want == every))
        return;
    if (!want || !lit()) {
        stop_beat();
        return;
    }
    stop_beat();
    net[0] = sky[0] = 0;
    if (bar & (NAME | SIGNAL))
        look_net();
    if (bar & WEATHER_)
        look_sky();
    if (bar & SPEED)
        (void)bar_speed_count();        /* the first number comes with the next look */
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
static float side(id self, SEL name)                    /* 2 + 60 / 2 = 32 = a tenth of the width: the middle of the first of five equal places */
{
    return five ? 2 : ((float (*)(id, SEL))need[SIDE].imp)(self, name);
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

static Turn shift(float x, float y) { Turn t = move(x, 0); t.m[13] = y; return t; }
static Turn about_x(float a) { Turn t = flat; t.m[5] = t.m[10] = cosf(a); t.m[6] = sinf(a); t.m[9] = -sinf(a); return t; }
/* like a wheel, round on the glass: a point is 1.5 pixels wide and 1.667 high */
static Turn wheel(float a)
{
    Turn t = flat;

    t.m[0] = t.m[5] = cosf(a);
    t.m[1] = sinf(a) * 0.9f;
    t.m[4] = -sinf(a) / 0.9f;
    return t;
}
static float part(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static const float pi = 3.14159265f;

/* off: how far the page is from its place, in pages; -1 left, 0 there, 1 right. Every one is flat at 0. h = height of the page */
static Turn look_of(int effect, float off, float w, float h)
{
    Turn eye = flat, t = flat;
    float far = off < 0 ? -off : off, side_ = off < 0 ? w / 2 : -w / 2;     /* side_: the edge where the two pages meet */

    eye.m[11] = -1.0f / 700;
    switch (effect) {
    case PAGES_FLIP:            /* one sheet that turns in its place: the other side is the next page */
        if (far >= 0.5f)
            return size(0);
        t = times(times(about_y(off * pi), eye), move(-off * w, 0));
        break;
    case PAGES_CUBE:            /* two sides of a box, seen from outside */
        if (far >= 0.999f)
            return flat;
        t = times(times(times(move(0, w / 2), about_y(off * pi / 2)), move(0, -w / 2)), eye);
        t = times(t, move(-off * w, 0));
        break;
    case PAGES_CUBE_IN:         /* the same box from inside */
        t = times(times(move(-side_, 0), about_y(-off * pi / 2)), eye);
        t = times(t, move(side_, 0));
        break;
    case PAGES_CARDS:           /* the page that goes stays below and gets smaller, the other slides over it */
        if (off < 0)
            t = times(size(1 - 0.35f * far), move(-off * w * 0.75f, 0));
        break;
    case PAGES_SHRINK:
        t = size(1 - 0.5f * far);
        break;
    case PAGES_FADE:            /* both in one place, see turn() */
        t = move(-off * w, 0);
        break;
    case PAGES_SPIN:            /* turns like a wheel into the middle, then the next one out of it */
        if (far >= 0.5f)
            return size(0);
        t = times(times(size(1 - 2 * far), wheel(off * 2 * pi)), move(-off * w, 0));
        break;
    case PAGES_ROLL:            /* rolls away along the lower edge */
        t = wheel(off * pi / 2);
        break;
    case PAGES_FAN:             /* a hand of cards, held below the screen */
        t = times(times(times(shift(0, -h), wheel(off * pi / 2)), shift(0, h)), move(-off * w, 0));
        break;
    case PAGES_DOOR:            /* the page that comes closes like a door over the other one; it lies above it anyway */
        if (off > 0)
            t = times(times(times(move(-w / 2, 0), about_y(-far * pi / 2)), eye), move(w / 2 - off * w, 0));
        else
            t = times(size(1 - 0.25f * far), move(-off * w, 0));
        break;
    case PAGES_TUMBLE:          /* over the lower edge, head first */
        if (far >= 0.5f)
            return size(0);
        t = times(times(about_x(off * pi), eye), move(-off * w, 0));
        break;
    case PAGES_UP:              /* pages one above the other */
        t = shift(-off * w, off * h);
        break;
    case PAGES_BACK:            /* the wrong way round */
        t = move(-2 * off * w, 0);
        break;
    }
    return t;
}

/* one icon. x, y: from the middle of its page */
static Turn icon_look(int effect, float off, float x, float y, float w, float h)
{
    float far = off < 0 ? -off : off, late = (x / w + y / h) / 2 + 0.5f;    /* late: 0 the first icon, 1 the last */
    Turn t;

    switch (effect) {
    case PAGES_POP:             /* one after the other */
        return size(1 - part(far * 1.6f - 0.6f * late));
    case PAGES_VORTEX:          /* round and round into the middle */
        t = wheel(off * 2 * pi);
        return times(size(1 - far), shift((x * t.m[0] + y * t.m[4]) * (1 - far) - x, (x * t.m[1] + y * t.m[5]) * (1 - far) - y));
    case PAGES_SCATTER:
        return shift(x * far * 2, y * far * 2);
    case PAGES_WAVE:            /* the lower rows come later */
        return shift(off * w * (y / h + 0.5f) * 0.8f, 0);
    case PAGES_WHEELS:
        return wheel(off * 2 * pi);
    case PAGES_RAIN:            /* fall down, the right side later */
        t = shift(0, h * far * far * (1.6f - 0.8f * (x / w + 0.5f)));
        return t;
    }
    return flat;
}

static int all(int from, int to);
static int turned;              /* the effect in which pages may stand */
static unsigned stands;         /* and which pages: one bit each. The others are not touched */

static int is_icon(id v)
{
    Class k = object_getClass(v);

    while (k && k != need[NEW_ICON].owner)
        k = class_getSuperclass(k);
    return k != 0;
}
static void set(id v, Turn t) { ((void (*)(id, SEL, Turn))objc_msgSend)(GET(LAYER, v), need[TURN].name, t); }

/* An icon of the dock, u places right of the middle. Measured in the owner's picture of 28 Dec, against an icon on a page: width 0.92 0.96 0.93, height
 * in its middle 0.92 1.03 1.10 for the places 0 1 2, and the side towards the edge of the screen 1, 1.14 and 1.27 times as tall as the other: turned
 * towards the middle, more the further out. Name and reflection are parts of the same view and turn with it. In home1228/shots/dock-persp.png */
static Turn dock_look(float u)
{
    float far = u < 0 ? -u : u;
    Turn t = flat;

    t.m[0] = 0.92f + 0.077f * far - 0.035f * far * far;
    t.m[5] = 0.92f + 0.125f * far - 0.0175f * far * far;
    t.m[3] = -0.0021f * u;
    return t;
}

static float fit(id self, SEL name, float duration, int domino)
{
    static id bent[8];
    static int bents;
    float took = ((float (*)(id, SEL, float, int))need[FIT].imp)(self, name, duration, domino);
    id now[8];
    int i, k, n = 0;
    Turn plain = flat;

    if (object_getClass(self) != need[COLUMNS].owner)
        return took;
    if (shape)
        plain.m[5] = 0.9f;
    if (five) {
        CFArrayRef kids = (CFArrayRef)GET(KIDS, self);
        Box f = ((Box (*)(id, SEL))objc_msgSend_stret)(self, need[FRAME].name);
        CFIndex c, all_ = kids ? CFArrayGetCount(kids) : 0;

        for (c = 0; c < all_ && n < 8; c++) {
            id v = (id)CFArrayGetValueAtIndex(kids, c);

            if (!is_icon(v))
                continue;
            set(v, times(plain, dock_look((((Spot (*)(id, SEL))objc_msgSend_stret)(v, need[MIDDLE].name).x - f.w / 2) / 64)));
            now[n++] = (id)CFRetain(v);
        }
    }
    for (i = 0; i < bents; i++) {       /* the ones that left the dock */
        for (k = 0; k < n && now[k] != bent[i]; k++)
            ;
        if (k == n)
            set(bent[i], plain);
        CFRelease(bent[i]);
    }
    memcpy(bent, now, sizeof(id) * (size_t)n);
    bents = n;
    return took;
}

/* What the five are, and what was there before. Own file, so a new page of settings changes nothing here */
#define DOCK_DOMAIN CFSTR("org.htcleo.dock")
#define DOCK_DONE CFSTR("Filled")
#define DOCK_BEFORE CFSTR("Before")

static int is_same(CFTypeRef a, CFTypeRef b)            /* an app by its name, a folder by its title */
{
    CFTypeRef x, y;

    if (CFGetTypeID(a) != CFGetTypeID(b))
        return 0;
    if (CFGetTypeID(a) != CFDictionaryGetTypeID())
        return CFEqual(a, b);
    x = CFDictionaryGetValue((CFDictionaryRef)a, CFSTR("displayName"));
    y = CFDictionaryGetValue((CFDictionaryRef)b, CFSTR("displayName"));
    return x && y && CFEqual(x, y);
}

/* the cells of `from` that are not in `taken` (the very same objects) */
static CFMutableArrayRef without(CFArrayRef from, CFArrayRef taken)
{
    CFMutableArrayRef r = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    CFIndex i, k, n = CFArrayGetCount(from), m = CFArrayGetCount(taken);

    for (i = 0; r && i < n; i++) {
        const void *v = CFArrayGetValueAtIndex(from, i);

        for (k = 0; k < m && CFArrayGetValueAtIndex(taken, k) != v; k++)
            ;
        if (k == m)
            CFArrayAppendValue(r, v);
    }
    return r;
}

static int is_array(CFTypeRef v) { return v && CFGetTypeID(v) == CFArrayGetTypeID(); }

/* puts the wanted cells into the dock, as far as they lie on a page or in the dock; the others of the dock go to the first page with a free
 * place. Folders are not opened. The way of iTunes: importIconState:. filling: remember the dock of now first. 0 = nothing changed */
static int put_dock(CFArrayRef wanted, int filling)
{
    id icons = SHARED(ICONS), root = icons ? GET(ROOT, GET(MODEL, icons)) : 0;
    CFDictionaryRef state = root ? (CFDictionaryRef)GET(STATE, root) : 0;
    CFTypeRef old = state && CFGetTypeID(state) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(state, CFSTR("buttonBar")) : 0;
    CFTypeRef lists = old ? CFDictionaryGetValue(state, CFSTR("iconLists")) : 0;
    CFMutableArrayRef dock, all_, rest = 0;
    CFIndex i, k, w, n, before = 0, after = 0;
    int done = 0;

    if (!is_array(old) || !is_array(lists) || !(n = CFArrayGetCount((CFArrayRef)lists)))
        return 0;
    for (i = 0; i < n; i++)
        if (!is_array(CFArrayGetValueAtIndex((CFArrayRef)lists, i)))
            return 0;
    dock = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    all_ = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    for (w = 0; w < CFArrayGetCount(wanted) && CFArrayGetCount(dock) < 5; w++)
        for (i = -1; i < n; i++) {
            CFArrayRef l = (CFArrayRef)(i < 0 ? old : CFArrayGetValueAtIndex((CFArrayRef)lists, i));

            for (k = 0; k < CFArrayGetCount(l) && !is_same(CFArrayGetValueAtIndex(l, k), CFArrayGetValueAtIndex(wanted, w)); k++)
                ;
            if (k < CFArrayGetCount(l)) {
                CFArrayAppendValue(dock, CFArrayGetValueAtIndex(l, k));
                break;
            }
        }
    CFArrayAppendValue(all_, dock);
    for (i = 0; i < n; i++) {
        CFArrayRef l = (CFArrayRef)CFArrayGetValueAtIndex((CFArrayRef)lists, i);
        CFMutableArrayRef m = without(l, dock);

        before += CFArrayGetCount(l);
        CFArrayAppendValue(all_, m);
        CFRelease(m);
    }
    before += CFArrayGetCount((CFArrayRef)old);
    rest = without((CFArrayRef)old, dock);
    for (k = 0; k < CFArrayGetCount(rest); k++) {
        for (i = 1; i <= n && CFArrayGetCount((CFArrayRef)CFArrayGetValueAtIndex(all_, i)) >= 16; i++)
            ;
        if (i > n)
            break;
        CFArrayAppendValue((CFMutableArrayRef)CFArrayGetValueAtIndex(all_, i), CFArrayGetValueAtIndex(rest, k));
    }
    for (i = 0; i <= n; i++)
        after += CFArrayGetCount((CFArrayRef)CFArrayGetValueAtIndex(all_, i));
    if (CFArrayGetCount(dock) && before == after) {     /* every one has a place; without a free page place nothing is changed */
        if (filling)
            CFPreferencesSetAppValue(DOCK_BEFORE, (CFPropertyListRef)old, DOCK_DOMAIN);
        CFPreferencesSetAppValue(DOCK_DONE, filling ? kCFBooleanTrue : kCFBooleanFalse, DOCK_DOMAIN);
        if (CFPreferencesAppSynchronize(DOCK_DOMAIN))
            done = YES_(((int (*)(id, SEL, CFArrayRef))objc_msgSend)(icons, need[IMPORT].name, all_));
    }
    CFRelease(rest);
    CFRelease(all_);
    CFRelease(dock);
    return done;
}

static int dock_filled(void) { return CFPreferencesGetAppBooleanValue(DOCK_DONE, DOCK_DOMAIN, 0) != 0; }

/* the dock follows the switch once per change of it, whenever that was. five has to be 1 */
static void settle_dock(int on)
{
    if (on == dock_filled())
        return;
    if (on) {
        const void *apps[] = { CFSTR("com.apple.AppStore"), CFSTR("com.apple.MobileSMS"), CFSTR("com.apple.mobileipod"), CFSTR("com.apple.Music"),
                               CFSTR("com.apple.mobilesafari"), CFSTR("com.apple.mobilemail") };          /* Music has one of the two names */
        CFArrayRef a = CFArrayCreate(0, apps, 6, &kCFTypeArrayCallBacks);

        (void)put_dock(a, 1);
        CFRelease(a);
    } else {
        CFTypeRef a = pref(DOCK_BEFORE, DOCK_DOMAIN, CFArrayGetTypeID());

        if (a) {
            (void)put_dock((CFArrayRef)a, 0);
            CFRelease(a);
        }
    }
}

static void turn(id icons, id scroller, int effect)
{
    Spot at = ((Spot (*)(id, SEL))objc_msgSend_stret)(scroller, need[OFFSET].name);
    unsigned now = 0;
    int i;

    for (i = 0; i < 32; i++) {
        id list = ((id (*)(id, SEL, int))objc_msgSend)(icons, need[LIST_AT].name, i);
        Box f;
        float off;
        int moving;

        if (!list)
            break;
        f = ((Box (*)(id, SEL))objc_msgSend_stret)(list, need[FRAME].name);
        off = f.w > 0 ? (f.x - at.x) / f.w : 0;
        moving = effect && off > -1 && off < 1 && (off < -0.002f || off > 0.002f);
        if (!moving && !(stands >> i & 1))
            continue;
        now |= (unsigned)moving << i;
        if (effect == PAGES_FADE || turned == PAGES_FADE)
            ((void (*)(id, SEL, float))objc_msgSend)(list, need[ALPHA].name, moving && effect == PAGES_FADE ? 1 - (off < 0 ? -off : off) : 1);
        if (effect < PAGES_POP || (turned && turned < PAGES_POP))
            set(list, moving && effect < PAGES_POP ? look_of(effect, off, f.w, f.h) : flat);
        if (effect >= PAGES_POP || turned >= PAGES_POP) {
            CFArrayRef kids = (CFArrayRef)GET(KIDS, list);
            CFIndex k, n = kids ? CFArrayGetCount(kids) : 0;

            for (k = 0; k < n; k++) {
                id v = (id)CFArrayGetValueAtIndex(kids, k);
                Turn own = flat;
                Spot c;

                if (!is_icon(v))
                    continue;
                if (shape)
                    own.m[5] = 0.9f;
                if (moving && effect >= PAGES_POP) {
                    c = ((Spot (*)(id, SEL))objc_msgSend_stret)(v, need[MIDDLE].name);
                    own = times(own, icon_look(effect, off, c.x - f.w / 2, c.y - f.h / 2, f.w, f.h));
                }
                set(v, own);
            }
        }
    }
    turned = effect;
    stands = now;
}

static void scrolled(id self, SEL name, id scroller)
{
    ((void (*)(id, SEL, id))need[SCROLLED].imp)(self, name, scroller);
    if (scroller && (pages || turned) && scroller == GET(SCROLLER, self)) {
        int now = pages && !YES_(((int (*)(id, SEL))objc_msgSend)(self, need[EDITING].name)) ? pages : 0;

        if (now || turned)
            turn(self, scroller, now);
    }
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

/* for the measurement in swipe.c only: the icons of a list in our shape or in Apple's. 0 = SquareIcons is off or not possible */
int leo_square_list(id list, int on)
{
    CFArrayRef kids;
    CFIndex k, n;
    Turn t = flat;

    if (!shape || !need[KIDS].imp)
        return 0;
    if (on)
        t.m[5] = 0.9f;
    kids = list ? (CFArrayRef)GET(KIDS, list) : 0;
    n = kids ? CFArrayGetCount(kids) : 0;
    for (k = 0; k < n; k++)
        if (is_icon((id)CFArrayGetValueAtIndex(kids, k)))
            set((id)CFArrayGetValueAtIndex(kids, k), t);
    return 1;
}
int leo_square_all(int on)
{
    int i;
    id icons, list;

    if (!shape || !all(ICONS, RESTED) || !need[KIDS].imp)
        return 0;
    icons = SHARED(ICONS);
    for (i = 0; i < 32 && (list = ((id (*)(id, SEL, int))objc_msgSend)(icons, need[LIST_AT].name, i)); i++)
        (void)leo_square_list(list, on);
    return 1;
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

static void saved(id self, SEL name, id model);
static void hook(void)
{
    static int bar_done, dock_done, pages_done;

    if (bar_on && !bar_done++)          /* always, for the battery percent */
        HOOK(POST, post);
    if (fresh)
        bar_new_start();
    if (bar & SPEED)
        bar_speed_start();
    if (five && !dock_done++) {
        HOOK(COLUMNS, columns);
        HOOK(SIDE, side);
        HOOK(FIT, fit);
        HOOK(SAVED, saved);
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
    fresh = bar_on ? choice(CFSTR(X_STYLE), 0, 2) : 0;
    bar = 0;
    if (bar_on) {
        int before = choice(CFSTR(X_BAR), 0, 2);        /* the one switch of version 1 */

        bar = (choice(CFSTR(X_NAME), before, 2) ? NAME : 0) | (choice(CFSTR(X_SIGNAL), before, 2) ? SIGNAL : 0) |
            (choice(CFSTR(X_WEATHER), before, 2) ? WEATHER_ : 0) |
            (choice(CFSTR(X_SPEED), 0, 2) ? SPEED : 0);
    }
    five = dock_on ? choice(CFSTR(X_DOCK), 0, 2) : 0;
    pages = pages_on ? choice(CFSTR(X_PAGES), 0, PAGES_END) : 0;
    hook();
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    int was = five, bar_was = seconds || bar || fresh, on;
    id dock;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    read_choices();
    on = five;
    if (on || was) {
        five = 1;
        settle_dock(on);
        five = on || ((dock = GET(DOCK, SHARED(ICONS))) && in_dock(dock) > 4);   /* a fifth icon keeps its place until it is taken out, see dock_of() */
    }
    if (bar_on && has_receiver())
        place_until = CFAbsoluteTimeGetCurrent() + 8;
    if (bar_was || seconds || bar || fresh || place_until > 0) {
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

/* ---- after a crash: see crashcount.h ---- */
#define NOTE "/tmp/leo-extras-crash"
static struct crash_note note;

static int save_note(void)
{
    FILE *f = fopen(NOTE, "w");

    if (!f)
        return 0;
    (void)fprintf(f, "%u %u %u", note.seen, note.quick, note.good);
    return !fclose(f);
}

static int look_back(void)
{
    struct leo_check_state now;
    size_t bytes = sizeof now;
    FILE *f;
    int pause;

    if (sysctlbyname("kern.leocheck", &now, &bytes, 0, 0) || bytes != sizeof now || now.version != LEO_CHECK_VERSION)
        return 0;
    if ((f = fopen(NOTE, "r"))) {
        if (fscanf(f, "%u %u %u", &note.seen, &note.quick, &note.good) != 3)
            memset(&note, 0, sizeof note);              /* of an older library */
        (void)fclose(f);
    }
    pause = crash_start(&note, now.board_crashes);
    return save_note() && pause;                        /* no note, no pause: it would never end */
}

static void lived(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    note.good = 1;
    note.quick = 0;
    (void)save_note();
}

static void once(double wait, double again, CFRunLoopTimerCallBack f)
{
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + wait, again, 0, 0, f, 0);

    if (t) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopCommonModes);
        CFRelease(t);
    }
}

/* the pause is told, and one tap ends it: a new start of SpringBoard by respring.c. That one is ready a minute after the start and not during a call */
static void again(CFRunLoopTimerRef t, void *info)
{
    static int tries, token;
    uint64_t ready = 0;

    (void)info;
    if (!tries)
        (void)notify_register_check("org.htcleo.hd2settings.respringready", &token);
    (void)notify_get_state(token, &ready);
    if (ready == 2)
        (void)notify_post("org.htcleo.hd2settings.respring");
    if (ready == 2 || ++tries > 300)
        CFRunLoopTimerInvalidate(t);
}

extern CFTypeRef CFUserNotificationCreate(CFAllocatorRef, double, unsigned long, int *, CFDictionaryRef);
extern CFRunLoopSourceRef CFUserNotificationCreateRunLoopSource(CFAllocatorRef, CFTypeRef, void (*)(CFTypeRef, unsigned long), CFIndex);
extern const CFStringRef kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey, kCFUserNotificationDefaultButtonTitleKey, kCFUserNotificationAlternateButtonTitleKey;

static void answered(CFTypeRef alert, unsigned long flags)
{
    (void)alert;
    if (!(flags & 3))                                   /* the first button */
        once(0.5, 2, again);
}

static void tell(CFRunLoopTimerRef t, void *info)
{
    static const char *const words[3][4] = {
        { "Extras Paused", "The home screen stopped three times in a row. The extras of HTC HD2 are off until its next start. Your settings are unchanged.", "Switch On Again", "Later" },
        { "\xE9\xA2\x9D\xE5\xA4\x96\xE5\x8A\x9F\xE8\x83\xBD\xE5\xB7\xB2\xE6\x9A\x82\xE5\x81\x9C",
          "\xE4\xB8\xBB\xE5\xB1\x8F\xE5\xB9\x95\xE8\xBF\x9E\xE7\xBB\xAD\xE5\x81\x9C\xE4\xBA\x86\xE4\xB8\x89\xE6\xAC\xA1\xE3\x80\x82" "HTC HD2 \xE7\x9A\x84\xE9\xA2\x9D\xE5\xA4\x96\xE5\x8A\x9F\xE8\x83\xBD\xE5\x85\x88\xE5\x85\xB3\xE7\x9D\x80\xEF\xBC\x8C\xE4\xB8\x8B\xE6\xAC\xA1\xE5\x90\xAF\xE5\x8A\xA8\xE4\xB8\xBB\xE5\xB1\x8F\xE5\xB9\x95\xE6\x97\xB6\xE6\x81\xA2\xE5\xA4\x8D\xE3\x80\x82\xE4\xBD\xA0\xE7\x9A\x84\xE8\xAE\xBE\xE7\xBD\xAE\xE6\xB2\xA1\xE6\x9C\x89\xE6\x94\xB9\xE5\x8F\x98\xE3\x80\x82",
          "\xE9\x87\x8D\xE6\x96\xB0\xE6\x89\x93\xE5\xBC\x80", "\xE7\xA8\x8D\xE5\x90\x8E" },
        { "\xE9\xA1\x8D\xE5\xA4\x96\xE5\x8A\x9F\xE8\x83\xBD\xE5\xB7\xB2\xE6\x9A\xAB\xE5\x81\x9C",
          "\xE4\xB8\xBB\xE8\x9E\xA2\xE5\xB9\x95\xE9\x80\xA3\xE7\xBA\x8C\xE5\x81\x9C\xE4\xBA\x86\xE4\xB8\x89\xE6\xAC\xA1\xE3\x80\x82" "HTC HD2 \xE7\x9A\x84\xE9\xA1\x8D\xE5\xA4\x96\xE5\x8A\x9F\xE8\x83\xBD\xE5\x85\x88\xE9\x97\x9C\xE8\x91\x97\xEF\xBC\x8C\xE4\xB8\x8B\xE6\xAC\xA1\xE5\x95\x9F\xE5\x8B\x95\xE4\xB8\xBB\xE8\x9E\xA2\xE5\xB9\x95\xE6\x99\x82\xE6\x81\xA2\xE5\xBE\xA9\xE3\x80\x82\xE4\xBD\xA0\xE7\x9A\x84\xE8\xA8\xAD\xE5\xAE\x9A\xE6\xB2\x92\xE6\x9C\x89\xE6\x94\xB9\xE8\xAE\x8A\xE3\x80\x82",
          "\xE9\x87\x8D\xE6\x96\xB0\xE6\x89\x93\xE9\x96\x8B", "\xE7\xA8\x8D\xE5\xBE\x8C" } };
    const CFStringRef keys[4] = { kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey, kCFUserNotificationDefaultButtonTitleKey, kCFUserNotificationAlternateButtonTitleKey };
    CFTypeRef all_ = CFPreferencesCopyAppValue(CFSTR("AppleLanguages"), kCFPreferencesCurrentApplication), alert;
    CFTypeRef first = all_ && CFGetTypeID(all_) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)all_) ? CFArrayGetValueAtIndex((CFArrayRef)all_, 0) : 0;
    CFStringRef l = first && CFGetTypeID(first) == CFStringGetTypeID() ? (CFStringRef)first : CFSTR("en"), s;
    int language = CFStringHasPrefix(l, CFSTR("zh-Hant")) || CFStringHasPrefix(l, CFSTR("zh-TW")) || CFStringHasPrefix(l, CFSTR("zh-HK")) ? 2 : CFStringHasPrefix(l, CFSTR("zh")), i, error = 0;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRunLoopSourceRef source;

    (void)t, (void)info;
    for (i = 0; d && i < 4; i++)
        if ((s = CFStringCreateWithCString(0, words[language][i], kCFStringEncodingUTF8))) {
            CFDictionarySetValue(d, keys[i], s);
            CFRelease(s);
        }
    alert = d ? CFUserNotificationCreate(0, 0, 3 /* plain, no icon */, &error, d) : 0;          /* kept until the phone or SpringBoard ends */
    if (alert && (source = CFUserNotificationCreateRunLoopSource(0, alert, answered, 0))) {
        CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
        CFRelease(source);
    }
    if (d)
        CFRelease(d);
    if (all_)
        CFRelease(all_);
}

/* the switch was changed while this library did not run, or this is its first start with the switch on. Not while icons are moved or a folder is open */
static void later(CFRunLoopTimerRef t, void *info)
{
    id icons = SHARED(ICONS), dock;
    int on = choice(CFSTR(X_DOCK), 0, 2);

    (void)info;
    if (!icons || YES_(((int (*)(id, SEL))objc_msgSend)(icons, need[EDITING].name)) || YES_(((int (*)(id, SEL))objc_msgSend)(icons, need[FOLDER_OPEN].name)))
        return;                         /* in five seconds again */
    CFRunLoopTimerInvalidate(t);
    if (!five)
        return;
    settle_dock(on);
    five = on || ((dock = GET(DOCK, icons)) && in_dock(dock) > 4);
    if ((dock = GET(DOCK, icons))) {
        TO(DIRTY, dock);
        TO(LAYOUT, dock);
    }
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    int token;

    if (done++)
        return;
    up = 1;
    once(GOOD_AFTER, 0, lived);
    if (held)
        once(3, 0, tell);
    if (!held) {
        if (bar_on)
            TO(REPOST, SHARED(MANAGER));
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &beat, changed, CFSTR(EXTRAS_CHANGED), 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
        if (five && choice(CFSTR(X_DOCK), 0, 2) != dock_filled()) {
            CFRunLoopTimerRef t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 5, 5, 0, 0, later, 0);

            if (t) {
                CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopDefaultMode);
                CFRelease(t);
            }
        }
    }
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (!notify_register_check(EXTRAS_READY, &token))
        (void)notify_set_state(token, EXTRAS_VERSION | EXTRAS_LOCK | (switcher_ready() ? EXTRAS_SWITCHER : 0) | (held ? EXTRAS_HELD : 0));
}

/* asked once: look_back() takes note of what it has seen. uninstall.c asks too, maybe before start() */
int extras_held(void)
{
    static int answer = -1;

    if (answer < 0)
        answer = look_back();
    return answer;
}

/* icons in the dock as SpringBoard saved them. It drops what is above its limit when it reads the file: an app comes back on a page, but
 * a folder is gone with its name (0xee128, 0xb3538), and it saves that at once. So a dock of five stays one, also with the switch off or after a
 * crash, until one is taken out; and dock_look_back() repairs what a start without this library has done */
static long dock_of(const unsigned char *bytes, long n)
{
    CFDataRef data;
    CFPropertyListRef all_;
    CFTypeRef dock = 0;
    long count = 0;

    if (n <= 0 || n == LAYOUT_MAX)
        return n < 0 ? -1 : n ? 5 : 0;          /* too long to look: the careful answer */
    data = CFDataCreate(0, bytes, (CFIndex)n);
    all_ = data ? CFPropertyListCreateWithData(0, data, 0, 0, 0) : 0;
    if (all_ && CFGetTypeID(all_) == CFDictionaryGetTypeID())
        dock = CFDictionaryGetValue((CFDictionaryRef)all_, CFSTR("buttonBar"));
    if (dock && CFGetTypeID(dock) == CFArrayGetTypeID())
        count = CFArrayGetCount((CFArrayRef)dock);
    if (all_)
        CFRelease(all_);
    if (data)
        CFRelease(data);
    return count;
}

#define LAYOUT_DIR "/var/mobile/Library/SpringBoard/"
#define LAYOUT_FILE LAYOUT_DIR "IconState.plist"
#define LAYOUT_COPY LAYOUT_DIR "IconState-five.plist"           /* see dockcopy.h */
#define LAYOUT_PART LAYOUT_DIR "IconState-five.part"

/* the icons in the saved dock, after a repair if one was needed */
static long dock_look_back(int start_)
{
    static unsigned char file[LAYOUT_MAX], copy[LAYOUT_MAX];
    long n = layout_read(LAYOUT_FILE, file), m = layout_read(LAYOUT_COPY, copy), have = dock_of(file, n), kept = dock_of(copy, m);
    int ok = 1;

    switch (dock_step(have, kept, start_)) {
    case DOCK_COPY:
        if (n < LAYOUT_MAX && (n != m || memcmp(file, copy, (size_t)n)))
            ok = layout_write(LAYOUT_COPY, LAYOUT_PART, file, n);
        else if (n == LAYOUT_MAX)
            (void)remove(LAYOUT_COPY);          /* an old copy would be worse than none */
        break;
    case DOCK_RESTORE:
        if (m < LAYOUT_MAX && (ok = layout_write(LAYOUT_FILE, LAYOUT_PART, copy, m))) {
            have = kept;
            syslog(LOG_NOTICE, "leo-search: dock of five back, it was saved without this library");
        }
        break;
    case DOCK_FORGET:
        (void)remove(LAYOUT_COPY);
        break;
    }
    if (!ok)
        syslog(LOG_ERR, "leo-search: copy of the layout not written");
    return have;
}

static void saved(id self, SEL name, id model)          /* SpringBoard has written its file */
{
    ((void (*)(id, SEL, id))need[SAVED].imp)(self, name, model);
    (void)dock_look_back(0);
}

/* before the first icon is made: when the library is loaded, the classes of SpringBoard are there */
__attribute__((constructor)) static void start(void)
{
    long docked;
    int i;

    /* JavaScriptCore's own switch, read when its first context is made: interpreter only. The kernel refuses new code in SpringBoard, and the first write of
     * its compiler (LinkBuffer::linkCode, 3501a81c) then ended SpringBoard. Also after a crash */
    (void)setenv("JavaScriptCoreUseJIT", "0", 1);
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &every, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
    held = extras_held();
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].owner = k;
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        need[i].imp = types && !strcmp(types, need[i].types) ? method_getImplementation(need[i].method) : 0;
    }
    dock_on = all(COLUMNS, VISIBLE) && all(DOCK, SAVED) && all(KIDS, MIDDLE) && all(FRAME, TURN) && need[ICONS].imp && need[EDITING].imp && need[NEW_ICON].imp;
    docked = dock_on ? dock_look_back(1) : 0;           /* SpringBoard reads the file later */
    if (held) {
        five = docked > 4;
        hook();
        return;
    }
    bar_on = all(POST, DARK);
    pages_on = all(ICONS, RESTED) && all(KIDS, EDITING) && need[NEW_ICON].imp;
    read_choices();
    if (!five && docked > 4) {
        five = 1;
        hook();
    }
    shape = need[NEW_ICON].imp && need[LAYER].imp && need[TURN].imp ? choice(CFSTR(X_SHAPE), 1, 2) : 0;
    if (shape)
        HOOK(NEW_ICON, new_icon);
    if (all(SUSPEND, SETUP) && find_setup_needed()) {
        HOOK(SUSPEND, suspend);
        HOOK(SETUP, setup);
    }
}
