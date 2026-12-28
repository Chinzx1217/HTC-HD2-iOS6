/* The line of the song that plays, on the lock screen (Settings > HTC HD2 > Extras, LockLyrics, off by default). In leo-search.dylib.
 *
 * One to three lines at one time (words, how they are spoken, translation). Place, one for the whole song:
 *   songs that never have more than one line: the free 24 points between the upper edge of Apple's bottom bar and the slider;
 *   others: above the bar, growing upwards over the wallpaper, on a soft dark ground. With a list of messages there: the first line, in the bar.
 * All of it is a part of the bar: it goes away and comes back with it, and for the passcode and unlocking it fades. Touches go through.
 * Size: lyrfit.h, one for the song and the number of lines. Too long: a little smaller, else two rows, else (in the bar, or no place to
 *   break) it moves slowly to the left, by the GPU, and is at its end before the next line comes. In the dark nothing moves.
 * Song: title and artist from SpringBoard's own now playing values, so for every player that sends them. No player tells the path; the .lrc
 * files beside the songs are looked through for the one of that title. Song without a .lrc = nothing is shown. Parser: work\lyrics\lrc.c.
 * Work: nothing at the start of the phone. Only while the lock screen is there and lit and a song plays: one timer, for the next line. Files
 * are read once for each song, on a queue beside the main thread, when the song begins: the line is there when the screen gets light.
 * Off = no method replaced, nobody listens but for the page. Main thread, except find_words() and what it calls. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFStringEncodingExt.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../../../lyrics/lrc.h"
#include "../../../lyrics/lyrfit.h"
#include "extras_choice.h"
#include "nowplaying.h"

extern int extras_held(void);                   /* extras.c: this start runs without extras, SpringBoard crashed */

enum { DIM, MOVED, DARK, BAR, WINDOW, MEDIA, INFO, PLAYING, SLIDE, CODE, CODE2, LIST, NO_LIST, IN_CODE, MESSAGES, ITEMS, ASLEEP, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '-', "SBAwayView", "setDimmed:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBAwayView", "didMoveToWindow", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayView", "dimmed", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBSlidingAlertDisplay", "lockBar", "@8@0:4", 0, 0, 0, 0 },
    { '-', "UIView", "window", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBMediaController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "_nowPlayingInfo", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBMediaController", "isPlaying", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBSlidingAlertDisplay", "slideBottomBarToVisible:", "{CGAffineTransform=ffffff}12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBAwayView", "setShowingDeviceLock:duration:completion:", "v20@0:4c8f12@?16", 0, 0, 0, 0 },
    { '-', "SBAwayView", "animateToShowingDeviceLock:duration:", "v16@0:4c8f12", 0, 0, 0, 0 },
    { '-', "SBAwayView", "showBulletinView", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayView", "hideBulletinView", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBSlidingAlertDisplay", "isShowingDeviceLock", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayView", "bulletinController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayBulletinListController", "listItems", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBAwayBulletinListController", "isHibernating", "c8@0:4", 0, 0, 0, 0 },
};
#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define GET(i, o) ((id (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define IS(i, o) ((((int (*)(id, SEL))objc_msgSend)((o), need[i].name) & 0xff) != 0)
#define SAY(o, s) ((id (*)(id, SEL))objc_msgSend)((id)(o), sel_registerName(s))
#define SAY_ID(o, s, a) ((void (*)(id, SEL, id))objc_msgSend)((id)(o), sel_registerName(s), (id)(a))
#define SAY_INT(o, s, a) ((void (*)(id, SEL, int))objc_msgSend)((id)(o), sel_registerName(s), (a))
#define SAY_FLOAT(o, s, a) ((void (*)(id, SEL, float))objc_msgSend)((id)(o), sel_registerName(s), (a))
typedef struct { float w, h; } Wide;
typedef struct { float x, y, w, h; } Box;

enum { FILE_MAX = 1 << 20, MOST = 2000, EARLY = 250 };          /* EARLY ms before its time, as in the player */
/* In points. The block is as wide as the screen, UP above the edge of the bar and DOWN below it. FOOT: from the lowest line to the bar.
 * SOFT: the dark ground begins that far above the first line, less 4 */
enum { WIDTH = 320, LEFT = 12, WIDE = 296, UP = 152, DOWN = 24, FOOT = 8, HEAD = 8, SOFT = 36, GAP = 3, ROWS = 2 * HD2_LYR_TOGETHER };

static int on, hooked;

