/* Swiping the pages of the home screen: a measurement, and one change to be judged by it. Linked into leo-search.dylib, not in 2E39261C.
 *
 * What SpringBoard does in the middle of a swipe: each column that comes in gets icon views from the pool (showIconImagesFromColumn:...), and
 * each view its label. The picture of a label is thrown away as soon as no view shows it (SBCountedMap), so the names of a page are drawn
 * again, letters and shadow, on every visit. The change: a label that was drawn once stays, KEEP at most (about 80x20 points, 6 KB each at
 * the most), all freed on a memory warning. Above KEEP it goes as before.
 * The store finds a label by the class of its parameters, its text, its size and if it may be cut (isEqual: at 0x18ac28): a new name, a
 * dimmed icon or the dock is another label and is drawn. The badge is a view of its own, the wallpaper is not in the picture, and with a new
 * language SpringBoard starts again. Nothing is drawn earlier or otherwise, nothing happens at the start.
 *
 * Domain org.htcleo.hd2settings, read when SpringBoard starts:
 *   SwipeLabels 0  without the change; not there = 1
 *   SwipeTest   1  measuring, not there = 0; TURN swipes of each kind, see MODES. One line for each swipe in LOG, written at rest.
 * "pictures" are those the kernel showed while the pages glided (kern.leocheck), "steps" only what SpringBoard was told.
 * Main thread only. */
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include "leo_check.h"

extern int leo_square_list(id list, int on);    /* extras.c; 0 = not possible here */
extern int leo_square_all(int on);

enum { BACK, DRAW, COLUMNS, FINGER, GLIDE, STEP, REST, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '+', "SBIconLabelImage", "checkinLabelImage:", "v12@0:4@8", 0, 0, 0, 0 },
    { '+', "SBIconLabelImage", "_drawLabelImageForParameters:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconListView", "showIconImagesFromColumn:toColumn:totalColumns:visibleIconsJitter:", "v24@0:4i8i12i16c20", 0, 0, 0, 0 },
    { '-', "SBIconController", "scrollViewWillBeginDragging:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "scrollViewWillBeginDecelerating:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "scrollViewDidScroll:", "v12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "_scrollingDidFinish", "v8@0:4", 0, 0, 0, 0 },
};
#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define LOG "/var/mobile/Library/Logs/leo-swipe.txt"
#define LOG_MOST 65536
#define KEEP 96
#define TURN 8
#define SLOW_MS 50

/* ---- the change ---- */
static id kept[KEEP];
static int kept_count, keep;

static void check_in(id self, SEL name, id label)
{
    int i;

    if (keep && label) {
        for (i = 0; i < kept_count && kept[i] != label; i++)
            ;
        if (i == kept_count && kept_count < KEEP) {
            kept[kept_count++] = label;         /* this one return is left out: its count never gets to 0, so it stays alive */
            return;
        }
    }
    ((void (*)(id, SEL, id))need[BACK].imp)(self, name, label);
}

static void let_go(void)
{
    while (kept_count)
        ((void (*)(id, SEL, id))need[BACK].imp)((id)need[BACK].owner, need[BACK].name, kept[--kept_count]);
}

static void memory(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    let_go();
}

/* ---- the measurement ---- */
static double tick_ms;
static struct { uint64_t begun, last, longest, columns, drawing; int steps, slow, labels, columns_calls, gliding, on; } now;
static int swipes, square = 1;
/* 0 as it is by default, 1 icons not made square (Apple's shape), 2 labels drawn again as Apple does */
enum { AS_IS, NOT_SQUARE, LABELS_AGAIN, MODES };
static const char *const mode_name[MODES] = { "as-is", "icons-not-square", "labels-again" };
static int mode;
static uint64_t glide_begun;
static unsigned glide_pictures;

/* 0 = this kernel does not count for us */
static unsigned pictures(void)
{
    struct leo_check_state s;
    size_t bytes = sizeof s;

    if (sysctlbyname("kern.leocheck", &s, &bytes, 0, 0) || bytes != sizeof s || s.version != LEO_CHECK_VERSION || !(s.have >> LEO_CH_PICTURES & 1))
        return 0;
    return s.pictures;
}

static double ms(uint64_t t) { return (double)t * tick_ms; }

static id draw(id self, SEL name, id what)
{
    uint64_t t = mach_absolute_time();
    id r = ((id (*)(id, SEL, id))need[DRAW].imp)(self, name, what);

    if (now.on) {
        now.drawing += mach_absolute_time() - t;
        now.labels++;
    }
    return r;
}

