/* The flip clock of the HTC HD2 on a page of the home screen (Settings > HTC HD2 > Extras, clock_choice.h). Linked into leo-search.dylib.
 *
 * Page: ONE page shows its icons in rows 3 and 4 and takes eight; the clock stands where rows 1 and 2 were. What is too much goes to the next page, or
 *   to a new page behind it, the way iTunes does it (importIconState:). Switched off, those that are still on that page come back to their old places;
 *   what the owner moved elsewhere stays there. The saved pages know nothing of the clock: without this library it is a page with eight icons.
 *   SpringBoard drops what is above its limit when it reads saved pages, a folder with all that is in it (0xee128). So the limit of eight is never
 *   there while a state is read, and only once the page really has eight or less.
 * Clock: pictures of one file (PACK) that is mapped, not read; a card is put together once when its number changes. One timer on the full minute (with
 *   seconds: second), only while the page is in sight: screen on, not locked, no app in front. In the default mode only: nothing while a finger moves pages.
 *   With seconds three cards of the same size (sizes[1]); a PACK without their pictures keeps two cards and the small seconds between them.
 * Weather: what Weather itself saved for the city it shows. Older than an hour while the clock is in sight: Apple's own [City update] is asked (the
 *   service of the port answers it). It asks by the number of the place, never for a location. After a failed try again after 20 s, 1 min, 5 min, then
 *   every 15 min, and at once when Wi-Fi comes up; after a good one an hour later. Never while the screen is off. Old weather stays, with its time.
 * Tap: the weather over the whole screen for LEN seconds, layers that Core Animation moves by itself. It lies in the window of the home screen, so
 *   the status bar, the lock screen, alerts and calls are always above it. A tap or Home ends it.
 *
 * Switched off = no method replaced. After three quick crashes of SpringBoard one start runs without it (extras_held()). Main thread only.
 * At the start: the lookup of the methods, one mmap, ten settings. Repeats: see Clock and Weather.
 * Everything inside the two root layers is in real pixels of the 480x800 screen (a point is 1.5 wide and 1.667 high). */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <math.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>
#include "clock_choice.h"
#include "skytime.h"

extern int extras_held(void), extras_wifi(void);
void weather_renew(void);
CFDictionaryRef weather_city(void);
int weather_celsius(void);
extern void UIGraphicsPushContext(CGContextRef);
extern void UIGraphicsPopContext(void);

typedef struct { float x, y; } Spot;
typedef struct { float w, h; } Extent;
typedef struct { float x, y, w, h; } Box;
typedef struct { float m[16]; } Turn;                   /* CATransform3D */

#define PACK "/usr/local/libexec/leo-clock.pack"
#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define OWN_DOMAIN CFSTR("org.htcleo.clock")            /* Page: where the clock stands now, Moved: [[icon, its place], ...] */
#define WEATHER CFSTR("/var/mobile/Library/Preferences/com.apple.weather")
#define WEATHER_FILE "/var/mobile/Library/Preferences/com.apple.weather.plist"
#define WEATHER_AGE (6 * 3600.0)        /* older: no effect and no highest and lowest of today */
#define OLD_AGE 5400.0                  /* older: with its time */
#define RENEW_AGE 3600.0
#define RENEW_PAUSE 3600.0              /* after a good answer */
enum { WIDTH = 480, HEIGHT = 800, LEFT = 20, TOP = 40, WIDE = 440, HIGH = 312, CARDS = 3, ROWS_TAKEN = 2, PLACES = 8, ALL_PLACES = 16 };
#define LEN 6.0

#define SEND(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
#define STRET(r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))objc_msgSend_stret)
#define S(n) sel_registerName(n)
#define K(n) ((id)objc_getClass(n))
#define YES_(b) (((b) & 0xff) != 0)

/* SpringBoard's own methods. Checked when the library is built and again here; one that is missing or different = no clock */
enum { TOP_INSET, ROWS, LAST_SLOT, MOST, FREE_SLOT, ADD, PLACE, INSERT, RESET, INDEX, MENU, HOOKS,
       ICONS = HOOKS, LIST_AT, PAGE_NOW, LIST_MODEL, COUNT_, DIRTY, LAYOUT, IMPORT, MODEL, ROOT, STATE, FOLDER_OPEN, EDITING, SCROLLING, MOST_LISTS, UI, WINDOW, AWAY, DARK, LOCKED,
       FRONT, COUNT };