/* ---- the files, on the queue only ---- */
typedef struct { char *lrc; long long size; long when; CFStringRef title, artist; } Song;       /* size and when of the sound file */
static Song *songs;
static int song_count;

typedef struct { signed char size[3][3], many; } Look;         /* of a song: size of each line of 1, 2, 3; many = 1: more than one line somewhere */
typedef struct { CFStringRef title, artist; int number, count; hd2_lyr_line *lines; Look look; } Job;

/* title and artist as both players read them */
static void names_of(const char *path, CFStringRef *title, CFStringRef *artist)
{
    static int (*open_url)(CFURLRef, signed char, uint32_t, void **), (*get)(void *, uint32_t, uint32_t *, void *), (*end)(void *);
    CFURLRef url;
    void *file = 0;

    if (!open_url) {
        void *l = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_LAZY);

        if (!l)
            return;
        *(void **)&get = dlsym(l, "AudioFileGetProperty");
        *(void **)&end = dlsym(l, "AudioFileClose");
        *(void **)&open_url = get && end ? dlsym(l, "AudioFileOpenURL") : 0;
        if (!open_url)
            return;
    }
    url = CFURLCreateFromFileSystemRepresentation(0, (const UInt8 *)path, (CFIndex)strlen(path), 0);
    if (url && !open_url(url, 1, 0, &file) && file) {
        CFDictionaryRef d = 0;
        uint32_t n = sizeof d;

        if (!get(file, 'info', &n, &d) && d) {
            CFTypeRef t = CFDictionaryGetValue(d, CFSTR("title")), a = CFDictionaryGetValue(d, CFSTR("artist"));

            if (t && CFGetTypeID(t) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)t))
                *title = (CFStringRef)CFRetain(t);
            if (a && CFGetTypeID(a) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)a))
                *artist = (CFStringRef)CFRetain(a);
            CFRelease(d);
        }
        (void)end(file);
    }
    if (url)
        CFRelease(url);
}

static void drop(Song *s)
{
    free(s->lrc);
    if (s->title)
        CFRelease(s->title);
    if (s->artist)
        CFRelease(s->artist);
}

/* one .lrc: what is known about its song stays, or the song is asked */
static void add(Song *to, int *n, const char *folder, const char *name, size_t stem)
{
    static const char *const kinds[] = { "mp3", "m4a", "aac", "wav", "caf", "aif", "aiff", "MP3", "M4A" };
    char path[1024];
    struct stat s;
    Song *t = to + *n;
    unsigned k;
    int i;

    for (k = 0; k < sizeof kinds / sizeof *kinds; k++) {
        if ((size_t)snprintf(path, sizeof path, "%s/%.*s.%s", folder, (int)stem, name, kinds[k]) >= sizeof path)
            return;
        if (!stat(path, &s) && S_ISREG(s.st_mode))
            break;
    }
    if (k == sizeof kinds / sizeof *kinds)
        return;
    memset(t, 0, sizeof *t);
    t->size = s.st_size;
    t->when = s.st_mtimespec.tv_sec;
    if (asprintf(&t->lrc, "%s/%s", folder, name) < 0) {
        t->lrc = 0;
        return;
    }
    for (i = 0; i < song_count; i++)
        if (songs[i].lrc && !strcmp(songs[i].lrc, t->lrc) && songs[i].size == t->size && songs[i].when == t->when) {
            free(t->lrc);
            *t = songs[i];                                      /* with its strings; the old entry is empty now */
            memset(songs + i, 0, sizeof *songs);
            (*n)++;
            return;
        }
    names_of(path, &t->title, &t->artist);
    if (!t->title)
        t->title = CFStringCreateWithBytes(0, (const UInt8 *)name, (CFIndex)stem, kCFStringEncodingUTF8, 0);
    if (t->title)
        (*n)++;
    else
        drop(t);
}

static void walk(Song *to, int *n, const char *folder, int deep)
{
    DIR *d = opendir(folder);
    struct dirent *e;
    char path[1024];
    struct stat s;

    while (d && *n < MOST && (e = readdir(d))) {
        size_t l = strlen(e->d_name);

        if (e->d_name[0] == '.')
            continue;
        if (l > 4 && !strcasecmp(e->d_name + l - 4, ".lrc"))
            add(to, n, folder, e->d_name, l - 4);
        else if (deep && !strchr(e->d_name, '.') && strcmp(e->d_name, "HD2App") &&      /* HD2App: links to the folder of the player */
                 (size_t)snprintf(path, sizeof path, "%s/%s", folder, e->d_name) < sizeof path && !lstat(path, &s) && S_ISDIR(s.st_mode))
            walk(to, n, path, deep - 1);
    }
    if (d)
        (void)closedir(d);
}

