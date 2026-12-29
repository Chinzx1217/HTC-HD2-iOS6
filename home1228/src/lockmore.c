/* The lock screen of SpringBoard, three things (owner, 28 Dec). In leo-search.dylib. Main thread only.
 *
 * 1. Music controls (double press of Home). Apple builds the whole panel - buttons, slider, volume view, three titles - inside the double press
 *    and throws it away at each closing: that is the stutter. Here the panel is kept at closing (its timer stopped, no notices, not in any
 *    window) and used again at the next opening; when the screen has gone dark while a song plays, it is built once in the dark.
 *    Always on; not after three quick crashes (extras_held()).
 * 2. LockSeconds: ":SS" behind the time of the lock screen clock. One timer, only while the clock is seen and the screen is lit.
 * 3. LockAnimation 1: the screen goes out as in AOSP up to 4.4 (ElectronBeam.java: its two halves, its curve, 0.4 s): one picture of the screen is pressed
 *    together to a line and gets white, the line runs together into a point and gets darker. One layer with SpringBoard's own screenshot, moved by the
 *    GPU. Left out: its red and blue edges (three planes). Taking the picture and the movement together are not longer than Apple's fade of 0.5 s, unless taking it
 *    needs more than 0.22 s: then from the next time on, until SpringBoard starts again, black closes from above and below instead, without a picture. Everything the lock does stays Apple's, only the fade of the light is replaced; any other call for the light ends the picture first.
 *    Apple's lock (Power, Windows key, idle timer) does not fade: each caller of -[SBAwayController dimScreen:] gives NO, and that is setBacklightFactor: 0 at once
 *    (45092). So that call, within a lock, is held back here until the picture is over; SpringBoard goes on in the meantime. The kernel darkens by itself after
 *    a short press of Power: kern.leofade gives it a limit in ms, and it is 0 again when SpringBoard ends.
 * 2 and 3 are off by default and then no method of theirs is replaced.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <math.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <notify.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <syslog.h>
#include "barsigns.h"
#include "extras_choice.h"

extern int extras_held(void);

typedef struct { float x, y, w, h; } Box;
typedef struct { float x, y; } Spot;
#define SEL_(s) sel_registerName(s)
#define CLASS_(s) ((id)objc_getClass(s))
#define SAY(o, s) ((id (*)(id, SEL))objc_msgSend)((id)(o), SEL_(s))
#define SAY_ID(o, s, a) ((id (*)(id, SEL, id))objc_msgSend)((id)(o), SEL_(s), (id)(a))
#define SAY_INT(o, s, a) ((void (*)(id, SEL, int))objc_msgSend)((id)(o), SEL_(s), (a))
#define SAY_FLOAT(o, s, a) ((void (*)(id, SEL, float))objc_msgSend)((id)(o), SEL_(s), (a))
#define IS(o, s) ((((int (*)(id, SEL))objc_msgSend)((id)(o), SEL_(s)) & 0xff) != 0)
#define HAS(c, s, t) has((c), (s), (t))

/* the method is there and takes what we give it */
static int has(const char *cls, const char *sel, const char *types)
{
    Class k = (Class)objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, SEL_(sel)) : 0;
    const char *t = m ? method_getTypeEncoding(m) : 0;

    return t && !strcmp(t, types);
}

static id text(const char *t) { return ((id (*)(id, SEL, const char *))objc_msgSend)(CLASS_("NSString"), SEL_("stringWithUTF8String:"), t); }

static Ivar slot(id o, const char *name) { return o ? class_getInstanceVariable(object_getClass(o), name) : 0; }
static id held(id o, const char *name) { Ivar v = slot(o, name); return v ? object_getIvar(o, v) : 0; }

static int choice(const char *key)
{
    CFStringRef k = CFStringCreateWithCString(0, key, kCFStringEncodingASCII);
    Boolean there = 0;
    CFIndex n = 0;

    if (k) {
        n = CFPreferencesGetAppIntegerValue(k, CFSTR("org.htcleo.hd2settings"), &there);
        CFRelease(k);
    }
    return there ? (int)n : 0;
}

static id clock_view;                                   /* the date view of the lock screen, not retained: cleared in its dealloc */
static int lit = 1;

/* ---- 1. the music panel ---- */
static IMP apple_down, apple_show, apple_end;
static id going;                                        /* a date view that is being freed: Apple's way for it */

static void rest(id panel)                              /* it does nothing while nobody sees it */
{
    SAY(panel, "stopTickTimer");
    SAY(panel, "_unregisterForNowPlayingNotifications");
}