static struct { char kind; const char *cls, *sel, *types; SEL name; Class owner; Method method; IMP apple; } need[COUNT] = {
    { '-', "SBIconListView", "topIconInset", "f8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "iconRowsForCurrentOrientation", "I8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "firstFreeSlotOrLastSlotIndexForType:", "I12@0:4i8", 0, 0, 0, 0 },
    { '+', "SBIconListModel", "maxIcons", "I8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "firstFreeSlotIndexForType:", "I12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "addIcon:asDirty:", "c16@0:4@8c12", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "placeIcon:atIndex:", "@16@0:4@8^I12", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "insertIcon:atIndex:", "@16@0:4@8^I12", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "resetWithRepresentation:model:leafIdentifiersAdded:", "c20@0:4@8@12@16", 0, 0, 0, 0 },
    { '-', "SBIconController", "updateCurrentIconListIndexAndVisibility:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBUIController", "clickedMenuButton", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBIconController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "rootIconListAtIndex:", "@12@0:4i8", 0, 0, 0, 0 },
    { '-', "SBIconController", "currentIconListIndex", "i8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "model", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListModel", "numberOfIcons", "I8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "setIconsNeedLayout", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconListView", "layoutIconsNow", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "importIconState:", "c12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "model", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconModel", "rootFolder", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBRootFolder", "representation", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "hasOpenFolder", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "isEditing", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "isScrolling", "c8@0:4", 0, 0, 0, 0 },
    { '+', "SBRootFolder", "maxListCount", "i8@0:4", 0, 0, 0, 0 },
    { '+', "SBUIController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBUIController", "window", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isDimmed", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayController", "isLocked", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SpringBoard", "_accessibilityFrontMostApplication", "@8@0:4", 0, 0, 0, 0 },
};
#define SHARED(i) SEND(id)((id)need[i].owner, need[i].name)
#define TO(i, o) SEND(void)((o), need[i].name)
#define GET(i, o) SEND(id)((o), need[i].name)
#define NUM(i, o) SEND(int)((o), need[i].name)

static int on, seconds, city_, date_, degrees_, unit, wanted_page, flips, taps, day24;       /* the choices */
static int ready, ready_token;  /* the methods and the pictures are there */
static id page_view, limited;   /* the page with the clock, and its model while the limit of eight is on. Only compared, never followed, except right after a lookup */
static id clock_view;

/* ---- the pictures ---- */
static const unsigned char *pack;
struct entry { char name[12]; unsigned short w, h; unsigned at; };

static int open_pack(void)
{
    int f = open(PACK, O_RDONLY);
    struct stat st;
    void *p = MAP_FAILED;
    unsigned i, n;
    size_t bytes = 0;

    if (f < 0)
        return 0;
    if (!fstat(f, &st) && st.st_size > 4096 && st.st_size < 1 << 25)
        p = mmap(0, bytes = (size_t)st.st_size, PROT_READ, MAP_PRIVATE | MAP_FILE, f, 0);
    (void)close(f);
    if (p == MAP_FAILED)
        return 0;
    pack = p;
    n = *(const unsigned *)(const void *)(pack + 4);
    if (memcmp(pack, "LHC1", 4) || n > 200)
        goto bad;
    for (i = 0; i < n; i++) {
        const struct entry *e = (const struct entry *)(const void *)(pack + 8) + i;

        if (e->at & 3 || e->at > bytes || (size_t)e->w * e->h * 4 > bytes - e->at || e->name[11])
            goto bad;
    }
    return 1;
bad:
    (void)munmap(p, bytes);
    pack = 0;
    return 0;
}

static CGColorSpaceRef rgb(void)
{
    static CGColorSpaceRef c;

    return c ? c : (c = CGColorSpaceCreateDeviceRGB());
}
#define PIXELS ((CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little)

/* 0 = not in the file. To be released */
static CGImageRef picture(const char *name)
{
    unsigned i, n = *(const unsigned *)(const void *)(pack + 4);

    for (i = 0; i < n; i++) {
        const struct entry *e = (const struct entry *)(const void *)(pack + 8) + i;
        CGDataProviderRef p;
        CGImageRef r;

        if (strcmp(e->name, name))
            continue;
        if (!(p = CGDataProviderCreateWithData(0, pack + e->at, (size_t)e->w * e->h * 4, 0)))
            return 0;
        r = CGImageCreate(e->w, e->h, 8, 32, (size_t)e->w * 4, rgb(), PIXELS, p, 0, 0, kCGRenderingIntentDefault);
        CGDataProviderRelease(p);
        return r;
    }
    return 0;
}

static CGContextRef canvas(int w, int h) { return CGBitmapContextCreate(0, (size_t)w, (size_t)h, 8, (size_t)w * 4, rgb(), PIXELS); }

/* x, y from the upper left corner, in the size it has */
static void stamp(CGContextRef c, int h, const char *name, int x, int y)
{
    CGImageRef i = picture(name);

    if (i) {
        CGContextDrawImage(c, CGRectMake(x, h - y - (int)CGImageGetHeight(i), CGImageGetWidth(i), CGImageGetHeight(i)), i);
        CGImageRelease(i);
    }
}

/* ---- layers ---- */
static void begin(void)
{
    SEND(void)(K("CATransaction"), S("begin"));
    SEND(void, BOOL)(K("CATransaction"), S("setDisableActions:"), 1);
}
static void commit(void) { SEND(void)(K("CATransaction"), S("commit")); }

static void place(id l, float x, float y, float w, float h) { SEND(void, Box)(l, S("setFrame:"), (Box){ x, y, w, h }); }
static void put(id l, CGImageRef i) { SEND(void, id)(l, S("setContents:"), (id)i); }
static void put_named(id l, const char *name)
{
    CGImageRef i = picture(name);

    put(l, i);
    CGImageRelease(i);
}
static void alpha(id l, float a) { SEND(void, float)(l, S("setOpacity:"), a); }

/* belongs to `in`, not to the caller */
static id layer(id in, const char *name, float x, float y, float w, float h)
{
    id l = SEND(id)(K("CALayer"), S("layer"));

    place(l, x, y, w, h);
    if (name)
        put_named(l, name);
    SEND(void, id)(in, S("addSublayer:"), l);
    return l;
}

/* a view of this size on the screen (pixels), and in it a layer that counts in pixels */
static id pixel_view(Class k, int w, int h, id *inside_)
{
    id v = SEND(id, Box)(SEND(id)((id)k, S("alloc")), S("initWithFrame:"), (Box){ 0, 0, (float)w / 1.5f, (float)h * 0.6f }), l = SEND(id)(K("CALayer"), S("layer"));
    Turn t = { { 1 / 1.5f, 0, 0, 0, 0, 0.6f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };

    SEND(void, Spot)(l, S("setAnchorPoint:"), (Spot){ 0, 0 });
    place(l, 0, 0, (float)w, (float)h);
    SEND(void, Turn)(l, S("setTransform:"), t);
    SEND(void, id)(SEND(id)(v, S("layer")), S("addSublayer:"), l);
    *inside_ = l;
    return v;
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

/* values at these parts of `took` seconds, `times` times; before and after it the layer is as it was set. Has a fixed end */
static void run(id l, const char *path, const float *v, const float *at, int n, double took, float times)
{
    CFStringRef p = CFStringCreateWithCString(0, path, kCFStringEncodingASCII);
    id a = SEND(id, CFStringRef)(K("CAKeyframeAnimation"), S("animationWithKeyPath:"), p);
    CFArrayRef list = numbers(v, n);

    SEND(void, CFArrayRef)(a, S("setValues:"), list);
    CFRelease(list);
    if (at) {
        list = numbers(at, n);
        SEND(void, CFArrayRef)(a, S("setKeyTimes:"), list);
        CFRelease(list);
    }
    SEND(void, double)(a, S("setDuration:"), took);
    SEND(void, float)(a, S("setRepeatCount:"), times);
    SEND(void, id, CFStringRef)(l, S("addAnimation:forKey:"), a, p);
    CFRelease(p);
}
static void glide(id l, const char *path, float from, float to, double took)
{
    float v[2] = { from, to };

    run(l, path, v, 0, 2, took, 1);
}

/* once, when nothing is scrolled */
static void after(double wait, CFRunLoopTimerCallBack f)
{
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + wait, 0, 0, 0, f, 0);

    if (t) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopDefaultMode);
        CFRelease(t);
    }
}

/* ---- the choices ---- */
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

static CFLocaleRef language(void)
{
    CFArrayRef a = CFLocaleCopyPreferredLanguages();
    CFLocaleRef l = a && CFArrayGetCount(a) ? CFLocaleCreate(0, (CFStringRef)CFArrayGetValueAtIndex(a, 0)) : 0;

    if (a)
        CFRelease(a);
    return l ? l : CFLocaleCopyCurrent();
}

static int phone_has_24(void)
{
    CFLocaleRef l = CFLocaleCopyCurrent();
    CFStringRef f = CFDateFormatterCreateDateFormatFromTemplate(0, CFSTR("j"), 0, l);
    int r = f && (CFStringFind(f, CFSTR("H"), 0).location != kCFNotFound || CFStringFind(f, CFSTR("k"), 0).location != kCFNotFound);

    if (f)
        CFRelease(f);
    CFRelease(l);
    return r;
}

static void read_choices(void)
{
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    on = choice(CFSTR(X_CLOCK), 0, 2);
    day24 = choice(CFSTR(X_CLOCK_24), 0, 3);
    day24 = day24 ? day24 - 1 : phone_has_24();
    seconds = choice(CFSTR(X_CLOCK_SECONDS), 0, 2);
    city_ = choice(CFSTR(X_CLOCK_CITY), 1, 2);
    date_ = choice(CFSTR(X_CLOCK_DATE), 0, 2);
    degrees_ = choice(CFSTR(X_CLOCK_DEGREES), 1, 2);
    unit = choice(CFSTR(X_CLOCK_UNIT), 0, 3);
    wanted_page = choice(CFSTR(X_CLOCK_PAGE), 0, 32);
    flips = choice(CFSTR(X_CLOCK_FLIP), 1, 2);
    taps = choice(CFSTR(X_CLOCK_TAP), 1, 2);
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
static int whole(CFStringRef key, CFStringRef domain, int otherwise)
{
    CFTypeRef v = pref(key, domain, CFNumberGetTypeID());

    if (v) {
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &otherwise);
        CFRelease(v);
    }
    return otherwise;
}
static void set_whole(CFStringRef key, CFStringRef domain, int n)
{
    CFNumberRef v = CFNumberCreate(0, kCFNumberIntType, &n);

    CFPreferencesSetAppValue(key, v, domain);
    CFRelease(v);
}
static int standing(void) { return whole(CFSTR("Page"), OWN_DOMAIN, -1); }

/* ---- weather ---- */
enum { NO_SKY, SUN, SUN_CLOUDS, CLOUDS, MOON, MOON_CLOUDS, RAIN, STORM, SNOW, ICE, FOG, WIND, COLD, HOT, SKIES };
static struct { int known, code, range, celsius, local, index; double now, high, low, age, when, read; CFStringRef city, id; } sky;
/* local, index: where Weather keeps this city; id: its number; when: time of this weather; read: when we looked */

/* Yahoo's number -> HTC's sign and what is shown; the same signs as SIGN in tools/make_pack.py */
static const struct { unsigned char sign, kind; } signs[48] = {
    { 53, STORM }, { 15, STORM }, { 53, STORM }, { 15, STORM }, { 15, STORM }, { 29, SNOW }, { 29, SNOW }, { 29, SNOW },
    { 26, ICE }, { 12, RAIN }, { 26, ICE }, { 18, RAIN }, { 18, RAIN }, { 19, SNOW }, { 19, SNOW }, { 22, SNOW },
    { 22, SNOW }, { 25, ICE }, { 25, ICE }, { 11, FOG }, { 11, FOG }, { 5, FOG }, { 11, FOG }, { 32, WIND },
    { 32, WIND }, { 31, COLD }, { 7, CLOUDS }, { 38, MOON_CLOUDS }, { 6, SUN_CLOUDS }, { 36, MOON_CLOUDS }, { 4, SUN_CLOUDS }, { 33, MOON },
    { 1, SUN }, { 34, MOON }, { 2, SUN }, { 29, RAIN }, { 30, HOT }, { 17, STORM }, { 17, STORM }, { 17, STORM },
    { 18, RAIN }, { 22, SNOW }, { 22, SNOW }, { 22, SNOW }, { 3, SUN_CLOUDS }, { 15, STORM }, { 22, SNOW }, { 15, STORM },
};
enum { EN, HANS, JA, HANT, TONGUES };
static const char *const words[SKIES][TONGUES] = {
    { "", "", "", "" }, { "Sunny", "晴", "晴れ", "晴" }, { "Partly Cloudy", "多云", "晴れ時々曇り", "多雲" }, { "Cloudy", "阴", "曇り", "陰" }, { "Clear", "晴", "晴れ", "晴" },
    { "Partly Cloudy", "多云", "晴れ時々曇り", "多雲" }, { "Rain", "雨", "雨", "雨" }, { "Thunderstorm", "雷雨", "雷雨", "雷雨" }, { "Snow", "雪", "雪", "雪" },
    { "Freezing Rain", "冻雨", "みぞれ", "凍雨" }, { "Fog", "雾", "霧", "霧" }, { "Windy", "大风", "強風", "大風" }, { "Cold", "寒冷", "寒い", "寒冷" }, { "Hot", "炎热", "猛暑", "炎熱" },
};
static const char *const no_city[TONGUES] = { "Choose a city in Weather", "请在“天气”中选择城市", "“天気”で都市を選択してください", "請在「天氣」中選擇城市" };
static const char *const no_weather[TONGUES] = { "No weather yet", "还没有天气数据", "天気データなし", "尚無天氣資料" };
static const char *const updated[TONGUES] = { "Updated ", "更新于 ", "更新 ", "更新於 " };

/* a number, or a text with one */
static int value(CFDictionaryRef d, CFStringRef key, double *n)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);
    char t[24], *end;

    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, n);
    if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetCString((CFStringRef)v, t, sizeof t, kCFStringEncodingUTF8))
        return 0;
    *n = strtod(t, &end);
    return end != t && *n > -200 && *n < 200;
}
static double shown(double t, int is_c)
{
    if (sky.celsius && !is_c)
        t = (t - 32) / 1.8;
    else if (!sky.celsius && is_c)
        t = t * 1.8 + 32;
    return floor(t + 0.5);
}

/* The city Weather shows, to be released. With Local Weather that one is number 0 and has a place of its own, the others count from 1 (loadSavedCities,
 * 36ff0990). Without a usable local city: the first of the others, as its name is shown with it */