static int same(CFStringRef a, CFStringRef b)
{
    return CFStringCompare(a, b, kCFCompareCaseInsensitive | kCFCompareNonliteral) == kCFCompareEqualTo;
}

/* the same as decoded() of the player */
static CFStringRef decoded(const unsigned char *p, size_t n)
{
    static const CFStringEncoding how[] = { kCFStringEncodingUTF8, kCFStringEncodingUTF16LE, kCFStringEncodingUTF16BE, kCFStringEncodingGB_18030_2000,
        kCFStringEncodingBig5, kCFStringEncodingDOSJapanese };
    size_t skip = 0, cut;
    int kind = hd2_lyr_guess(p, n, &skip);

    p += skip;
    n -= skip;
    if (kind == HD2_LYR_UTF16LE || kind == HD2_LYR_UTF16BE)
        n &= ~(size_t)1;
    for (;;) {
        for (cut = 0; cut < 4 && n > cut; cut++) {              /* the last bytes may be half a letter */
            CFStringRef s = CFStringCreateWithBytes(0, p, (CFIndex)(n - cut), how[kind], 0);

            if (s)
                return s;
        }
        if (kind != HD2_LYR_BIG5 && kind != HD2_LYR_SJIS)
            return 0;
        kind = HD2_LYR_GB18030;
    }
}

static void read_words(const char *path, Job *j)
{
    int fd = open(path, O_RDONLY);
    struct stat s;
    unsigned char *p = 0;
    CFStringRef text = 0;

    if (fd >= 0 && !fstat(fd, &s) && S_ISREG(s.st_mode) && s.st_size > 0 && s.st_size <= FILE_MAX && (p = malloc((size_t)s.st_size)) &&
        read(fd, p, (size_t)s.st_size) == (ssize_t)s.st_size)
        text = decoded(p, (size_t)s.st_size);
    free(p);
    if (fd >= 0)
        (void)close(fd);
    if (text) {
        CFDataRef d = CFStringCreateExternalRepresentation(0, text, kCFStringEncodingUTF8, '?');

        if (d) {
            j->count = hd2_lyr_parse((const char *)CFDataGetBytePtr(d), (size_t)CFDataGetLength(d), &j->lines);
            CFRelease(d);
        }
        CFRelease(text);
    }
}

static id letters(float size) { return ((id (*)(id, SEL, float))objc_msgSend)((id)objc_getClass("UIFont"), sel_registerName("boldSystemFontOfSize:"), size); }

static float width(CFStringRef text, float size)
{
    return ((Wide (*)(id, SEL, id))(void *)objc_msgSend_stret)((id)text, sel_registerName("sizeWithFont:"), letters(size)).w;
}

/* the lines of one moment; the caller lets them go */
static int split(const char *s, CFStringRef *to)
{
    int n = 0;

    while (s && *s && n < HD2_LYR_TOGETHER) {
        size_t l = strcspn(s, "\n");
        CFStringRef t = l ? CFStringCreateWithBytes(0, (const UInt8 *)s, (CFIndex)l, kCFStringEncodingUTF8, 0) : 0;

        if (t)
            to[n++] = t;
        s += l + (s[l] == '\n');
    }
    return n;
}

/* the sizes for the whole song, still beside the main thread */
static void measure(Job *j)
{
    float *w = calloc((size_t)j->count * 9 + 1, sizeof *w);
    int have[3] = { 0, 0, 0 }, i, k, n;

    memcpy(j->look.size, LYR_START, sizeof j->look.size);
    for (i = 0; w && i < j->count; i++) {
        id pool = SAY(SAY(objc_getClass("NSAutoreleasePool"), "alloc"), "init");
        CFStringRef t[HD2_LYR_TOGETHER];

        n = split(j->lines[i].text, t);
        for (k = 0; k < n; k++) {
            w[((n - 1) * 3 + k) * j->count + have[n - 1]] = width(t[k], LYR_START[n - 1][k]);
            CFRelease(t[k]);
        }
        if (n)
            have[n - 1]++;
        (void)SAY(pool, "drain");
    }
    for (n = 0; w && n < 3; n++)
        for (k = 0; k <= n; k++)
            j->look.size[n][k] = (signed char)lyr_size(w + (n * 3 + k) * j->count, have[n], LYR_START[n][k], LYR_LEAST[n][k], WIDE);
    j->look.many = have[1] || have[2];
    free(w);
}