static void our_down(id self, SEL _cmd)
{
    id panel = held(self, "_controlsView");

    if (!panel || self == going) {
        ((void (*)(id, SEL))apple_down)(self, _cmd);
        return;
    }
    SAY_INT(panel, "dismissMediaControlsOverlaysAnimated:", 0);
    rest(panel);
    SAY(panel, "removeFromSuperview");
}

static void our_show(id self, SEL _cmd, int on)
{
    id panel = held(self, "_controlsView");

    if ((on & 0xff) && panel && !SAY(panel, "superview")) {         /* a kept one: what it missed */
        static const char *const what[][2] = { { "_title", "setTitle:" }, { "_artist", "setArtist:" }, { "_album", "setAlbum:" } };
        int i;

        for (i = 0; i < 3; i++)
            if (slot(self, what[i][0]) && ((int (*)(id, SEL, SEL))objc_msgSend)(panel, SEL_("respondsToSelector:"), SEL_(what[i][1])) & 0xff)
                SAY_ID(panel, what[i][1], held(self, what[i][0]));
        SAY(panel, "_registerForNowPlayingNotifications");
        SAY(panel, "_updateInformation");
    }
    ((void (*)(id, SEL, int))apple_show)(self, _cmd, on);
}

static void stop_beat(void);
static void our_end(id self, SEL _cmd)
{
    going = self;
    if (self == clock_view) {
        stop_beat();
        clock_view = 0;
    }
    ((void (*)(id, SEL))apple_end)(self, _cmd);
    going = 0;
}

static id date_view(void)
{
    id away = SAY(CLASS_("SBAwayController"), "sharedAwayController"), view = away ? SAY(away, "awayView") : 0, date = 0;

    if (view && ((int (*)(id, SEL, SEL))objc_msgSend)(view, SEL_("respondsToSelector:"), SEL_("dateHeaderView")) & 0xff)
        date = SAY(view, "dateHeaderView");
    return date && ((int (*)(id, SEL, id))objc_msgSend)(date, SEL_("isKindOfClass:"), CLASS_("SBAwayDateView")) & 0xff ? date : 0;
}

static CFRunLoopTimerRef early;
static void build_early(CFRunLoopTimerRef t, void *info)
{
    id date, media;

    (void)t, (void)info;
    CFRelease(early);
    early = 0;
    if (!apple_down || !(date = date_view()) || !IS(SAY(SAY(CLASS_("SBAwayController"), "sharedAwayController"), "awayView"), "dimmed") || !slot(date, "_controlsView") || held(date, "_controlsView"))
        return;
    media = SAY(CLASS_("SBMediaController"), "sharedInstance");
    if (media && IS(media, "isPlaying")) {
        id panel = SAY(date, "controlsView");            /* the +1 it answers with belongs to the ivar, as in Apple's code */

        if (panel) {
            object_setIvar(date, slot(date, "_controlsView"), panel);
            rest(panel);
        }
    }
}

static void after(CFRunLoopTimerRef *t, double seconds, CFRunLoopTimerCallBack f)
{
    if (*t) {
        CFRunLoopTimerInvalidate(*t);
        CFRelease(*t);
    }
    *t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + seconds, 0, 0, 0, f, 0);
    if (*t)
        CFRunLoopAddTimer(CFRunLoopGetMain(), *t, kCFRunLoopCommonModes);
}

/* ---- 2. the seconds ---- */
static IMP apple_update;
static int seconds;
static CFRunLoopTimerRef beat;

static void stop_beat(void)
{
    if (beat) {
        CFRunLoopTimerInvalidate(beat);
        CFRelease(beat);
        beat = 0;
    }
}

/* Apple's text with ":SS" behind its last digit; one that already has seconds gets new ones */
static void write_seconds(id self, int now)
{
    id label = held(self, "_timeLabel"), old = label ? SAY(label, "text") : 0;
    char t[64], out[72];
    int i, end = -1, colons = 0;

    if (!old || !CFStringGetCString((CFStringRef)old, t, sizeof t, kCFStringEncodingUTF8))
        return;
    for (i = 0; t[i]; i++) {
        if (t[i] >= '0' && t[i] <= '9')
            end = i;
        colons += t[i] == ':';
    }
    if (end < 0 || colons < 1)                          /* another way to write the time: leave it */
        return;
    if (colons > 1)
        end -= 3;
    (void)snprintf(out, sizeof out, "%.*s:%02d%s", end + 1, t, now, t + end + (colons > 1 ? 4 : 1));
    if (strcmp(out, t))
        SAY_ID(label, "setText:", text(out));
}