static CFDictionaryRef shown_city(int *local, int *index)
{
    CFTypeRef own = 0, list, v = 0;
    CFIndex n;
    int i, has_own;

    (void)CFPreferencesAppSynchronize(WEATHER);
    i = whole(CFSTR("ActiveCity"), WEATHER, 0);
    has_own = CFPreferencesGetAppBooleanValue(CFSTR("LocalWeatherEnabledKey"), WEATHER, 0) != 0;
    *local = 0;
    if (has_own && i <= 0 && (own = pref(CFSTR("LocalWeather"), WEATHER, CFDictionaryGetTypeID()))) {
        v = CFDictionaryGetValue((CFDictionaryRef)own, CFSTR("Name"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)v)) {
            *local = 1;
            *index = 0;
            return (CFDictionaryRef)own;
        }
        CFRelease(own);
    }
    i -= has_own;
    v = 0;
    list = pref(CFSTR("Cities"), WEATHER, CFArrayGetTypeID());
    if (list && (n = CFArrayGetCount((CFArrayRef)list)) > 0) {
        *index = i >= 0 && i < n ? i : 0;
        v = CFArrayGetValueAtIndex((CFArrayRef)list, *index);
        v = v && CFGetTypeID(v) == CFDictionaryGetTypeID() ? CFRetain(v) : 0;
    }
    if (list)
        CFRelease(list);
    return (CFDictionaryRef)v;
}
/* a whole number, or a text with one */
static int entry(CFDictionaryRef c, CFStringRef key, int *n)
{
    CFTypeRef v = CFDictionaryGetValue(c, key);

    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        return CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, n);
    if (!v || CFGetTypeID(v) != CFStringGetTypeID() || !CFStringGetLength((CFStringRef)v))
        return 0;
    *n = (int)CFStringGetIntValue((CFStringRef)v);
    return 1;
}
/* what is seen of the saved sign now, by day or by night there; also for the status bar */
int weather_code_now(CFDictionaryRef c, int code)
{
    int rise, set, east;

    return entry(c, CFSTR("SunriseTime"), &rise) && entry(c, CFSTR("SunsetTime"), &set) && entry(c, CFSTR("SecondsFromGMT"), &east) ?
        sky_code_now(code, CFAbsoluteTimeGetCurrent(), east, rise, set) : code;
}
/* for the status bar (extras.c), also with the clock off */
int weather_celsius(void) { return unit ? unit == 1 : CFPreferencesGetAppBooleanValue(CFSTR("Celsius"), WEATHER, 0) != 0; }
CFDictionaryRef weather_city(void)
{
    int local, index;

    return shown_city(&local, &index);
}

static void look_sky(void)
{
    CFTypeRef v, when, days;
    CFDictionaryRef c;
    int is_c = 0;
    double code = -1;

    if (sky.city)
        CFRelease(sky.city);
    if (sky.id)
        CFRelease(sky.id);
    memset(&sky, 0, sizeof sky);
    sky.read = CFAbsoluteTimeGetCurrent();
    sky.age = 1e9;
    sky.code = -1;
    if ((c = shown_city(&sky.local, &sky.index))) {
        v = CFDictionaryGetValue(c, CFSTR("Name"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID())
            sky.city = (CFStringRef)CFRetain(v);
        v = CFDictionaryGetValue(c, CFSTR("Woeid"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)v))
            sky.id = (CFStringRef)CFRetain(v);
        when = CFDictionaryGetValue(c, CFSTR("UpateTime"));             /* Apple's own spelling */
        if (when && CFGetTypeID(when) == CFDateGetTypeID())
            sky.age = fabs(sky.read - (sky.when = CFDateGetAbsoluteTime((CFDateRef)when)));
        v = CFDictionaryGetValue(c, CFSTR("DataIsCelsius"));
        if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
            is_c = CFBooleanGetValue((CFBooleanRef)v);
        else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
            (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &is_c);
        sky.celsius = weather_celsius();
        if (value(c, CFSTR("BigIcon"), &code) && code >= 0 && code < 48)
            sky.code = weather_code_now(c, (int)code);
        if (sky.age < 1e9 && value(c, CFSTR("Temperature"), &sky.now)) {        /* without a time it is not known what it is worth */
            sky.known = 1;
            sky.now = shown(sky.now, is_c);
            days = CFDictionaryGetValue(c, CFSTR("DayForecasts"));
            if (sky.age < WEATHER_AGE && days && CFGetTypeID(days) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)days)) {
                v = CFArrayGetValueAtIndex((CFArrayRef)days, 0);        /* today */
                if (v && CFGetTypeID(v) == CFDictionaryGetTypeID() && value((CFDictionaryRef)v, CFSTR("High"), &sky.high) &&
                    value((CFDictionaryRef)v, CFSTR("Low"), &sky.low)) {
                    sky.range = 1;
                    sky.high = shown(sky.high, is_c);
                    sky.low = shown(sky.low, is_c);
                }
            }
        }
    }
    if (c)
        CFRelease(c);
}
static int kind(void) { return sky.known && sky.code >= 0 ? signs[sky.code].kind : NO_SKY; }

/* ---- the clock itself ---- */
/* the clock with two cards, and the one with three. x of the cards; in a card: x of the left, right and only digit, their y; am/pm: x, y below two digits, beside one */
static const struct size { int w, h, split, y, x[CARDS], digit[3], digit_y, ap[3]; const char *face, *d, *am, *pm, *back; } sizes[2] = {
    { 160, 180, 87, 12, { 43, 239, 0 }, { 7, 85, 43 }, 29, { 10, 155, 132 }, "face", "d0", "am", "pm", "back" },
    { 112, 126, 61, 30, { 43, 165, 287 }, { 5, 59, 31 }, 20, { 7, 108, 92 }, "face3", "n0", "am3", "pm3", "back3" },
};
static int three;               /* the clock that stands has three cards */
#define Z (&sizes[three])
static struct card { id box, up, down, old_up, old_down, new_down; CGImageRef now; int number; } cards[CARDS];
static id text, sign_, second[2];
static int second_now[2], line_day;
static double sky_looked;

static int wants_three(void)
{
    static int has = -1;

    if (has < 0) {
        CGImageRef i = picture("back3"), j = picture("pm3");            /* the last of the new pictures */

        has = i && j;
        CGImageRelease(i);
        CGImageRelease(j);
    }
    return seconds && has;
}

/* number: hours, minutes or seconds, with a leading 0 for the last two. ap: 0 nothing, 1 am, 2 pm */
static CGImageRef face(int number, int two, int ap)
{
    CGContextRef c = canvas(Z->w, Z->h);
    CGImageRef r;
    char d[3] = { Z->d[0], '0', 0 };

    if (!c)
        return 0;
    two |= number > 9;
    stamp(c, Z->h, Z->face, 0, 0);
    if (two) {
        d[1] = (char)('0' + number / 10);
        stamp(c, Z->h, d, Z->digit[0], Z->digit_y);
    }
    d[1] = (char)('0' + number % 10);
    stamp(c, Z->h, d, Z->digit[two ? 1 : 2], Z->digit_y);
    if (ap)
        stamp(c, Z->h, ap == 1 ? Z->am : Z->pm, Z->ap[0], Z->ap[two ? 1 : 2]);
    r = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    return r;
}

static id half(id box, int lower)
{
    id l = SEND(id)(K("CALayer"), S("layer"));
    float s = (float)Z->split / (float)Z->h;

    SEND(void, Spot)(l, S("setAnchorPoint:"), (Spot){ 0.5f, lower ? 0 : 1 });
    place(l, 0, lower ? (float)Z->split : 0, (float)Z->w, (float)(lower ? Z->h - Z->split : Z->split));
    SEND(void, Box)(l, S("setContentsRect:"), lower ? (Box){ 0, s, 1, 1 - s } : (Box){ 0, 0, 1, s });
    SEND(void, id)(box, S("addSublayer:"), l);
    return l;
}

/* the upper half of the old number falls over, 0.22 s, then the lower half of the new one lands on the old one, 0.22 s. Takes over `next` */
static void turn(struct card *c, CGImageRef next, int animated)
{
    static const float fall[3] = { 0, -1.5708f, -1.5708f }, land[3] = { 1.5708f, 1.5708f, 0 }, middle[3] = { 0, 0.5f, 1 };
    static const float first_[4] = { 1, 1, 0, 0 }, last[4] = { 0, 0, 1, 1 }, both[2] = { 1, 1 }, cut[4] = { 0, 0.499f, 0.5f, 1 };

    begin();
    if (animated && c->now) {
        put(c->old_up, c->now);
        put(c->old_down, c->now);
        put(c->new_down, next);
        run(c->old_up, "transform.rotation.x", fall, middle, 3, 0.44, 1);
        run(c->old_up, "opacity", first_, cut, 4, 0.44, 1);
        run(c->old_down, "opacity", both, 0, 2, 0.44, 1);
        run(c->new_down, "transform.rotation.x", land, middle, 3, 0.44, 1);
        run(c->new_down, "opacity", last, cut, 4, 0.44, 1);
    }
    put(c->up, next);
    put(c->down, next);
    commit();
    CGImageRelease(c->now);
    c->now = next;
}

static void show_time(int animated)
{
    time_t t = time(0);
    struct tm m;
    int n[CARDS], i, h;
    char s[3] = "s0";

    tzset();
    if (!localtime_r(&t, &m))
        return;
    h = day24 ? m.tm_hour : m.tm_hour % 12 ? m.tm_hour % 12 : 12;
    n[0] = h | (day24 ? 0 : m.tm_hour < 12 ? 0x100 : 0x200);
    n[1] = m.tm_min;
    n[2] = m.tm_sec % 60;
    for (i = 0; i < 2 + three; i++)
        if (n[i] != cards[i].number) {
            CGImageRef f = face(n[i] & 0xff, i > 0, n[i] >> 8);

            if (!f)
                continue;
            turn(&cards[i], f, animated && flips);
            cards[i].number = n[i];
        }
    begin();
    for (i = 0; i < 2; i++) {
        int d = seconds && !three ? (i ? m.tm_sec % 10 : m.tm_sec % 60 / 10) : -1;

        if (d == second_now[i])
            continue;
        second_now[i] = d;
        s[1] = (char)('0' + d);
        if (d < 0)
            put(second[i], 0);
        else
            put_named(second[i], s);
    }
    commit();
    if (m.tm_yday != line_day) {
        line_day = m.tm_yday;
        sky_looked = 0;                 /* a new date below the clock */
    }
}