static void found(void *job);

static void find_words(void *job)
{
    Job *j = job;
    Song *now = malloc(MOST * sizeof *now), *smaller;
    int n = 0, i, hit = -1;

    if (now) {
        walk(now, &n, "/var/mobile/Media/Music", 1);
        walk(now, &n, "/var/mobile/Media/iTunes_Control/Music", 1);
        walk(now, &n, "/Applications/Music~iphone.app", 0);
        for (i = 0; i < song_count; i++)
            drop(songs + i);
        free(songs);
        smaller = realloc(now, (size_t)(n ? n : 1) * sizeof *now);
        songs = smaller ? smaller : now;
        song_count = n;
        for (i = 0; i < n; i++) {
            if (!same(songs[i].title, j->title))
                continue;
            if (songs[i].artist && j->artist && same(songs[i].artist, j->artist)) {
                hit = i;
                break;
            }
            if (hit < 0 && !(songs[i].artist && j->artist))     /* another song of that name is not taken, one without an artist is */
                hit = i;
        }
        if (hit >= 0)
            read_words(songs[hit].lrc, j);
        if (j->count)
            measure(j);
    }
    dispatch_async_f(dispatch_get_main_queue(), j, found);
}

/* ---- the line, main thread ---- */
static id view, block, box, ground, label[ROWS];        /* block: all of it, a part of the bar; box: the window the words move in; ground: the dark
                                                 * behind them. view: only while it is in a window and lit, not kept */
static CFStringRef title, artist, said;         /* the song, and what stands there */
static int how;                                 /* it stands there in this way: ABOVE, ONE, SHORT */
static Look song;
enum { ABOVE = 1, ONE = 2, SHORT = 4 };
static hd2_lyr_line *lines;
static int count, number;                       /* number: of the last search */
static CFRunLoopTimerRef next;

static void take_away(void)
{
    int i;

    if (block)
        (void)SAY(block, "removeFromSuperview");
    for (i = 0; i < ROWS; i++)
        if (label[i])
            (void)SAY(label[i], "release");
    if (ground)
        (void)SAY(ground, "release");
    if (box)
        (void)SAY(box, "release");
    if (block)
        (void)SAY(block, "release");
    memset(label, 0, sizeof label);
    block = box = ground = 0;
    if (said)
        CFRelease(said);
    said = 0;
}

/* over = points that do not fit, most_over = those of the longest line of this moment: all move together. time = seconds until the next
 * line, 0 = not known */
static void move(id line, float over, float most_over, double time)
{
    enum { REST = 1 };                          /* seconds before it starts; half of it at the end */
    double way = most_over / 30, most = time - 1.5 * REST - 0.2, all;
    float at[4] = { 0, 0, -over, -over }, when[4] = { 0, 0, 0, 1 };
    CFMutableArrayRef places = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks), times = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    id motion = ((id (*)(id, SEL, id))objc_msgSend)((id)objc_getClass("CAKeyframeAnimation"), sel_registerName("animationWithKeyPath:"), (id)CFSTR("transform.translation.x"));
    int i;

    if (time > 0 && way > most)
        way = most;
    if (way < most_over / 110)                       /* faster nobody can read: then the end is not seen */
        way = most_over / 110;
    all = way + 1.5 * REST;
    when[1] = (float)(REST / all);
    when[2] = (float)((REST + way) / all);
    for (i = 0; places && times && i < 4; i++) {
        CFNumberRef a = CFNumberCreate(0, kCFNumberFloatType, &at[i]), b = CFNumberCreate(0, kCFNumberFloatType, &when[i]);

        if (a)
            CFArrayAppendValue(places, a), CFRelease(a);
        if (b)
            CFArrayAppendValue(times, b), CFRelease(b);
    }
    if (motion && places && times && CFArrayGetCount(places) == 4 && CFArrayGetCount(times) == 4) {
        SAY_ID(motion, "setValues:", places);
        SAY_ID(motion, "setKeyTimes:", times);
        ((void (*)(id, SEL, double))objc_msgSend)(motion, sel_registerName("setDuration:"), all);
        SAY_ID(motion, "setFillMode:", CFSTR("forwards"));
        SAY_INT(motion, "setRemovedOnCompletion:", 0);
        ((void (*)(id, SEL, id, id))objc_msgSend)(SAY(line, "layer"), sel_registerName("addAnimation:forKey:"), motion, (id)CFSTR("move"));
    }
    if (places)
        CFRelease(places);
    if (times)
        CFRelease(times);
}

