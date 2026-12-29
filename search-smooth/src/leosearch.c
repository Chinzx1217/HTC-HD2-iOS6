/* leo-search: the search page (left of page 1) comes and goes without a stutter.
 *
 * Apple builds and removes the keyboard while the page is still gliding; on this
 * phone that is 100 to 330 ms of work in the middle of the movement. Here:
 *   to the search page    the keyboard is asked for when the page has come to rest
 *   back to the icons     the keyboard's window slides down at once (one layer, the
 *                         way SpringBoard itself moves it for the app switcher and
 *                         when an app opens from search); it is really put away,
 *                         by SpringBoard's own call, when the page has come to rest
 *
 * The kernel names this library in SpringBoard's DYLD_INSERT_LIBRARIES (leo_search,
 * bsd/kern/kern_exec.c) and leaves it out after a crash. Two methods are replaced,
 * only when every method in need[] exists with exactly these types.
 * Main thread only; a timer runs while something is waiting, never otherwise.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/runtime.h>
#include <string.h>
#include <unistd.h>

extern void songs_prepare(void);                        /* songsearch.c: the names of the songs, read beside the main thread */

typedef struct { float a, b, c, d, tx, ty; } Move;

enum { SHOW, PUT, SCROLLING, SHOWING, VISIBLE, CONTROLLER, VIEW, WINDOW, GET_MOVE, SET_MOVE, BEGIN, CURVE, FROM, LONG, COMMIT, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '-', "SBIconController", "_showSearchKeyboardIfNecessary:", "v12@0:4c8", 0, 0, 0, 0 },
    { '-', "SBSearchView", "setShowsKeyboard:animated:shouldDeferResponderStatus:completionBlock:", "v24@0:4c8c12c16@?20", 0, 0, 0, 0 },
    { '-', "SBIconController", "isScrolling", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "isShowingSearch", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBSearchView", "isKeyboardVisible", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "searchController", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBSearchController", "searchView", "@8@0:4", 0, 0, 0, 0 },
    { '+', "UITextEffectsWindow", "sharedTextEffectsWindow:", "@12@0:4c8", 0, 0, 0, 0 },
    { '-', "UITextEffectsWindow", "transform", "{CGAffineTransform=ffffff}8@0:4", 0, 0, 0, 0 },
    { '-', "UITextEffectsWindow", "setTransform:", "v32@0:4{CGAffineTransform=ffffff}8", 0, 0, 0, 0 },
    { '+', "UIView", "beginAnimations:context:", "v16@0:4@8^v12", 0, 0, 0, 0 },
    { '+', "UIView", "setAnimationCurve:", "v12@0:4i8", 0, 0, 0, 0 },
    { '+', "UIView", "setAnimationBeginsFromCurrentState:", "v12@0:4c8", 0, 0, 0, 0 },
    { '+', "UIView", "setAnimationDuration:", "v16@0:4d8", 0, 0, 0, 0 },
    { '+', "UIView", "commitAnimations", "v8@0:4", 0, 0, 0, 0 },
};

#define DOWN 260.0f             /* keyboard 216 points + the row of Chinese and Japanese candidates */
#define TICK 0.06               /* seconds between two looks while something waits */
#define SLIDE_TICKS 5           /* the slide takes 0.25 s */

static id controller;           /* SBIconController, lives as long as SpringBoard */
static int want_show, slid, ours, rest, hold;
static CFRunLoopTimerRef timer;

#define CALL(i, type, ...) ((type)need[i].imp)(__VA_ARGS__)
/* a BOOL is only its low byte, as Apple's own code reads it */
#define YES_(b) (((b) & 0xff) != 0)
#define FLAG(i, o) YES_(CALL(i, int (*)(id, SEL), o, need[i].name))
#define GET(i, o) CALL(i, id (*)(id, SEL), o, need[i].name)

static id window(void) { return CALL(WINDOW, id (*)(id, SEL, int), (id)need[WINDOW].owner, need[WINDOW].name, 0); }

static id view(void)
{
    id search = controller ? GET(CONTROLLER, controller) : 0;
    return search ? GET(VIEW, search) : 0;
}

static int in_place(id w)
{
    Move m = CALL(GET_MOVE, Move (*)(id, SEL), w, need[GET_MOVE].name);
    return m.a == 1 && m.b == 0 && m.c == 0 && m.d == 1 && m.tx == 0 && m.ty == 0;
}