/* one line, y = where the letters stand; align as UITextAlignment: 0 left, 2 right */
static void write_line(CFStringRef t, id font, float x, float y, float w, int align)
{
    float up = SEND(float)(font, S("ascender")), high = SEND(float)(font, S("lineHeight"));
    int i;

    for (i = 1; i >= 0; i--) {          /* a dark one below the white one */
        SEND(void)(SEND(id, float, float)(K("UIColor"), S("colorWithWhite:alpha:"), i ? 0 : 1, i ? 0.8f : 1), S("set"));
        (void)STRET(Extent, Box, id, int, int)((id)t, S("drawInRect:withFont:lineBreakMode:alignment:"),
            (Box){ x + (float)i, y - up + (float)i, w, high + 2 }, font, 4, align);
    }
}
static id system_font(float size) { return SEND(id, float)(K("UIFont"), S("systemFontOfSize:"), size); }
static id thin_font(float size)
{
    id f = SEND(id, CFStringRef, float)(K("UIFont"), S("fontWithName:size:"), CFSTR("HelveticaNeue-Light"), size);

    return f ? f : system_font(size);
}
static void write_degrees(double n, id f, float x, float y, float w)
{
    char s[16];
    CFStringRef t;

    (void)snprintf(s, sizeof s, "%d\xC2\xB0", (int)n);
    t = CFStringCreateWithCString(0, s, kCFStringEncodingUTF8);
    write_line(t, f, x, y, w, 2);
    CFRelease(t);
}

/* Weather saves by putting a new file in the place of the old one. 1 = another file than the one that is drawn */
static struct stat sky_file;
static double sky_stat;
static int sky_file_new(void)
{
    struct stat s;

    sky_stat = CFAbsoluteTimeGetCurrent();
    return !stat(WEATHER_FILE, &s) && (s.st_ino != sky_file.st_ino || s.st_mtime != sky_file.st_mtime || s.st_size != sky_file.st_size);
}

/* "Updated 14:05", of another day "Updated 27 Dec". To be released */
static CFStringRef time_of_sky(CFLocaleRef l, int tongue)
{
    time_t now = time(0), then = (time_t)(sky.when + kCFAbsoluteTimeIntervalSince1970);
    struct tm a, b;
    CFStringRef f, t = 0, r = 0;
    CFDateFormatterRef d = CFDateFormatterCreate(0, l, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);

    if (d && localtime_r(&now, &a) && localtime_r(&then, &b)) {
        f = CFDateFormatterCreateDateFormatFromTemplate(0, a.tm_yday != b.tm_yday || a.tm_year != b.tm_year ? CFSTR("MMMd") : day24 ? CFSTR("Hmm") : CFSTR("hmma"), 0, l);
        if (f) {
            CFDateFormatterSetFormat(d, f);
            CFRelease(f);
            t = CFDateFormatterCreateStringWithAbsoluteTime(0, d, sky.when);
        }
    }
    if (t) {
        f = CFStringCreateWithCString(0, updated[tongue], kCFStringEncodingUTF8);
        r = CFStringCreateWithFormat(0, 0, CFSTR("%@%@"), f, t);
        CFRelease(f);
        CFRelease(t);
    }
    if (d)
        CFRelease(d);
    return r;
}

/* the text below the cards: 420x50, its corner is 10 right and 207 down in the clock */
static void show_sky(void)
{
    CFLocaleRef l = language();
    CFStringRef name = CFLocaleGetIdentifier(l), line[3] = { 0, 0, 0 };
    int tongue = CFStringHasPrefix(name, CFSTR("zh-Hant")) ? HANT : CFStringHasPrefix(name, CFSTR("zh")) ? HANS : CFStringHasPrefix(name, CFSTR("ja")) ? JA : EN, n = 0, i, old;
    CGContextRef c = canvas(420, 50);
    char s[8];

    if (stat(WEATHER_FILE, &sky_file))  /* before it is read: what is saved meanwhile is seen at the next look */
        memset(&sky_file, 0, sizeof sky_file);
    look_sky();
    sky_looked = CFAbsoluteTimeGetCurrent();
    old = sky.known && sky.age >= OLD_AGE;
    if (city_ && sky.city)
        line[n++] = (CFStringRef)CFRetain(sky.city);
    if (date_ && !(n && (old || (sky.city && !sky.known)))) {           /* two lines: what is wrong with the weather is one of them */
        CFStringRef f = CFDateFormatterCreateDateFormatFromTemplate(0, CFSTR("EEEMMMd"), 0, l);
        CFDateFormatterRef d = CFDateFormatterCreate(0, l, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);

        if (d && f) {
            CFDateFormatterSetFormat(d, f);
            line[n++] = CFDateFormatterCreateStringWithAbsoluteTime(0, d, sky_looked);
        }
        if (d)
            CFRelease(d);
        if (f)
            CFRelease(f);
    }
    if (old)
        line[n++] = time_of_sky(l, tongue);
    else if (kind())
        line[n++] = CFStringCreateWithCString(0, words[kind()][tongue], kCFStringEncodingUTF8);
    else if (sky.city && !sky.known)
        line[n++] = CFStringCreateWithCString(0, no_weather[tongue], kCFStringEncodingUTF8);
    if (c) {
        CGImageRef r;

        CGContextTranslateCTM(c, 0, 50);
        CGContextScaleCTM(c, 1, -1);
        UIGraphicsPushContext(c);
        for (i = 0; i < n && i < 2; i++)
            if (line[i])
                write_line(line[i], system_font(old && i == n - 1 ? 15 : i ? 18 : 19), 11, i ? 39 : 17, 122, 0);
        if (!sky.city) {                /* a tap opens Weather */
            CFStringRef t = CFStringCreateWithCString(0, no_city[tongue], kCFStringEncodingUTF8);

            write_line(t, system_font(19), n ? 140 : 11, 28, n ? 270 : 398, 1);
            CFRelease(t);
        }
        if (degrees_ && sky.known) {
            write_degrees(sky.now, thin_font(36), sky.range ? 267 : 330, 35, 80);
            if (sky.range) {
                id small = system_font(16);

                write_line(CFSTR("H:"), small, 357, 17, 24, 0);
                write_line(CFSTR("L:"), small, 357, 37, 24, 0);
                write_degrees(sky.high, small, 370, 17, 42);
                write_degrees(sky.low, small, 370, 37, 42);
            }
        }
        UIGraphicsPopContext();
        r = CGBitmapContextCreateImage(c);
        begin();
        put(text, r);
        if (kind()) {
            (void)snprintf(s, sizeof s, "w%d", signs[sky.code].sign);
            put_named(sign_, s);
        } else
            put(sign_, 0);
        commit();
        CGImageRelease(r);
        CGContextRelease(c);
    }
    for (i = 0; i < n; i++)
        if (line[i])
            CFRelease(line[i]);
    CFRelease(l);
}

static int types_are(const char *cls, const char *sel, const char *types)
{
    Method m = class_getInstanceMethod((Class)objc_getClass(cls), S(sel));
    const char *t = m ? method_getTypeEncoding(m) : 0;

    return t && !strcmp(t, types);
}
static void open_weather(void)
{
    if (types_are("SpringBoard", "launchApplicationWithIdentifier:suspended:", "c16@0:4@8c12"))
        (void)SEND(int, CFStringRef, BOOL)(SEND(id)(K("UIApplication"), S("sharedApplication")), S("launchApplicationWithIdentifier:suspended:"), CFSTR("com.apple.weather"), 0);
}

static void play(void);
static void ignore(id self, SEL name, id touches, id event) { (void)self, (void)name, (void)touches, (void)event; }
static void touch_ended(id self, SEL name, id touches, id event)
{
    id icons = SHARED(ICONS);

    (void)self, (void)name, (void)touches, (void)event;
    if (!icons || YES_(NUM(EDITING, icons)) || YES_(NUM(SCROLLING, icons)))
        return;
    if (sky.known)
        play();
    else
        open_weather();
}

static Class view_class(const char *name, IMP began, IMP ended)
{
    Class k = objc_allocateClassPair((Class)objc_getClass("UIView"), name, 0);

    if (!k)
        return (Class)objc_getClass(name);
    (void)class_addMethod(k, S("touchesBegan:withEvent:"), began, "v16@0:4@8@12");
    (void)class_addMethod(k, S("touchesMoved:withEvent:"), (IMP)ignore, "v16@0:4@8@12");
    (void)class_addMethod(k, S("touchesEnded:withEvent:"), ended, "v16@0:4@8@12");
    (void)class_addMethod(k, S("touchesCancelled:withEvent:"), (IMP)ignore, "v16@0:4@8@12");
    objc_registerClassPair(k);
    return k;
}

static void make_clock(void)
{
    Turn deep = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };
    id in;
    int i;

    if (clock_view)
        return;
    three = wants_three();
    deep.m[11] = -1.0f / (float)(4 * Z->h);
    begin();
    clock_view = pixel_view(view_class("LeoClockView", (IMP)ignore, (IMP)touch_ended), WIDE, HIGH, &in);
    (void)layer(in, Z->back, 0, 0, 440, 264);
    for (i = 0; i < 2 + three; i++) {
        struct card *c = &cards[i];

        c->number = -1;
        c->box = layer(in, 0, (float)Z->x[i], (float)Z->y, (float)Z->w, (float)Z->h);
        SEND(void, Turn)(c->box, S("setSublayerTransform:"), deep);
        c->up = half(c->box, 0);
        c->down = half(c->box, 1);
        alpha(c->old_down = half(c->box, 1), 0);
        alpha(c->old_up = half(c->box, 0), 0);
        alpha(c->new_down = half(c->box, 1), 0);
    }
    for (i = 0; i < 2; i++) {
        second[i] = layer(in, 0, 209 + 12 * (float)i, 60, 12, 20);
        second_now[i] = -1;
    }
    text = layer(in, 0, 10, 207, 420, 50);
    sign_ = layer(in, 0, 126, 142, 178, 178);
    commit();
    line_day = -1;
}

static void drop_clock(void)
{
    int i;

    if (!clock_view)
        return;
    SEND(void)(clock_view, S("removeFromSuperview"));
    SEND(void)(clock_view, S("release"));
    clock_view = 0;
    for (i = 0; i < CARDS; i++) {
        CGImageRelease(cards[i].now);
        cards[i].now = 0;
    }
}

/* ---- the effect of a tap ---- */
static id show;                 /* the view with the weather, 0 = none */
static CFRunLoopTimerRef show_end;