/* the dark ground: nothing at the top, 0.62 black after SOFT points, that to the bar */
static id dark(void)
{
    static id image;
    unsigned char *p = image ? 0 : calloc(SOFT + 2, 4);
    CGColorSpaceRef space = p ? CGColorSpaceCreateDeviceRGB() : 0;
    CGContextRef c = space ? CGBitmapContextCreate(p, 1, SOFT + 2, 8, 4, space, (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little) : 0;
    CGImageRef i;
    int y;

    for (y = 0; c && y < SOFT + 2; y++) {
        float t = y < SOFT ? (float)y / SOFT : 1;

        p[y * 4 + 3] = (unsigned char)(255 * 0.62f * t * t * (3 - 2 * t));      /* black: the colours stay 0 */
    }
    if (c && (i = CGBitmapContextCreateImage(c))) {
        id plain = ((id (*)(id, SEL, CGImageRef))objc_msgSend)((id)objc_getClass("UIImage"), sel_registerName("imageWithCGImage:"), i);

        image = SAY(((id (*)(id, SEL, int, int))objc_msgSend)(plain, sel_registerName("stretchableImageWithLeftCapWidth:topCapHeight:"), 0, SOFT), "retain");
        CGImageRelease(i);
    }
    if (c)
        CGContextRelease(c);
    if (space)
        CGColorSpaceRelease(space);
    free(p);
    return image;
}

static id made(const char *cls, Box at)
{
    id v = ((id (*)(id, SEL, Box))objc_msgSend)(SAY(objc_getClass(cls), "alloc"), sel_registerName("initWithFrame:"), at);

    SAY_INT(v, "setUserInteractionEnabled:", 0);
    SAY_ID(v, "setBackgroundColor:", SAY(objc_getClass("UIColor"), "clearColor"));
    return v;
}

static int make(id bar)
{
    id colour = (id)objc_getClass("UIColor");
    int i;

    block = made("UIView", (Box){ 0, -UP, WIDTH, UP + DOWN });
    ground = made("UIImageView", (Box){ 0, UP, WIDTH, 0 });
    box = made("UIView", (Box){ LEFT, 0, WIDE, UP + DOWN });
    if (!block || !ground || !box)
        return 0;
    SAY_INT(box, "setClipsToBounds:", 1);
    SAY_ID(ground, "setImage:", dark());
    SAY_ID(block, "addSubview:", ground);
    SAY_ID(block, "addSubview:", box);
    for (i = 0; i < ROWS; i++) {
        if (!(label[i] = made("UILabel", (Box){ 0, 0, WIDE, 0 })))
            return 0;
        SAY_ID(label[i], "setShadowColor:", ((id (*)(id, SEL, float, float))objc_msgSend)(colour, sel_registerName("colorWithWhite:alpha:"), 0, 0.6f));
        ((void (*)(id, SEL, Wide))objc_msgSend)(label[i], sel_registerName("setShadowOffset:"), (Wide){ 0, -1 });
        SAY_INT(label[i], "setTextAlignment:", 1);
        SAY_ID(box, "addSubview:", label[i]);
    }
    SAY_FLOAT(block, "setAlpha:", IS(IN_CODE, view) ? 0 : 1);
    SAY_ID(bar, "addSubview:", block);
    return 1;
}

typedef struct { CFStringRef text; float size, wide; int first, y, high; } Row;

static int high(float size) { return (int)(size * 1.2f + 0.999f); }

/* one line of the moment -> one row or two */
static int rows_of(CFStringRef t, float size, float least, Row *r)
{
    float w = width(t, size), s;
    CFIndex n = CFStringGetLength(t);
    UniChar *u;
    int at, blank = 0;

    r[0].text = (CFStringRef)CFRetain(t);
    r[0].size = size;
    r[0].wide = w;
    if (w <= WIDE)
        return 1;
    for (s = size - 1; s >= least; s--)
        if ((w = width(t, s)) <= WIDE) {
            r[0].size = s;
            r[0].wide = w;
            return 1;
        }
    if (how == ABOVE && n > 2 && n < 1000 && (u = malloc((size_t)n * sizeof *u))) {     /* two rows, at the size of the song */
        CFStringGetCharacters(t, CFRangeMake(0, n), u);
        if ((at = lyr_break(u, (int)n, &blank))) {
            CFStringRef a = CFStringCreateWithCharacters(0, u, at - blank), b = CFStringCreateWithCharacters(0, u + at, n - at);
            float wa = a ? width(a, size) : 0, wb = b ? width(b, size) : 0;

            if (a && b && wa <= WIDE && wb <= WIDE) {
                free(u);
                CFRelease(r[0].text);
                r[0].text = a;
                r[0].wide = wa;
                r[1].text = b;
                r[1].size = size;
                r[1].wide = wb;
                return 2;
            }
            if (a)
                CFRelease(a);
            if (b)
                CFRelease(b);
        }
        free(u);
    }
    r[0].size = least;
    r[0].wide = width(t, least);
    return 1;
}

/* text: UTF-8, the lines of one moment, or 0. in: ABOVE, ONE, SHORT */
static void put(const char *text, int in, double time)
{
    id bar = view ? GET(BAR, view) : 0, colour = (id)objc_getClass("UIColor");
    CFStringRef all, t[HD2_LYR_TOGETHER];
    Row row[ROWS];
    float over = 0;
    int i, n = 0, rows = 0, y = 0, top;

    if (block && SAY(block, "superview") != bar)                /* SpringBoard made another bar, or none */
        take_away();
    if (!bar || (!text && !said))
        return;
    all = text ? CFStringCreateWithCString(0, text, kCFStringEncodingUTF8) : 0;
    if (all && said && in == how && CFEqual(all, said)) {
        CFRelease(all);
        return;
    }
    if (!block) {
        if (!all || !make(bar)) {
            take_away();
            if (all)
                CFRelease(all);
            return;
        }
    } else {
        id fade = SAY(objc_getClass("CATransition"), "animation");              /* a fade, if nothing else is said */

        ((void (*)(id, SEL, double))objc_msgSend)(fade, sel_registerName("setDuration:"), 0.3);
        ((void (*)(id, SEL, id, id))objc_msgSend)(SAY(block, "layer"), sel_registerName("addAnimation:forKey:"), fade, (id)CFSTR("words"));
    }
    if (said)
        CFRelease(said);
    said = all;
    how = in;
    if (all)
        n = split(text, t);
    for (i = 0; i < n; i++) {
        int k, more = 0, number_of = in & ONE ? 1 : n;

        if (i < number_of)
            more = rows_of(t[i], song.size[number_of - 1][i], LYR_LEAST[number_of - 1][i], row + rows);
        for (k = 0; k < more; k++, rows++) {
            row[rows].first = !i;
            row[rows].y = y;
            row[rows].high = high(row[rows].size);
            y += row[rows].high;
            if (row[rows].wide - WIDE > over)
                over = row[rows].wide - WIDE;
        }
        y += more ? GAP : 0;
        CFRelease(t[i]);
    }
    top = UP - FOOT - (y - GAP);
    for (i = 0; i < ROWS; i++) {
        SAY_ID(SAY(label[i], "layer"), "removeAnimationForKey:", CFSTR("move"));
        if (i < rows) {
            float wide = row[i].wide > WIDE ? row[i].wide + 2 : WIDE;

            SAY_ID(label[i], "setFont:", letters(row[i].size));
            SAY_ID(label[i], "setTextColor:", ((id (*)(id, SEL, float, float))objc_msgSend)(colour, sel_registerName("colorWithWhite:alpha:"), 1, row[i].first ? 1 : 0.8f));
            /* in the bar: 21 points for every size, at its upper edge, so that there is air to the slider */
            ((void (*)(id, SEL, Box))objc_msgSend)(label[i], sel_registerName("setFrame:"),
                in & ABOVE ? (Box){ 0, (float)(top + row[i].y), wide, (float)row[i].high } : (Box){ 0, UP, wide, 21 });
        }
        SAY_ID(label[i], "setText:", i < rows ? row[i].text : 0);
        SAY_INT(label[i], "setHidden:", i >= rows);
        if (i < rows && row[i].wide > WIDE)
            move(label[i], row[i].wide + 2 - WIDE, over + 2, time);
        if (i < rows)
            CFRelease(row[i].text);
    }
    SAY_INT(ground, "setHidden:", !(rows && in & ABOVE));
    if (rows && in & ABOVE) {
        float from = (float)(top - HEAD - SOFT + 12);

        ((void (*)(id, SEL, Box))objc_msgSend)(ground, sel_registerName("setFrame:"), (Box){ 0, from, WIDTH, UP - from });
    }
}

static void no_timer(void)
{
    if (next) {
        CFRunLoopTimerInvalidate(next);
        CFRelease(next);
        next = 0;
    }
}

static void forget(void)
{
    hd2_lyr_free(lines, count);
    lines = 0;
    count = 0;
    memset(&song, 0, sizeof song);
    if (title)
        CFRelease(title);
    if (artist)
        CFRelease(artist);
    title = artist = 0;
    number++;                                   /* a search that still runs is for nobody */
}

static double value(CFDictionaryRef d, CFStringRef key, double otherwise)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);
    double n;

    return v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &n) ? n : otherwise;
}