static void move(id w, float y, int animated)
{
    id UIView = (id)need[BEGIN].owner;
    Move m = { 1, 0, 0, 1, 0, y };

    if (animated) {
        CALL(BEGIN, void (*)(id, SEL, id, void *), UIView, need[BEGIN].name, (id)0, (void *)0);
        CALL(LONG, void (*)(id, SEL, double), UIView, need[LONG].name, 0.25);
        CALL(CURVE, void (*)(id, SEL, int), UIView, need[CURVE].name, 0);        /* ease in and out */
        CALL(FROM, void (*)(id, SEL, int), UIView, need[FROM].name, 1);
    }
    CALL(SET_MOVE, void (*)(id, SEL, Move), w, need[SET_MOVE].name, m);
    if (animated)
        CALL(COMMIT, void (*)(id, SEL), UIView, need[COMMIT].name);
}

static void stop_timer(void)
{
    if (timer) {
        CFRunLoopTimerInvalidate(timer);
        CFRelease(timer);
    }
    timer = 0;
}

static void look(CFRunLoopTimerRef t, void *info)
{
    int showing;

    (void)t, (void)info;
    if (hold > 0)
        hold--;
    if (hold || FLAG(SCROLLING, controller)) {
        rest = 0;
        return;
    }
    if (++rest < 2)             /* the last picture of the movement goes out first */
        return;
    stop_timer();
    showing = FLAG(SHOWING, controller);
    if (slid) {
        id w = window(), v = view();

        slid = 0;
        if (showing) {
            move(w, 0, 1);
        } else {                /* SpringBoard's own order in cleanupKeyboardForScatterIfNecessary */
            move(w, 0, 0);
            ours++;
            if (v)
                CALL(PUT, void (*)(id, SEL, int, int, int, id), v, need[PUT].name, 0, 0, 0, (id)0);
            ours--;
        }
    } else if (want_show && showing) {
        want_show = 0;
        ours++;
        CALL(SHOW, void (*)(id, SEL, int), controller, need[SHOW].name, 1);
        ours--;
    }
    want_show = 0;
}

/* default mode only: while a finger is on the glass nothing is done */
static int start_timer(void)
{
    rest = 0;
    if (!timer) {
        timer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + TICK, TICK, 0, 0, look, 0);
        if (timer)
            CFRunLoopAddTimer(CFRunLoopGetMain(), timer, kCFRunLoopDefaultMode);
    }
    return timer != 0;
}

/* -[SBIconController _showSearchKeyboardIfNecessary:]: every wish that comes from scrolling */
static void show(id self, SEL name, int on)
{
    if (YES_(on))
        songs_prepare();
    if (!ours) {
        controller = self;
        if (YES_(on)) {
            if (slid) {         /* turned back before the page had left */
                slid = 0;
                move(window(), 0, 1);
                return;
            }
            if (start_timer()) {
                want_show = 1;
                return;
            }
        } else {
            id v = view(), w;

            want_show = 0;
            if (slid)
                return;
            if (v && FLAG(VISIBLE, v) && (w = window()) && in_place(w) && start_timer()) {
                slid = 1;
                hold = SLIDE_TICKS;
                move(w, DOWN, 1);
                return;
            }
        }
    }
    CALL(SHOW, void (*)(id, SEL, int), self, name, on);
}

/* -[SBSearchView setShowsKeyboard:...]: anybody else (lock, app, switcher, search button) gets Apple's behaviour at once */
static void put(id self, SEL name, int on, int animated, int defer, id block)
{
    if (YES_(on))
        songs_prepare();
    if (!ours) {
        want_show = 0;
        if (slid) {
            slid = 0;
            move(window(), 0, 0);
        }
    }
    CALL(PUT, void (*)(id, SEL, int, int, int, id), self, name, on, animated, defer, block);
}

static void say(const char *what, const char *which)
{
    char line[160] = "leo-search: ";

    strlcat(line, what, sizeof(line));
    strlcat(line, which, sizeof(line));
    strlcat(line, "\n", sizeof(line));
    (void)!write(2, line, strlen(line));
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    int i;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++)
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].owner = k;
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        need[i].imp = need[i].method ? method_getImplementation(need[i].method) : 0;
        if (!types || !need[i].imp || strcmp(types, need[i].types) ||
            (i <= PUT && class_getInstanceMethod(class_getSuperclass(k), need[i].name) == need[i].method)) {
            say("off, this SpringBoard differs: ", need[i].sel);
            return;
        }
    }
    method_setImplementation(need[SHOW].method, (IMP)show);
    method_setImplementation(need[PUT].method, (IMP)put);
    say("on", "");
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &timer, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