static void drop_show(void)
{
    id v = show;

    if (show_end) {
        CFRunLoopTimerInvalidate(show_end);
        CFRelease(show_end);
        show_end = 0;
    }
    show = 0;
    if (v) {
        SEND(void)(v, S("removeFromSuperview"));
        SEND(void)(v, S("release"));
    }
}
static void show_over(CFRunLoopTimerRef t, void *info) { (void)t, (void)info; drop_show(); }

/* in every mode: it has to go also while something is scrolled or an alert stands there */
static void show_for(double wait)
{
    if (show_end) {
        CFRunLoopTimerInvalidate(show_end);
        CFRelease(show_end);
    }
    show_end = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + wait, 0, 0, 0, show_over, 0);
    if (show_end)
        CFRunLoopAddTimer(CFRunLoopGetMain(), show_end, kCFRunLoopCommonModes);
    else
        drop_show();
}
static int showing(void) { return show && YES_(SEND(int)(show, S("isUserInteractionEnabled"))); }
/* a tap or Home */
static void end_show(void)
{
    id l;

    if (!showing())
        return;
    SEND(void, BOOL)(show, S("setUserInteractionEnabled:"), 0);         /* from now on the finger reaches the icons again */
    l = SEND(id)(show, S("layer"));
    alpha(l, 0);
    glide(l, "opacity", 1, 0, 0.25);
    show_for(0.25);
}
static void show_touched(id self, SEL name, id touches, id event)
{
    (void)self, (void)name, (void)touches, (void)event;
    end_show();
}

static void tint(id in, float r, float g, float b, float a)
{
    id l = layer(in, 0, 0, 0, WIDTH, HEIGHT);
    float v[4] = { r, g, b, a };
    CGColorRef c = CGColorCreate(rgb(), v);

    SEND(void, CGColorRef)(l, S("setBackgroundColor:"), c);
    CGColorRelease(c);
}
/* a layer that drifts by dx for the whole time */
static id drift(id in, const char *name, float x, float y, float w, float h, float dx)
{
    id l = layer(in, name, x, y, w, h);

    glide(l, "transform.translation.x", 0, dx, LEN);
    return l;
}
static id again(id in, id same, float x, float y, float w, float h)      /* another layer with the picture of `same` */
{
    id l = layer(in, 0, x, y, w, h);

    SEND(void, id)(l, S("setContents:"), SEND(id)(same, S("contents")));
    return l;
}
/* a sheet of rain or snow that goes on for ever: one picture, two layers, together never more than one screen */
static void falling(id in, const char *name, double took)
{
    static const float v[2] = { 0, HEIGHT };
    id both = layer(in, 0, 0, -HEIGHT, WIDTH, 2 * HEIGHT), a = layer(both, name, 0, 0, WIDTH, HEIGHT);

    (void)again(both, a, 0, HEIGHT, WIDTH, HEIGHT);
    run(both, "transform.translation.y", v, 0, 2, took, (float)ceil(LEN / took));
}
static void cloud_bank(id in)           /* along the upper edge, coming down */
{
    static const struct { const char *name; float x, y, w, h, dx; } c[3] = {
        { "c2", -130, -110, 480, 344, 40 }, { "c2", 190, -90, 440, 315, -40 }, { "c3", 20, -170, 440, 357, 25 } };
    static const float down[3] = { -260, 0, 0 }, at[3] = { 0, 0.14f, 1 };
    int i;

    for (i = 0; i < 3; i++)
        run(drift(in, c[i].name, c[i].x, c[i].y, c[i].w, c[i].h, c[i].dx), "transform.translation.y", down, at, 3, LEN, 1);
}
static void clouds(id in, int many)
{
    static const struct { const char *name; float x, y, w, h, dx, a; } c[4] = {
        { "c1", -230, 20, 560, 420, 150, 0.8f }, { "c2", 150, 240, 540, 387, -120, 0.72f }, { "c3", -170, 440, 580, 470, 130, 0.72f }, { "c1", 170, 560, 440, 330, -90, 0.7f } };
    int i;

    for (i = 0; i < many; i++)
        alpha(drift(in, c[i].name, c[i].x, c[i].y, c[i].w, c[i].h, c[i].dx), c[i].a);
}
static void drops_on_glass(id in, int wiped)
{
    static const struct { short x, y; char n; float at; } d[12] = {
        { 60, 130, 0, 0.05f }, { 330, 90, 1, 0.09f }, { 200, 220, 4, 0.13f }, { 410, 300, 2, 0.17f }, { 110, 380, 3, 0.2f }, { 280, 420, 5, 0.24f },
        { 380, 540, 0, 0.27f }, { 40, 600, 1, 0.3f }, { 220, 640, 2, 0.33f }, { 150, 520, 4, 0.36f }, { 430, 690, 3, 0.39f }, { 300, 300, 1, 0.42f } };
    int i;

    for (i = 0; i < 12; i++) {
        char name[7] = "drop0";
        CGImageRef p;
        id l;
        float gone = wiped ? 0.62f - 0.12f * (float)d[i].x / WIDTH : 0.98f;            /* when the wiper is there: it comes from the right */
        float v[5] = { 0, 0, 1, 1, 0 }, at[5] = { 0, d[i].at, d[i].at + 0.01f, gone, gone + 0.01f }, down[3] = { 0, 0, 26 }, at_y[3] = { 0, d[i].at + 0.04f, 1 };

        name[4] = (char)('0' + d[i].n);
        if (!(p = picture(name)))
            continue;
        l = layer(in, 0, d[i].x, d[i].y, 1.3f * (float)CGImageGetWidth(p), 1.3f * (float)CGImageGetHeight(p));
        put(l, p);
        CGImageRelease(p);
        alpha(l, 0);
        run(l, "opacity", v, at, 5, LEN, 1);
        if (d[i].n < 4)
            run(l, "transform.translation.y", down, at_y, 3, LEN, 1);
    }
}
static void wiper(id in)
{
    static const float swing[4] = { -1.12f, -1.12f, 1.12f, 1.12f }, at[4] = { 0, 0.48f, 0.64f, 1 };
    static const float there[4] = { 0, 0, 1, 1 }, there_at[4] = { 0, 0.479f, 0.48f, 1 };
    static const float smear[5] = { 0, 0, 0.8f, 0, 0 }, smear_at[5] = { 0, 0.54f, 0.62f, 0.85f, 1 };
    id s = layer(in, "smear", 0, 0, WIDTH, HEIGHT * 0.6f), l = SEND(id)(K("CALayer"), S("layer"));

    alpha(s, 0);
    run(s, "opacity", smear, smear_at, 5, LEN, 1);
    SEND(void, Spot)(l, S("setAnchorPoint:"), (Spot){ 0.5f, 0 });
    place(l, WIDTH / 2 - 57, -200, 114, 1040);
    put_named(l, "wiper");
    SEND(void, id)(in, S("addSublayer:"), l);
    run(l, "transform.rotation.z", swing, at, 4, LEN, 1);
    run(l, "opacity", there, there_at, 4, LEN, 1);
    alpha(l, 0);                        /* at rest it would hang down in the middle of the screen */
}
static void lightning(id in)
{
    static const float light[12] = { 0, 0, 0.55f, 0.1f, 0.45f, 0, 0, 0.5f, 0.08f, 0.4f, 0, 0 };
    static const float light_at[12] = { 0, 0.2f, 0.212f, 0.225f, 0.24f, 0.29f, 0.58f, 0.592f, 0.605f, 0.62f, 0.67f, 1 };
    static const float bolt[8] = { 0, 0, 1, 0.35f, 1, 0.6f, 0, 0 };
    static const float one[8] = { 0, 0.2f, 0.21f, 0.224f, 0.24f, 0.27f, 0.32f, 1 }, next[8] = { 0, 0.58f, 0.59f, 0.604f, 0.62f, 0.65f, 0.7f, 1 };
    id a = layer(in, "bolt1", 20, 90, 400, 299), b = layer(in, "bolt2", 170, 80, 290, 410), l = layer(in, 0, 0, 0, WIDTH, HEIGHT);

    SEND(void, CGColorRef)(l, S("setBackgroundColor:"), (CGColorRef)SEND(id)(SEND(id, float, float)(K("UIColor"), S("colorWithWhite:alpha:"), 0.86f, 1), S("CGColor")));
    alpha(l, 0);
    alpha(a, 0);
    alpha(b, 0);
    run(l, "opacity", light, light_at, 12, LEN, 1);
    run(a, "opacity", bolt, one, 8, LEN, 1);
    run(b, "opacity", bolt, next, 8, LEN, 1);
}
static void sun(id in, int hot)
{
    static const float breathe[3] = { 0.8f, 1, 0.8f };

    if (hot)
        tint(in, 1, 0.45f, 0.05f, 0.18f);
    run(layer(in, "glow", 50, -290, 700, 700), "opacity", breathe, 0, 3, LEN / 2, 2);
    glide(layer(in, "rays", -80, -420, 960, 960), "transform.rotation.z", 0, 0.5f, LEN);
    glide(layer(in, "flare", 120, -60, 420, 433), "transform.translation.x", 40, -30, LEN);
}
static void moon(id in)
{
    static const float up[3] = { 170, 0, -20 }, at[3] = { 0, 0.4f, 1 };
    id a;

    tint(in, 0.01f, 0.02f, 0.07f, 0.62f);
    a = layer(in, "stars", 0, 0, WIDTH, 480);
    (void)again(in, a, 0, 480, WIDTH, 480);
    run(layer(in, "moon", 215, 90, 230, 245), "transform.translation.y", up, at, 3, LEN, 1);
}
static void wind(id in)
{
    static const struct { const char *name; float y, size, began, ended, down, spin; } leaf[6] = {
        { "leaf1", 160, 92, 0.05f, 0.42f, 180, 7 }, { "leaf2", 420, 72, 0.12f, 0.5f, -90, -6 }, { "leaf1", 560, 80, 0.26f, 0.66f, 110, 8 },
        { "leaf2", 260, 66, 0.38f, 0.74f, 200, -8 }, { "leaf1", 90, 88, 0.5f, 0.86f, 260, 6 }, { "leaf2", 640, 76, 0.58f, 0.95f, -160, -7 } };
    static const float across[2] = { -700, 700 };
    int i;

    for (i = 0; i < 4; i++) {
        double took = 1.0 + 0.22 * (i % 3);
        id l = layer(in, "wind", -60, 60.0f + 190 * (float)i, 600, 120);

        alpha(l, 0.75f);
        run(l, "transform.translation.x", across, 0, 2, took, (float)ceil(LEN / took));
    }
    for (i = 0; i < 6; i++) {
        float at[4] = { 0, leaf[i].began, leaf[i].ended, 1 }, x[4] = { 0, 0, WIDTH + 200, WIDTH + 200 }, y[4] = { 0, 0, leaf[i].down, leaf[i].down };
        float z[4] = { 0, 0, leaf[i].spin, leaf[i].spin };
        id l = layer(in, leaf[i].name, -100, leaf[i].y, leaf[i].size, leaf[i].size);

        run(l, "transform.translation.x", x, at, 4, LEN, 1);
        run(l, "transform.translation.y", y, at, 4, LEN, 1);
        run(l, "transform.rotation.z", z, at, 4, LEN, 1);
    }
}
static void fog(id in)
{
    id a;

    tint(in, 0.75f, 0.77f, 0.8f, 0.25f);
    a = drift(in, "fog", -420, -40, 1100, 460, 200);
    glide(again(in, a, -200, 220, 1100, 460), "transform.translation.x", 0, -200, LEN);
    glide(again(in, a, -420, 480, 1100, 420), "transform.translation.x", 0, 170, LEN);
}
static void frost(id in) { glide(layer(in, "frost", 0, 0, WIDTH, HEIGHT), "opacity", 0, 1, 1.5); }