static CFStringRef words_of(CFDictionaryRef d, CFStringRef key)
{
    CFTypeRef v = CFDictionaryGetValue(d, key);

    return v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)v) ? (CFStringRef)v : 0;
}

static int alike(CFStringRef a, CFStringRef b) { return a == b || (a && b && CFEqual(a, b)); }

static void again(CFRunLoopTimerRef t, void *o);

static id part(const char *name)                /* what stands in this place of the lock screen, 0 = nothing */
{
    Ivar v = class_getInstanceVariable(need[DIM].owner, name);
    const char *t = v ? ivar_getTypeEncoding(v) : 0;

    return t && *t == '@' ? object_getIvar(view, v) : 0;
}

/* where the words of this song may stand now */
static int place(void)
{
    id c = GET(MESSAGES, view), battery = part("_chargingView");

    if (!song.many || ((int (*)(id, SEL))objc_msgSend)(GET(BAR, view), sel_registerName("clipsToBounds")) & 0xff)
        return ONE;
    if (part("_alertSheet") || (c && class_getInstanceMethod(object_getClass(c), need[ITEMS].name) == need[ITEMS].method && !IS(ASLEEP, c) && SAY(GET(ITEMS, c), "count")))
        return ONE;
    return battery && ((float (*)(id, SEL))objc_msgSend)(battery, sel_registerName("alpha")) > 0 ? ABOVE | SHORT : ABOVE;       /* no second rows below the battery */
}