static int now_second(double *next)
{
    double whole = floor(CFAbsoluteTimeGetCurrent());

    *next = whole + 1.02;
    return (int)(((long long)whole % 60 + 60) % 60);    /* every zone is off by whole minutes; before 2001 the time is negative */
}

static void start_beat(void);
static void tick(CFRunLoopTimerRef t, void *info)
{
    id self = clock_view;
    double next;
    int s = now_second(&next);

    (void)t, (void)info;
    CFRelease(beat);
    beat = 0;
    if (!seconds || !lit || !self || !SAY(self, "window"))
        return;                                         /* Apple's next update starts it again */
    if (s < 2)
        SAY(self, "update");                            /* the minute; it also comes to our_update() */
    else if (!IS(self, "isShowingControls"))
        write_seconds(self, s);
    start_beat();
}

static void start_beat(void)
{
    double next;

    if (beat || !seconds || !lit || !clock_view)
        return;
    (void)now_second(&next);
    beat = CFRunLoopTimerCreate(0, next, 0, 0, 0, tick, 0);
    if (beat)
        CFRunLoopAddTimer(CFRunLoopGetMain(), beat, kCFRunLoopDefaultMode);     /* not while a finger moves the slider */
}

static void our_update(id self, SEL _cmd)
{
    ((void (*)(id, SEL))apple_update)(self, _cmd);
    if (seconds) {
        double next;

        clock_view = self;
        write_seconds(self, now_second(&next));
        if (SAY(self, "window"))
            start_beat();
    }
}

/* ---- 3. the television ---- */
static IMP apple_fade, apple_light, apple_front, apple_relock;
static double locking;                                  /* a lock began then; 0 = none */
static int look;
enum { GROUND, PICTURE, ALL, ABOVE, BELOW, LINE, LAYERS };      /* black, the screen, white over it, black above, black below, the line */
static id cover, layer[LAYERS];
static int slow;                                        /* a picture of the screen takes too long here */
static struct { id app, target; SEL sel; } then;
static int running;
static CFRunLoopTimerRef end_timer, away_timer;
static const float SHUT = 0.22f, WHOLE = 0.38f, BEAM = 0.4f;
/* scurve(n / 12, 8) of ElectronBeam.java */
enum { STEPS = 13 };
static const float curve[STEPS] = { 0, 0.0171f, 0.0487f, 0.1050f, 0.1977f, 0.3332f, 0.5000f, 0.6668f, 0.8023f, 0.8950f, 0.9513f, 0.9829f, 1 };

static void hide(CFRunLoopTimerRef t, void *info)
{
    int i;

    (void)t, (void)info;
    if (away_timer) {
        CFRunLoopTimerInvalidate(away_timer);
        CFRelease(away_timer);
        away_timer = 0;
    }
    if (!cover)
        return;
    SAY_INT(cover, "setHidden:", 1);
    for (i = 0; i < LAYERS; i++)
        SAY(layer[i], "removeAllAnimations");
    SAY_ID(layer[PICTURE], "setContents:", 0);
}

/* the picture is over: light off, and Apple's own answer to its caller */
static void finish(CFRunLoopTimerRef t, void *info)
{
    id target = then.target;

    (void)info;
    if (!running)
        return;
    running = 0;
    then.target = 0;
    if (end_timer) {
        CFRunLoopTimerInvalidate(end_timer);
        CFRelease(end_timer);
        end_timer = 0;
    }
    ((void (*)(id, SEL, float))apple_light)(then.app, SEL_("setBacklightFactor:"), 0);
    if (target) {
        ((void (*)(id, SEL))objc_msgSend)(target, then.sel);
        SAY(target, "release");
    }
    if (t)
        after(&away_timer, 0.4, hide);                  /* in the dark */
    else
        hide(0, 0);                                     /* somebody wants light now */
}