static void play(void)
{
    static const float in_out[4] = { 0, 1, 1, 0 }, at[4] = { 0, 0.08f, 0.84f, 1 };
    id window = GET(WINDOW, SHARED(UI)), in;
    int k = sky.age < WEATHER_AGE ? kind() : NO_SKY, i;

    if (show || !window)
        return;
    if (!taps || !k) {                  /* no weather to show: the cards turn over once */
        if (flips)
            for (i = 0; i < 2 + three; i++)
                if (cards[i].now)
                    turn(&cards[i], CGImageRetain(cards[i].now), 1);
        return;
    }
    begin();
    show = pixel_view(view_class("LeoWeatherView", (IMP)show_touched, (IMP)ignore), WIDTH, HEIGHT, &in);
    switch (k) {
    case HOT: sun(in, 1); break;
    case SUN: sun(in, 0); break;
    case SUN_CLOUDS: sun(in, 0); clouds(in, 2); break;
    case CLOUDS: clouds(in, 4); break;
    case MOON: moon(in); break;
    case MOON_CLOUDS: moon(in); clouds(in, 2); break;
    case RAIN: tint(in, 0.05f, 0.08f, 0.12f, 0.35f); falling(in, "rain", 0.6); cloud_bank(in); drops_on_glass(in, 1); wiper(in); break;
    case STORM: tint(in, 0.03f, 0.05f, 0.09f, 0.5f); lightning(in); falling(in, "rain", 0.5); cloud_bank(in); drops_on_glass(in, 0); break;
    case COLD: frost(in); break;
    case ICE: frost(in); falling(in, "rain", 0.7); break;
    case SNOW: frost(in); falling(in, "snow1", 7); falling(in, "snow2", 4.2); break;
    case FOG: fog(in); break;
    case WIND: wind(in); break;
    }
    SEND(void, BOOL)(in, S("setMasksToBounds:"), 1);
    run(in, "opacity", in_out, at, 4, LEN, 1);
    alpha(in, 0);
    SEND(void, id)(window, S("addSubview:"), show);
    commit();
    show_for(LEN);
}

/* ---- in sight? ---- */
static CFRunLoopTimerRef beat;
static double every;

static void stop_beat(void)
{
    if (beat) {
        CFRunLoopTimerInvalidate(beat);
        CFRelease(beat);
        beat = 0;
    }
}

static id list_at(int i) { return i < 0 ? 0 : SEND(id, int)(SHARED(ICONS), need[LIST_AT].name, i); }

static int seen(void)
{
    id away = SHARED(AWAY), app = SEND(id)(K("UIApplication"), S("sharedApplication"));

    return clock_view && page_view && away && app && !YES_(NUM(DARK, away)) && !YES_(NUM(LOCKED, away)) && !GET(FRONT, app) && list_at(NUM(PAGE_NOW, SHARED(ICONS))) == page_view;
}

/* ---- new weather ---- */
static id renewing;             /* Apple's City */
static CFStringRef renew_id;    /* its number */
static double renew_tried, renew_due, net_looked, bar_asked;
static int renew_index, renew_local, renew_looks, renew_failed, net_up = -1;
static CFRunLoopTimerRef renew_next;

static id weather_prefs(void) { return SEND(id)(K("WeatherPreferences"), S("sharedPreferences")); }
static int dark(void)
{
    id away = need[AWAY].name && need[DARK].name ? SHARED(AWAY) : 0;

    return away && YES_(NUM(DARK, away));
}
static void show_or_look(void)
{
    if (clock_view)
        show_sky();
    else
        look_sky();
}

static void renew(void);
/* the clock is in sight, or the status bar has asked not long ago (it looks once a minute) */
static void renew_again(void)
{
    if (!dark() && (seen() || fabs(CFAbsoluteTimeGetCurrent() - bar_asked) < 130)) {
        show_or_look();
        renew();
    }
}
static void renew_timer(CFRunLoopTimerRef t, void *info) { (void)t, (void)info; renew_again(); }

/* the end of a try: one line in the log, and when the next one may come. In the dark nothing is asked; the next look after it does it */
static void renew_ended(const char *why, int status)
{
    static const short steps[4] = { 20, 60, 300, 900 };
    double wait = why ? steps[renew_failed < 3 ? renew_failed : 3] : RENEW_PAUSE;

    renew_failed = why ? renew_failed + 1 : 0;
    renew_due = CFAbsoluteTimeGetCurrent() + wait;
    syslog(LOG_NOTICE, "leo-clock: weather: %s (status %d%s), next in %d s", why ? why : "new", status, renew_local ? ", local city" : "", (int)wait);
    if (renew_next) {
        CFRunLoopTimerInvalidate(renew_next);
        CFRelease(renew_next);
        renew_next = 0;
    }
    if (why && (renew_next = CFRunLoopTimerCreate(0, renew_due + 0.5, 0, 0, 0, renew_timer, 0)))
        CFRunLoopAddTimer(CFRunLoopGetMain(), renew_next, kCFRunLoopDefaultMode);
}

static void renewed(CFRunLoopTimerRef t, void *info)
{
    id when;
    const char *why = 0;
    int status;

    (void)t, (void)info;
    when = SEND(id)(renewing, S("updateTime"));
    if (!when || CFGetTypeID(when) != CFDateGetTypeID() || CFDateGetAbsoluteTime((CFDateRef)when) < renew_tried - 1)
        why = "no answer in 55 s";
    if (YES_(SEND(int)(renewing, S("_isUpdating"))) && ++renew_looks < 11) {     /* leo-weather gives up after 50 s */
        after(5, renewed);
        return;
    }
    status = SEND(int)(renewing, S("lastUpdateStatus"));
    if (why && !YES_(SEND(int)(renewing, S("_isUpdating"))))
        why = "refused or empty answer";
    look_sky();
    /* only while Weather still shows this city. By its number: the name in the answer may be in another language */
    if (!why && (!sky.id || !CFEqual(sky.id, renew_id) || sky.local != renew_local || sky.index != renew_index))
        why = "another city was chosen meanwhile";
    if (!why) {
        if (renew_local)
            SEND(void, id)(weather_prefs(), S("saveToDiskWithLocalWeatherCity:"), renewing);
        else
            SEND(void, id, int)(weather_prefs(), S("saveToDiskWithCity:forActiveIndex:"), renewing, renew_index);
        (void)CFPreferencesAppSynchronize(WEATHER);
        look_sky();
        if (!sky.known || fabs(sky.when - CFDateGetAbsoluteTime((CFDateRef)when)) > 2)
            why = "answer came but was not saved";
    }
    SEND(void)(renewing, S("release"));
    renewing = 0;
    renew_ended(why, status);
    if (clock_view)
        show_sky();
}

static void renew(void)
{
    double now = CFAbsoluteTimeGetCurrent();
    int up;

    if (renewing || !sky.city || sky.age + fabs(now - sky.read) < RENEW_AGE)
        return;
    /* the wait counts for the city that was asked, and not after the clock of the phone was set back */
    if ((renew_id && sky.id ? CFEqual(renew_id, sky.id) : renew_id == sky.id) && now < renew_due && renew_due - now <= RENEW_PAUSE)
        return;
    if (!net_up && fabs(now - net_looked) < 60)     /* the signal of the network comes earlier */
        return;
    if (dark())
        return;
    up = extras_wifi() != 0;
    if (!up) {
        if (net_up)
            syslog(LOG_NOTICE, "leo-clock: weather: not asked, no Wi-Fi");
        net_up = 0;
        net_looked = now;
        return;
    }
    net_up = 1;
    renew_tried = now;
    renew_local = sky.local;
    renew_index = sky.index;
    if (renew_id)
        CFRelease(renew_id);
    renew_id = sky.id ? (CFStringRef)CFRetain(sky.id) : 0;
    if (!renew_id) {
        renew_ended("the saved city has no number", 0);
        return;
    }
    if (!dlopen("/System/Library/PrivateFrameworks/Weather.framework/Weather", RTLD_LAZY) || !K("WeatherPreferences") || !types_are("City", "update", "v8@0:4") ||
        !types_are("City", "updateTime", "@8@0:4") || !types_are("City", "lastUpdateStatus", "i8@0:4") || !types_are("City", "_isUpdating", "c8@0:4") ||
        !types_are("City", "setIsLocalWeatherCity:", "v12@0:4c8") || !types_are("WeatherPreferences", "localWeatherCity", "@8@0:4") ||
        !types_are("WeatherPreferences", "saveToDiskWithLocalWeatherCity:", "v12@0:4@8") ||
        !types_are("WeatherPreferences", "loadSavedCityAtIndex:", "@12@0:4i8") || !types_are("WeatherPreferences", "saveToDiskWithCity:forActiveIndex:", "v16@0:4@8i12")) {
        renew_ended("Weather.framework is not the known one", 0);
        return;
    }
    renewing = renew_local ? SEND(id)(weather_prefs(), S("localWeatherCity")) : SEND(id, int)(weather_prefs(), S("loadSavedCityAtIndex:"), renew_index);
    if (!renewing) {
        renew_ended("the saved city cannot be read", 0);
        return;
    }
    (void)SEND(id)(renewing, S("retain"));
    if (renew_local)
        SEND(void, BOOL)(renewing, S("setIsLocalWeatherCity:"), 0);     /* asked by its number like the others: the answer is looked up by it */
    renew_looks = 0;
    SEND(void)(renewing, S("update"));
    after(5, renewed);
}