static void look(void)
{
    static dispatch_queue_t queue;
    id media = on ? GET(MEDIA, (id)need[MEDIA].owner) : 0;
    CFDictionaryRef d = media ? (CFDictionaryRef)leo_playing_info(media) : 0;
    CFStringRef t, a;
    const char *text = 0;
    CFTypeRef then;
    double rate, at, wait = 0;
    int i;

    no_timer();
    if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID() || !(t = words_of(d, CFSTR("title"))) || !IS(PLAYING, media)) {
        put(0, 0, 0);
        return;
    }
    a = words_of(d, CFSTR("artist"));
    if (!alike(t, title) || !alike(a, artist)) {
        Job *j = calloc(1, sizeof *j);

        forget();
        put(0, 0, 0);
        if (!queue && (queue = dispatch_queue_create("org.htcleo.locklyrics", 0)))
            dispatch_set_target_queue(queue, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0));
        if (!j || !queue) {
            free(j);
            return;
        }
        title = CFStringCreateCopy(0, t);
        artist = a ? CFStringCreateCopy(0, a) : 0;
        j->title = CFStringCreateCopy(0, t);
        j->artist = a ? CFStringCreateCopy(0, a) : 0;
        j->number = number;
        dispatch_async_f(queue, j, find_words);
        return;                                 /* found() looks again */
    }
    if (!count || !view)                        /* dark, or no lock screen: the words are ready, nothing is shown */
        return;
    rate = value(d, CFSTR("playbackRate"), 1);
    at = value(d, CFSTR("trackElapsedTime"), -1);
    then = CFDictionaryGetValue(d, CFSTR("timestamp"));
    if (at < 0 || !(rate > 0.05 && rate < 20) || !then || CFGetTypeID(then) != CFDateGetTypeID()) {
        put(0, 0, 0);                                 /* it does not say where it is */
        return;
    }
    at += (CFAbsoluteTimeGetCurrent() - CFDateGetAbsoluteTime((CFDateRef)then)) * rate;
    if (!(at >= 0 && at < 86400)) {
        put(0, 0, 0);
        return;
    }
    i = hd2_lyr_at(lines, count, (int)(at * 1000) + EARLY);
    if (i >= 0 && *lines[i].text)
        text = lines[i].text;
    if (i + 1 < count)
        wait = ((lines[i + 1].ms - EARLY) / 1000.0 - at) / rate;
    put(text, text ? place() : 0, wait);
    if (i + 1 < count) {
        next = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + (wait > 0.05 ? wait : 0.05), 0, 0, 0, again, 0);
        if (next)
            CFRunLoopAddTimer(CFRunLoopGetMain(), next, kCFRunLoopCommonModes);
    }
}

