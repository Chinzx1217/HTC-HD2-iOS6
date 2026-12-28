/* Swiping the pages of the home screen: a measurement, and one change to be judged by it. Linked into leo-search.dylib, not in 2E39261C.
 *
 * What SpringBoard does in the middle of a swipe: each column that comes in gets icon views from the pool (showIconImagesFromColumn:...), and
 * each view its label. The picture of a label is thrown away as soon as no view shows it (SBCountedMap), so the names of a page are drawn
 * again, letters and shadow, on every visit. The change: a label that was drawn once stays, KEEP at most, all freed on a memory warning.
 * Nothing is drawn earlier or otherwise, nothing happens at the start.
 *
 * Domain org.htcleo.hd2settings, read when SpringBoard starts, both not there = 0, then no method is changed:
 *   SwipeLabels 1  the change, no measuring
 *   SwipeTest   1  measuring; TURN swipes without the change, TURN with it, and so on. One line for each swipe in LOG, written at rest
 * Main thread only. */
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_time.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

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
#define KEEP 200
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
static int swipes;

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
        keep = swipes / TURN & 1;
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
    now.last = mach_absolute_time();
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
    double whole = ms(mach_absolute_time() - now.begun);

    ((void (*)(id, SEL))need[REST].imp)(self, name);
    if (now.on) {
        FILE *f = fopen(LOG, "a");

        now.on = 0;
        swipes++;
        if (f) {
            if (!fseek(f, 0, SEEK_END) && ftell(f) < LOG_MOST)
                (void)fprintf(f, "swipe %d labels-kept %d total %.0f ms, glide steps %d longest gap %.0f ms over-%d %d, columns %d %.1f ms, "
                    "labels drawn %d %.1f ms, in store %d\n", swipes, keep, whole, now.steps, ms(now.longest), SLOW_MS, now.slow,
                    now.columns_calls, ms(now.columns), now.labels, ms(now.drawing), kept_count);
            (void)fclose(f);
        }
    }
}

/* ---- start ---- */
static int asked(CFStringRef key)
{
    Boolean there = 0;
    CFIndex n = CFPreferencesGetAppIntegerValue(key, HD2_DOMAIN, &there);

    return there && n == 1;
}

__attribute__((constructor)) static void start(void)
{
    static const IMP ours[COUNT] = { (IMP)check_in, (IMP)draw, (IMP)columns, (IMP)finger, (IMP)glide, (IMP)step, (IMP)rest };
    int test = asked(CFSTR("SwipeTest")), i, last = test ? COUNT : BACK + 1;
    mach_timebase_info_data_t base;

    if (!test && !asked(CFSTR("SwipeLabels")))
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
    keep = !test;
    for (i = 0; i < last; i++)
        method_setImplementation(need[i].method, ours[i]);
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &keep, memory, CFSTR("UIApplicationDidReceiveMemoryWarningNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