static int make_cover(void)
{
    static const Box box = { 0, 0, 320, 480 }, part[LAYERS] = { { 0, 0, 320, 480 }, { 0, 0, 320, 480 }, { 0, 0, 320, 480 }, { 0, 0, 320, 240 }, { 0, 0, 320, 240 }, { 0, 0, 320, 2.4f } };
    id root;
    int i;

    if (cover)
        return 1;
    cover = ((id (*)(id, SEL, Box))objc_msgSend)(SAY(CLASS_("UIWindow"), "alloc"), SEL_("initWithFrame:"), box);
    if (!cover)
        return 0;
    SAY_FLOAT(cover, "setWindowLevel:", 100000);
    SAY_INT(cover, "setUserInteractionEnabled:", 0);
    root = SAY(cover, "layer");
    for (i = 0; i < LAYERS; i++) {
        id colour = SAY(CLASS_("UIColor"), i == ALL || i == LINE ? "whiteColor" : "blackColor");

        layer[i] = SAY(SAY(CLASS_("CALayer"), "layer"), "retain");
        SAY_ID(layer[i], "setBackgroundColor:", SAY(colour, "CGColor"));
        ((void (*)(id, SEL, Box))objc_msgSend)(layer[i], SEL_("setBounds:"), part[i]);
        SAY_ID(root, "addSublayer:", layer[i]);
    }
    return 1;
}

static id number(float v) { return ((id (*)(id, SEL, float))objc_msgSend)(CLASS_("NSNumber"), SEL_("numberWithFloat:"), v); }

/* key from a to b, begun after `late`, held at both ends; bent = along AOSP's curve */
static void move(int l, const char *key, float a, float b, float late, float time, int bent)
{
    id m = SAY_ID(CLASS_(bent ? "CAKeyframeAnimation" : "CABasicAnimation"), "animationWithKeyPath:", text(key));

    if (bent) {
        id all = SAY(CLASS_("NSMutableArray"), "array");
        int i;

        for (i = 0; i < STEPS; i++)
            SAY_ID(all, "addObject:", number(a + (b - a) * curve[i]));
        SAY_ID(m, "setValues:", all);
    } else {
        SAY_ID(m, "setFromValue:", number(a));
        SAY_ID(m, "setToValue:", number(b));
    }
    /* inside a group: the late beginning counts from its start, no clock of the layer needed */
    ((void (*)(id, SEL, double))objc_msgSend)(m, SEL_("setBeginTime:"), late);
    ((void (*)(id, SEL, double))objc_msgSend)(m, SEL_("setDuration:"), time);
    SAY_ID(m, "setFillMode:", text(late > 0 ? "forwards" : "both"));       /* what begins late is not there before */
    SAY_INT(m, "setRemovedOnCompletion:", 0);
    {
        id g = SAY(CLASS_("CAAnimationGroup"), "animation");

        SAY_ID(g, "setAnimations:", SAY_ID(CLASS_("NSArray"), "arrayWithObject:", m));
        ((void (*)(id, SEL, double))objc_msgSend)(g, SEL_("setDuration:"), WHOLE + 1);
        SAY_ID(g, "setFillMode:", text("both"));
        SAY_INT(g, "setRemovedOnCompletion:", 0);
        ((void (*)(id, SEL, id, id))objc_msgSend)(layer[l], SEL_("addAnimation:forKey:"), g, text(key));
    }
}

static void put(int l, float y, float opacity)
{
    Spot p = { 160, y };

    ((void (*)(id, SEL, Spot))objc_msgSend)(layer[l], SEL_("setPosition:"), p);
    SAY_FLOAT(layer[l], "setOpacity:", opacity);
}

/* SpringBoard tells when the lock screen goes dark, not when it is lit again: that is seen at the light */
static void light_on(void)
{
    if (lit)
        return;
    lit = 1;
    if (seconds && clock_view && SAY(clock_view, "window")) {
        SAY(clock_view, "update");
        start_beat();
    }
}

/* SpringBoard's own screenshot, 480 x 800. 0 = none */
static id screen(void)
{
    static id (*take)(void);
    static int looked;

    if (!looked++)
        take = (id (*)(void))dlsym(RTLD_DEFAULT, "_UICreateScreenUIImage");
    return take ? SAY(take(), "autorelease") : 0;
}