static void again(CFRunLoopTimerRef t, void *o)
{
    (void)t, (void)o;
    look();
}

static void found(void *job)
{
    Job *j = job;

    if (j->number == number && title) {
        lines = j->lines;
        count = j->count;
        song = j->look;
        look();
    } else
        hd2_lyr_free(j->lines, j->count);
    CFRelease(j->title);
    if (j->artist)
        CFRelease(j->artist);
    free(j);
}

/* ---- the lock screen comes, goes, gets dark ---- */
static void seen(id away)
{
    int lit = on && GET(WINDOW, away) && !IS(DARK, away);

    if (lit) {
        view = away;
        if (block)
            SAY_FLOAT(block, "setAlpha:", IS(IN_CODE, away) ? 0 : 1);
        look();
    } else if (view == away) {
        no_timer();
        put(0, 0, 0);
        view = 0;
    }
}

static void set_dimmed(id self, SEL name, int dim)
{
    ((void (*)(id, SEL, int))need[DIM].imp)(self, name, dim);
    seen(self);
}

static void moved(id self, SEL name)
{
    ((void (*)(id, SEL))need[MOVED].imp)(self, name);
    seen(self);
}

/* The bar leaves by its own height only, and the lines above it would still be seen. The part of the bar: with the caller's animation. */
static CGAffineTransform slide(id self, SEL name, int visible)
{
    CGAffineTransform t = ((CGAffineTransform (*)(id, SEL, int))need[SLIDE].imp)(self, name, visible);

    if (block && self == view)
        SAY_FLOAT(block, "setAlpha:", (visible & 0xff) && !IS(IN_CODE, self) ? 1 : 0);
    return t;
}

static void for_code(id self, int code)
{
    id views = (id)objc_getClass("UIView");

    if (!block || self != view)
        return;
    ((void (*)(id, SEL, id, void *))objc_msgSend)(views, sel_registerName("beginAnimations:context:"), 0, 0);
    ((void (*)(id, SEL, double))objc_msgSend)(views, sel_registerName("setAnimationDuration:"), 0.2);
    SAY_FLOAT(block, "setAlpha:", code & 0xff ? 0 : 1);
    (void)SAY(views, "commitAnimations");
}

static void code_lock(id self, SEL name, int code, float time, id done)
{
    for_code(self, code);
    ((void (*)(id, SEL, int, float, id))need[CODE].imp)(self, name, code, time, done);
}

static void code_lock2(id self, SEL name, int code, float time)
{
    for_code(self, code);
    ((void (*)(id, SEL, int, float))need[CODE2].imp)(self, name, code, time);
}

static void list(id self, SEL name)
{
    ((void (*)(id, SEL))need[LIST].imp)(self, name);
    if (self == view)
        look();
}

static void no_list(id self, SEL name)
{
    ((void (*)(id, SEL))need[NO_LIST].imp)(self, name);
    if (self == view)
        look();
}

static void playing(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (on)
        look();
}

/* ---- the switch ---- */
static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    CFTypeRef v;
    int now = 0;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    v = CFPreferencesCopyAppValue(CFSTR(X_LYRICS), HD2_DOMAIN);
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
        now = CFBooleanGetValue((CFBooleanRef)v);
    else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &now);
    if (v)
        CFRelease(v);
    on = now == 1;
    if (on && !hooked++) {
        static const struct { int which; IMP mine; } hooks[] = { { DIM, (IMP)set_dimmed }, { MOVED, (IMP)moved }, { SLIDE, (IMP)slide }, { CODE, (IMP)code_lock },
            { CODE2, (IMP)code_lock2 }, { LIST, (IMP)list }, { NO_LIST, (IMP)no_list } };
        unsigned i;

        for (i = 0; i < sizeof hooks / sizeof *hooks; i++)      /* the one before: Apple's, or that of another part of this library */
            need[hooks[i].which].imp = method_setImplementation(need[hooks[i].which].method, hooks[i].mine);
        CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &next, playing, CFSTR("SBMediaNowPlayingChangedNotification"), 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
    }
    if (!on) {
        no_timer();
        take_away();
        view = 0;
        forget();
    }
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    if (done++)
        return;
    changed(c, o, n, obj, info);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &on, changed, CFSTR(EXTRAS_CHANGED), 0,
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
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        if (!types || strcmp(types, need[i].types))
            return;
        need[i].imp = method_getImplementation(need[i].method);
    }
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &hooked, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