/* the status bar asks too (extras.c), also when the clock is off. One question at a time and one pause for both */
void weather_renew(void)
{
    bar_asked = CFAbsoluteTimeGetCurrent();
    if (renewing)
        return;
    look_sky();
    renew();
}

/* The network has changed. Up again: the waits after failed tries are over */
static int net_waits;
static void net_now(CFRunLoopTimerRef t, void *info)
{
    int was = net_up;

    (void)t, (void)info;
    net_waits = 0;
    net_up = extras_wifi() != 0;
    if (net_up && was != 1) {
        renew_due = 0;
        renew_failed = 0;
        renew_again();
    }
}
static void net_changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (!net_waits) {                   /* several signals in a row; the name service needs a moment too */
        net_waits = 1;
        after(3, net_now);
    }
}

/* woken: the page has just come into sight */
static void look(double old_enough, int woken)
{
    double now = CFAbsoluteTimeGetCurrent();

    show_time(1);
    if (fabs(now - sky_looked) > old_enough || ((woken || fabs(now - sky_stat) > 55) && sky_file_new()))
        show_sky();
    renew();                            /* returns at once while the weather is young or a wait runs */
}

static void tick(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    if (seen())
        look(600, 0);
    else
        stop_beat();                    /* the signals below start it again */
}

static void wake(void)
{
    double want = seconds ? 1 : 60;

    if (!seen()) {
        stop_beat();
        return;
    }
    look(60, 1);
    if (beat && want == every)
        return;
    stop_beat();
    every = want;
    beat = CFRunLoopTimerCreate(0, (floor(CFAbsoluteTimeGetCurrent() / want) + 1) * want + 0.02, want, 0, 0, tick, 0);
    if (beat)
        CFRunLoopAddTimer(CFRunLoopGetMain(), beat, kCFRunLoopDefaultMode);
}
static int wake_waits;
static void wake_now(CFRunLoopTimerRef t, void *info) { (void)t, (void)info; wake_waits = 0; wake(); }
/* Weather saves while it is being left: one more look */
static int late_waits;
static void late_now(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    late_waits = 0;
    if (clock_view)
        wake();
}
/* default mode: not before the pages stand still */
static void wake_soon(void)
{
    if (!wake_waits) {
        wake_waits = 1;
        after(0.05, wake_now);
    }
}

/* ---- the page ---- */
static int inside;              /* Apple asks for the most icons of a page on behalf of ours */

#define APPLE(i, r, ...) ((r (*)(id, SEL, ##__VA_ARGS__))need[i].apple)
/* rows and inset together: the distance of two rows stays as it is (verticalIconPadding, rowAtPoint:). Only with the limit: more than eight icons = Apple's page */
#define OURS(self) ((self) == page_view && limited)

static unsigned rows(id self, SEL name)
{
    unsigned n = APPLE(ROWS, unsigned)(self, name);

    return OURS(self) && n > ROWS_TAKEN ? n - ROWS_TAKEN : n;
}
static float top_inset(id self, SEL name)
{
    float t = APPLE(TOP_INSET, float)(self, name);

    if (OURS(self)) {
        id was = page_view;
        SEL origin = S("originForIconAtX:Y:");

        page_view = 0;                  /* two rows of this page as Apple has it */
        t += STRET(Spot, unsigned, unsigned)(self, origin, 0, ROWS_TAKEN).y - STRET(Spot, unsigned, unsigned)(self, origin, 0, 0).y;
        page_view = was;
    }
    return t;
}
static unsigned last_slot(id self, SEL name, int type)
{
    unsigned n = APPLE(LAST_SLOT, unsigned, int)(self, name, type);

    return OURS(self) && n >= PLACES ? PLACES - 1 : n;
}
static unsigned most(id self, SEL name)
{
    unsigned n = APPLE(MOST, unsigned)(self, name);

    return inside && n > PLACES ? PLACES : n;
}
#define FOR_OURS(call) do { int was = inside; inside = limited && self == limited; call; inside = was; } while (0)
static unsigned free_slot(id self, SEL name, int type)
{
    unsigned r;

    FOR_OURS(r = APPLE(FREE_SLOT, unsigned, int)(self, name, type));
    return r;
}
static int add(id self, SEL name, id icon, int dirty)
{
    int r;

    FOR_OURS(r = APPLE(ADD, int, id, int)(self, name, icon, dirty));
    return r;
}
static id place_icon(id self, SEL name, id icon, unsigned *at)
{
    id r;

    FOR_OURS(r = APPLE(PLACE, id, id, unsigned *)(self, name, icon, at));
    return r;
}
static id insert(id self, SEL name, id icon, unsigned *at)
{
    id r;

    FOR_OURS(r = APPLE(INSERT, id, id, unsigned *)(self, name, icon, at));
    return r;
}
static void settle_soon(double wait);
/* saved pages are read (iTunes, i4Tools, a reset): never with our limit. Afterwards we make room again */
static int reset(id self, SEL name, id from, id model, id added)
{
    int was = inside, r;

    inside = 0;
    if (self == limited)
        limited = 0;
    r = APPLE(RESET, int, id, id, id)(self, name, from, model, added);
    inside = was;
    if (page_view)
        settle_soon(1);
    return r;
}
static void page_changed(id self, SEL name, int how)
{
    int before = NUM(PAGE_NOW, self);

    APPLE(INDEX, void, int)(self, name, how);
    if (clock_view && before != NUM(PAGE_NOW, self))
        wake_soon();
}
static int menu(id self, SEL name)
{
    if (showing()) {
        end_show();
        return 1;                       /* this press was for the weather */
    }
    return APPLE(MENU, int)(self, name);
}

static void hook(void)
{
    static const IMP ours[HOOKS] = { (IMP)top_inset, (IMP)rows, (IMP)last_slot, (IMP)most, (IMP)free_slot, (IMP)add, (IMP)place_icon, (IMP)insert, (IMP)reset, (IMP)page_changed, (IMP)menu };
    static int done;
    int i;

    if (done++)
        return;
    for (i = 0; i < HOOKS; i++) {
        need[i].apple = method_getImplementation(need[i].method);       /* never empty, not even for a moment */
        need[i].apple = method_setImplementation(need[i].method, ours[i]);
    }
}

static void relayout(id v)
{
    TO(DIRTY, v);
    TO(LAYOUT, v);
}

static void detach(void)
{
    id v = page_view;
    int i;

    stop_beat();
    drop_show();
    page_view = limited = 0;
    drop_clock();
    for (i = 0; v && i < 32 && list_at(i); i++)
        if (list_at(i) == v)
            relayout(v);
}

/* the clock in its page. TOP counts from the page, not from the glass: where the page stands is not known while it is out of sight or moving (28 Dec: 33 pixels too high) */
static void stand(void)
{
    make_clock();
    begin();
    place(clock_view, LEFT / 1.5f, TOP * 0.6f, WIDE / 1.5f, HIGH * 0.6f);
    SEND(void, id, int)(page_view, S("insertSubview:atIndex:"), clock_view, 0);
    commit();
}

static void attach(int page)
{
    id v = list_at(page), model = v ? GET(LIST_MODEL, v) : 0;

    if (page_view && page_view != v)
        detach();
    if (!model || SEND(unsigned)(model, need[COUNT_].name) > PLACES) {  /* rather no clock than icons on top of it */
        detach();
        return;
    }
    page_view = v;
    limited = model;
    begin();
    stand();
    relayout(v);
    commit();
    show_time(0);
    show_sky();
    wake_soon();
}

/* ---- making room ---- */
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
static CFMutableArrayRef sub(CFMutableArrayRef all, CFIndex i) { return (CFMutableArrayRef)CFArrayGetValueAtIndex(all, i); }

/* fresh from SpringBoard. all[0] is the dock, all[1] the first page */
static CFMutableArrayRef pages_now(CFIndex *count)
{
    id root = GET(ROOT, GET(MODEL, SHARED(ICONS)));
    CFDictionaryRef state = root ? (CFDictionaryRef)GET(STATE, root) : 0;
    CFTypeRef dock = state && CFGetTypeID(state) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(state, CFSTR("buttonBar")) : 0;
    CFTypeRef lists = dock ? CFDictionaryGetValue(state, CFSTR("iconLists")) : 0;
    CFMutableArrayRef all;
    CFIndex i;

    *count = 0;
    if (!lists || CFGetTypeID(dock) != CFArrayGetTypeID() || CFGetTypeID(lists) != CFArrayGetTypeID() || !CFArrayGetCount((CFArrayRef)lists))
        return 0;
    all = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    for (i = -1; i < CFArrayGetCount((CFArrayRef)lists); i++) {
        CFTypeRef l = i < 0 ? dock : CFArrayGetValueAtIndex((CFArrayRef)lists, i);
        CFMutableArrayRef m;

        if (CFGetTypeID(l) != CFArrayGetTypeID()) {
            CFRelease(all);
            return 0;
        }
        m = CFArrayCreateMutableCopy(0, 0, (CFArrayRef)l);
        *count += CFArrayGetCount(m);
        CFArrayAppendValue(all, m);
        CFRelease(m);
    }
    return all;
}