/* the picture goes over the screen; at its end the light goes out and target, if any, is told */
static void television(id self, id target, SEL sel)
{
    double begun;
    float whole = WHOLE;
    id seen, bits;

    hide(0, 0);
    begun = CFAbsoluteTimeGetCurrent();
    seen = slow ? 0 : screen();
    bits = seen ? SAY(seen, "CGImage") : 0;
    if (!bits)
        slow = 1;
    then.app = self;
    then.target = target ? SAY(target, "retain") : 0;
    then.sel = sel;
    running = 1;
    SAY(CLASS_("CATransaction"), "begin");
    SAY_INT(CLASS_("CATransaction"), "setDisableActions:", 1);
    put(GROUND, 240, bits ? 1 : 0), put(PICTURE, 240, bits ? 1 : 0), put(ALL, 240, 0), put(LINE, 240, 0);
    put(ABOVE, -120, bits ? 0 : 1), put(BELOW, 600, bits ? 0 : 1);
    SAY_INT(cover, "setHidden:", 0);
    if (bits) {
        float took = (float)(CFAbsoluteTimeGetCurrent() - begun), half;
        int l;

        whole = took > 0.1f ? 0.5f - took : BEAM;
        if (took > 0.22f)
            slow = 1, whole = 0.28f;
        half = whole / 2;
        SAY_ID(layer[PICTURE], "setContents:", bits);
        for (l = PICTURE; l <= ALL; l++) {
            move(l, "transform.scale.x", 1, 2, 0, half, 1);
            move(l, "transform.scale.y", 1, 0, 0, half, 1);
        }
        move(ALL, "opacity", 0, 1, 0, half, 1);
        move(LINE, "transform.scale.x", 2, 0.004f, half, half, 1);
        move(LINE, "opacity", 1, 0.25f, half, half, 1);
    } else {
        move(ALL, "opacity", 0, 0.7f, 0, SHUT, 0);
        move(ABOVE, "position.y", -120, 120, 0, SHUT, 0);
        move(BELOW, "position.y", 600, 360, 0, SHUT, 0);
        move(LINE, "opacity", 0, 1, SHUT - 0.08f, 0.06f, 0);
        move(LINE, "transform.scale.x", 1, 0.004f, SHUT, WHOLE - SHUT - 0.02f, 0);
    }
    SAY(CLASS_("CATransaction"), "commit");
    SAY(CLASS_("CATransaction"), "flush");              /* now, not when SpringBoard has built the lock screen */
    after(&end_timer, whole, finish);
    syslog(LOG_NOTICE, "leo-lock: screen off: %s, ready after %d ms, runs %d ms", bits ? "picture" : "black", (int)((CFAbsoluteTimeGetCurrent() - begun) * 1000), (int)(whole * 1000));
    if (!end_timer)
        finish(0, 0);
}

static void our_fade(id self, SEL _cmd, float to, double time, id target, SEL sel)
{
    if (running)
        finish(0, 0);
    if (look && to == 0 && time >= 0.3 && target && object_getClass(target) == (Class)CLASS_("SBAwayController") && make_cover()) {
        television(self, target, sel);
        return;
    }
    hide(0, 0);
    ((void (*)(id, SEL, float, double, id, SEL))apple_fade)(self, _cmd, to, time, target, sel);
    if (to > 0)
        light_on();
}

static void our_light(id self, SEL _cmd, float to)
{
    double since = CFAbsoluteTimeGetCurrent() - locking;

    if (running)
        finish(0, 0);
    if (to == 0 && locking != 0) {
        locking = 0;
        if (look && lit && since >= 0 && since < 1.5 && make_cover()) {
            television(self, 0, 0);
            return;
        }
    }
    if (to > 0) {
        locking = 0;
        hide(0, 0);
    }
    ((void (*)(id, SEL, float))apple_light)(self, _cmd, to);
    if (to > 0)
        light_on();
}

static void our_front(id self, SEL _cmd, int animated, int automatic, int kind, int silent)
{
    locking = CFAbsoluteTimeGetCurrent();
    ((void (*)(id, SEL, int, int, int, int))apple_front)(self, _cmd, animated, automatic, kind, silent);
}

/* locked and lit, and Power or the timer makes it dark again */
static void our_relock(id self, SEL _cmd, int button, int call)
{
    locking = CFAbsoluteTimeGetCurrent();
    ((void (*)(id, SEL, int, int))apple_relock)(self, _cmd, button, call);
}