static void columns(id self, SEL name, int from, int to, int total, int jitter)
{
    uint64_t t = mach_absolute_time();

    ((void (*)(id, SEL, int, int, int, int))need[COLUMNS].imp)(self, name, from, to, total, jitter);
    if (!square)
        (void)leo_square_list(self, 0);         /* the pool gives views of either shape */
    if (now.on) {
        now.columns += mach_absolute_time() - t;
        now.columns_calls++;
    }
}

static void finger(id self, SEL name, id scroller)
{
    if (!now.on) {
        memset(&now, 0, sizeof now);
        now.on = 1;
        now.begun = mach_absolute_time();
        glide_begun = 0;
        keep = mode != LABELS_AGAIN;
        if (!keep)
            let_go();
    }
    now.gliding = 0;
    ((void (*)(id, SEL, id))need[FINGER].imp)(self, name, scroller);
}

/* from here on the pages move by themselves: a gap between two steps is the phone's, not the finger's */
static void glide(id self, SEL name, id scroller)
{
    now.gliding = 1;
    now.last = glide_begun = mach_absolute_time();
    glide_pictures = pictures();
    ((void (*)(id, SEL, id))need[GLIDE].imp)(self, name, scroller);
}

static void step(id self, SEL name, id scroller)
{
    if (now.on && now.gliding) {
        uint64_t t = mach_absolute_time(), gap = t - now.last;

        now.last = t;
        now.steps++;
        if (gap > now.longest)
            now.longest = gap;
        if (ms(gap) > SLOW_MS)
            now.slow++;
    }
    ((void (*)(id, SEL, id))need[STEP].imp)(self, name, scroller);
}

static void rest(id self, SEL name)
{
    uint64_t end = mach_absolute_time();
    double whole = ms(end - now.begun), glided = glide_begun ? ms(end - glide_begun) : 0;
    unsigned shown = now.on && glide_begun && glide_pictures ? pictures() - glide_pictures : 0;

    ((void (*)(id, SEL))need[REST].imp)(self, name);
    if (now.on) {
        FILE *f = fopen(LOG, "a");

        now.on = 0;
        swipes++;
        if (f) {
            if (!fseek(f, 0, SEEK_END) && ftell(f) < LOG_MOST)
                (void)fprintf(f, "swipe %d %s total %.0f ms, glide %.0f ms pictures %u = %.1f a second, steps %d longest gap %.0f ms over-%d %d, columns %d %.1f ms, "
                    "labels drawn %d %.1f ms, in store %d\n", swipes, mode_name[mode], whole, glided, shown,
                    glided > 0 ? shown * 1000.0 / glided : 0, now.steps, ms(now.longest), SLOW_MS, now.slow,
                    now.columns_calls, ms(now.columns), now.labels, ms(now.drawing), kept_count);
            (void)fclose(f);
        }
        if (swipes % TURN == 0) {
            mode = (mode + 1) % MODES;
            square = 1;
            if (mode == NOT_SQUARE && leo_square_all(0))
                square = 0;
            else {
                (void)leo_square_all(1);
                if (mode == NOT_SQUARE)
                    mode = LABELS_AGAIN;        /* SquareIcons is off anyway */
            }
        }
    }
}

/* ---- start ---- */
static int asked(CFStringRef key, int otherwise)
{
    Boolean there = 0;
    CFIndex n = CFPreferencesGetAppIntegerValue(key, HD2_DOMAIN, &there);

    return there && (n == 0 || n == 1) ? (int)n : otherwise;
}

__attribute__((constructor)) static void start(void)
{
    static const IMP ours[COUNT] = { (IMP)check_in, (IMP)draw, (IMP)columns, (IMP)finger, (IMP)glide, (IMP)step, (IMP)rest };
    int test = asked(CFSTR("SwipeTest"), 0), i, last = test ? COUNT : BACK + 1;
    mach_timebase_info_data_t base;

    if (!test && !asked(CFSTR("SwipeLabels"), 1))
        return;
    for (i = 0; i < last; i++) {
        const char *types;

        need[i].owner = (Class)objc_getClass(need[i].cls);
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !need[i].owner ? 0 : need[i].kind == '+' ? class_getClassMethod(need[i].owner, need[i].name) :
            class_getInstanceMethod(need[i].owner, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        if (!types || strcmp(types, need[i].types))
            return;
        need[i].imp = method_getImplementation(need[i].method);
    }
    (void)mach_timebase_info(&base);
    tick_ms = (double)base.numer / base.denom / 1e6;
    keep = 1;
    for (i = 0; i < last; i++)
        method_setImplementation(need[i].method, ours[i]);
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &keep, memory, CFSTR("UIApplicationDidReceiveMemoryWarningNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