/* the ones that had to go, back to their places on page p: those that are still on the page behind it, where they were put. 1 = something moved */
static int bring_back(CFMutableArrayRef all, CFIndex p, CFArrayRef moved)
{
    CFMutableArrayRef home, from;
    CFIndex k, m;
    int done = 0;

    if (p + 1 >= CFArrayGetCount(all))
        return 0;
    home = sub(all, p);
    from = sub(all, p + 1);
    for (m = 0; m < CFArrayGetCount(moved) && CFArrayGetCount(home) < ALL_PLACES; m++) {
        CFTypeRef one = CFArrayGetValueAtIndex(moved, m), at, cell;
        int place_ = PLACES;

        if (CFGetTypeID(one) != CFArrayGetTypeID() || CFArrayGetCount((CFArrayRef)one) != 2)
            continue;
        at = CFArrayGetValueAtIndex((CFArrayRef)one, 1);
        one = CFArrayGetValueAtIndex((CFArrayRef)one, 0);
        if (CFGetTypeID(at) == CFNumberGetTypeID())
            (void)CFNumberGetValue((CFNumberRef)at, kCFNumberIntType, &place_);
        for (k = 0; k < CFArrayGetCount(from) && !is_same(CFArrayGetValueAtIndex(from, k), one); k++)
            ;
        if (k == CFArrayGetCount(from))
            continue;
        cell = CFRetain(CFArrayGetValueAtIndex(from, k));
        CFArrayRemoveValueAtIndex(from, k);
        CFArrayInsertValueAtIndex(home, place_ >= 0 && place_ < CFArrayGetCount(home) ? place_ : CFArrayGetCount(home), cell);
        CFRelease(cell);
        done = 1;
    }
    return done;
}

/* page p keeps its first eight. 0 = nothing to do, 1 = moved, -1 = no page left for them */
static int make_room(CFMutableArrayRef all, CFIndex p, CFMutableArrayRef moved)
{
    CFMutableArrayRef l = sub(all, p), to;
    CFIndex over = CFArrayGetCount(l) - PLACES, n = CFArrayGetCount(all);
    int place_ = PLACES;

    if (over <= 0)
        return 0;
    if (p + 1 < n && CFArrayGetCount(sub(all, p + 1)) + over <= ALL_PLACES)
        to = sub(all, p + 1);
    else if (n - 1 < NUM(MOST_LISTS, (id)need[MOST_LISTS].owner)) {
        to = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
        CFArrayInsertValueAtIndex(all, p + 1, to);
        CFRelease(to);
    } else
        return -1;
    for (; CFArrayGetCount(l) > PLACES; place_++) {
        CFTypeRef pair[2];
        CFArrayRef a;

        pair[0] = CFArrayGetValueAtIndex(l, PLACES);
        pair[1] = CFNumberCreate(0, kCFNumberIntType, &place_);
        a = CFArrayCreate(0, pair, 2, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(to, pair[0]);
        CFArrayAppendValue(moved, a);
        CFRelease(a);
        CFRelease(pair[1]);
        CFArrayRemoveValueAtIndex(l, PLACES);
    }
    return 1;
}

static void keep(int page, CFArrayRef moved)            /* page < 0: the clock stands nowhere */
{
    if (page >= 0)
        set_whole(CFSTR("Page"), OWN_DOMAIN, page);
    else
        CFPreferencesSetAppValue(CFSTR("Page"), 0, OWN_DOMAIN);
    CFPreferencesSetAppValue(CFSTR("Moved"), page < 0 ? 0 : moved, OWN_DOMAIN);
    (void)CFPreferencesAppSynchronize(OWN_DOMAIN);
}

/* everything as the switch and the page number say. All moves in one step, and only if every icon is still there afterwards */
static void settle(void)
{
    CFIndex before, left = 0, i;
    CFMutableArrayRef all = pages_now(&before), moved;
    CFTypeRef old = pref(CFSTR("Moved"), OWN_DOMAIN, CFArrayGetTypeID());
    int stands = standing(), page = on ? wanted_page : -1, moves = 0, room = 0;

    if (!all) {
        if (old)
            CFRelease(old);
        return;
    }
    if (page >= CFArrayGetCount(all) - 1)
        page = (int)CFArrayGetCount(all) - 2;
    moved = old && stands == page ? CFArrayCreateMutableCopy(0, 0, (CFArrayRef)old) : CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    if (old && stands >= 0 && stands != page && bring_back(all, stands + 1, (CFArrayRef)old)) {
        moves = 1;
        if (!CFArrayGetCount(sub(all, stands + 2))) {                   /* the page that was made for them */
            CFArrayRemoveValueAtIndex(all, stands + 2);
            if (page > stands + 1)
                page--;
            else if (page == stands + 1 && page >= CFArrayGetCount(all) - 1)
                page--;
        }
    }
    if (page >= 0 && (room = make_room(all, page + 1, moved)) > 0)
        moves = 1;
    if (room < 0)
        page = -1;
    for (i = 0; i < CFArrayGetCount(all); i++)
        left += CFArrayGetCount(sub(all, i));
    if (before == left) {
        if (page != stands || moves)
            keep(page, moved);          /* before the move: if SpringBoard stops in between, the old places are known */
        if (page < 0 || moves)
            detach();                   /* the limit is off before anything is read */
        if (moves)
            (void)SEND(int, CFArrayRef)(SHARED(ICONS), need[IMPORT].name, all);
        if (page >= 0) {
            attach(page);
            if (page != wanted_page) {  /* a page went or the number was too high: the settings say where it stands, else the next look would move it again */
                wanted_page = page;
                set_whole(CFSTR(X_CLOCK_PAGE), HD2_DOMAIN, page);
                (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
            }
        }
        (void)notify_set_state(ready_token, room < 0 ? 2 : 1);
    }
    CFRelease(moved);
    CFRelease(all);
    if (old)
        CFRelease(old);
}

/* the page with the clock has another number now, because one before it is gone or new: the settings and we follow it */
static void follow_page(void)
{
    int i, stands = standing();

    for (i = 0; page_view && i < 32 && list_at(i); i++)
        if (list_at(i) == page_view && i != stands) {
            set_whole(CFSTR("Page"), OWN_DOMAIN, i);
            (void)CFPreferencesAppSynchronize(OWN_DOMAIN);
            if (wanted_page == stands) {
                wanted_page = i;
                set_whole(CFSTR(X_CLOCK_PAGE), HD2_DOMAIN, i);
                (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
            }
            return;
        }
}

static int settle_waits;
static void settle_now(CFRunLoopTimerRef t, void *info)
{
    id icons = SHARED(ICONS);

    (void)t, (void)info;
    if (!icons || !list_at(0) || YES_(NUM(EDITING, icons)) || YES_(NUM(FOLDER_OPEN, icons)) || YES_(NUM(SCROLLING, icons))) {
        after(2, settle_now);
        return;
    }
    settle_waits = 0;
    follow_page();
    settle();
}
static void settle_soon(double wait)
{
    if (!settle_waits) {
        settle_waits = 1;
        after(wait, settle_now);
    }
}

/* ---- start ---- */
static void signal_(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)n, (void)obj, (void)info;
    if (o == (void *)&show)             /* locked, or something else comes in front */
        drop_show();
    if ((o == (void *)&show || o == (void *)&on) && clock_view && !late_waits) {
        late_waits = 1;
        after(3, late_now);
    }
    if (o == (void *)&limited)          /* icons loaded again */
        settle_soon(1);
    if (clock_view)
        wake_soon();
}

static void listen(const char *symbol, const char *name, void *o)
{
    CFStringRef *s = symbol ? (CFStringRef *)dlsym(RTLD_DEFAULT, symbol) : 0;
    CFStringRef n = s ? *s : name ? CFStringCreateWithCString(0, name, kCFStringEncodingASCII) : 0;

    if (n)
        CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), o, signal_, n, 0, CFNotificationSuspensionBehaviorDeliverImmediately);
}

static void switch_on(void)
{
    static int done;

    if (done++)
        return;
    hook();
    listen("SBHomescreenIconsDidAppearNotification", 0, &on);
    listen("SBDeviceLockStateChangedNotification", 0, &show);
    listen(0, "SBAwayViewActivatedNotification", &show);
    listen(0, "SBFrontmostDisplayChangedNotification", &show);
    listen(0, "SBIconModelDidReloadIconsNotification", &limited);
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    int was = on;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    read_choices();
    if (!on && !was && standing() < 0)
        return;
    switch_on();
    if (clock_view && on) {             /* what needs no other page is seen at once */
        if (page_view && three != wants_three()) {      /* the other number of cards */
            drop_clock();
            stand();
        }
        show_time(0);
        show_sky();
        stop_beat();
        wake_soon();
    }
    settle_soon(1);                     /* extras.c fills its dock first */
}

static void first(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    if (!list_at(0)) {
        after(1, first);
        return;
    }
    if (on && standing() == wanted_page)
        attach(wanted_page);            /* as it was before the restart: nothing to move. With more than eight icons it does nothing */
    settle_soon(8);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++)
        return;
    if (!notify_register_check(CLOCK_READY, &ready_token))
        (void)notify_set_state(ready_token, 1);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &beat, changed, CFSTR(CLOCK_CHANGED), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &net_up, net_changed, CFSTR("com.apple.system.config.network_change"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    if (on || standing() >= 0) {        /* or it was switched off while this library did not run */
        switch_on();
        after(0.1, first);
    }
}

__attribute__((constructor)) static void start(void)
{
    int i;

    if (extras_held())
        return;
    for (i = 0; i < COUNT; i++) {
        const char *types;

        need[i].owner = (Class)objc_getClass(need[i].cls);
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !need[i].owner ? 0 : need[i].kind == '+' ? class_getClassMethod(need[i].owner, need[i].name) : class_getInstanceMethod(need[i].owner, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        if (!types || strcmp(types, need[i].types))
            return;
    }
    if (!open_pack())
        return;                         /* no pictures: the settings do not show the switch */
    ready = 1;
    read_choices();
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &ready, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