/* ---- start and changes ---- */
static void read_choice(void)
{
    static int date, light, lock;
    int hold;

    (void)CFPreferencesAppSynchronize(CFSTR("org.htcleo.hd2settings"));
    seconds = choice(X_LOCK_SECONDS) == 1;
    look = choice(X_LOCK_LOOK) == LOCK_TELEVISION;
    if ((seconds || look) && !light) {
        light = -1;
        if (HAS("SpringBoard", "animateBacklightToFactor:duration:didFinishTarget:selector:", "v28@0:4f8d12@20:24")
            && bar_hook("SpringBoard", "setBacklightFactor:", "v12@0:4f8", (IMP)our_light, &apple_light)
            && bar_hook("SpringBoard", "animateBacklightToFactor:duration:didFinishTarget:selector:", "v28@0:4f8d12@20:24", (IMP)our_fade, &apple_fade))
            light = 1;
        /* "dark" was heard before, "lit" was not: without these hooks nobody notes it */
        if (light == 1 && HAS("SBAwayController", "isDimmed", "c8@0:4"))
            lit = !IS(SAY(CLASS_("SBAwayController"), "sharedAwayController"), "isDimmed");
    }
    if (look && light == 1 && !lock) {
        lock = bar_hook("SBAwayController", "frontLocked:withAnimation:automatically:disableLockSound:", "v24@0:4c8i12c16c20", (IMP)our_front, &apple_front)
            && bar_hook("SBAwayController", "relockForButtonPress:afterCall:", "v16@0:4c8c12", (IMP)our_relock, &apple_relock) ? 1 : -1;
        syslog(LOG_NOTICE, "leo-lock: screen off by picture: %s", lock == 1 ? "ready" : "NOT FOUND");
    }
    hold = look && lock == 1 ? 600 : 0;                 /* the kernel waits no longer than this for our light off */
    (void)sysctlbyname("kern.leofade", 0, 0, &hold, sizeof hold);       /* an older kernel has none */
    if (seconds && !date)
        date = light == 1 && HAS("SBAwayDateView", "isShowingControls", "c8@0:4") && HAS("TPLCDTextView", "text", "@8@0:4") && HAS("TPLCDTextView", "setText:", "v12@0:4@8")
            && apple_end && bar_hook("SBAwayDateView", "update", "v8@0:4", (IMP)our_update, &apple_update) ? 1 : -1;
    if (!seconds)
        stop_beat();
    if (date == 1 && seconds && !clock_view)
        clock_view = date_view();                        /* the first lock screen is there before our hook: Apple would write it again only at the full minute */
    if (date == 1 && clock_view)
        SAY(clock_view, "update");                       /* off: Apple's own text again */
}

/* the first lock screen was in the middle of coming when it was looked at: it is on the screen now, but nothing counts */
static CFRunLoopTimerRef first;
static void look_again(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    CFRelease(first);
    first = 0;
    if (seconds && lit && !beat && clock_view && SAY(clock_view, "window"))
        SAY(clock_view, "update");
}

static void notice(CFNotificationCenterRef c, void *o, CFStringRef name, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)obj, (void)info;
    if (CFEqual(name, CFSTR(EXTRAS_CHANGED)))
        read_choice();
    else if (CFEqual(name, CFSTR("SBAwayViewDimmedNotification"))) {
        lit = 0;
        stop_beat();
        after(&early, 1.5, build_early);
    }
}

static void begin(CFNotificationCenterRef c, void *o, CFStringRef name, const void *obj, CFDictionaryRef info)
{
    static const char *const panel[] = { "stopTickTimer", "_unregisterForNowPlayingNotifications", "_registerForNowPlayingNotifications", "_updateInformation" };
    CFNotificationCenterRef here = CFNotificationCenterGetLocalCenter();
    int i, ok;

    (void)c, (void)o, (void)name, (void)obj, (void)info;
    if (extras_held())
        return;
    ok = HAS("SBAwayDateView", "_tearDownMediaControlsView", "v8@0:4") && HAS("SBAwayDateView", "setIsShowingControls:", "v12@0:4c8")
        && HAS("SBAwayDateView", "controlsView", "@8@0:4") && HAS("SBAwayMediaControlsView", "dismissMediaControlsOverlaysAnimated:", "v12@0:4c8");
    for (i = 0; i < 4; i++)
        ok = ok && HAS("SBAwayMediaControlsView", panel[i], "v8@0:4");
    /* dealloc first: without it a kept panel would not go with its view */
    if (bar_hook("SBAwayDateView", "dealloc", "v8@0:4", (IMP)our_end, &apple_end) && ok
        && bar_hook("SBAwayDateView", "setIsShowingControls:", "v12@0:4c8", (IMP)our_show, &apple_show)
        && bar_hook("SBAwayDateView", "_tearDownMediaControlsView", "v8@0:4", (IMP)our_down, &apple_down))
        ;
    CFNotificationCenterAddObserver(here, &lit, notice, CFSTR("SBAwayViewDimmedNotification"), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &lit, notice, CFSTR(EXTRAS_CHANGED), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    read_choice();
    after(&first, 2, look_again);
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &early, begin, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
}
