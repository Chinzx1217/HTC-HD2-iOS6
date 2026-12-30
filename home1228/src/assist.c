/* assist.c   two small things of SpringBoard (owner, 29 Dec). In leo-search.dylib. Main thread, but for the sending.
 *
 * 1. The AssistiveTouch button goes away while OUR MUSIC is in front and lies on its side, and only then. The button belongs to its own process,
 *    assistivetouchd, which has a way of Apple's for this: the message UIAXASTVideoControlStatus with controlsHidden, that a full screen film sends.
 *    Nothing is saved there: when it starts again the button is seen.
 *    Music tells its side in the state of LANDSCAPE: its pid << 8 | 1, or 0. The pid must be that of the app in front, so a Music that crashed, was closed
 *    or left behind counts for nothing. While hidden it is looked at again every 3 s as well: the button must never stay lost.
 * 2. The cover on the lock screen (Apple's NowPlayingArtLockScreen, 320x320 points): the glass has 1.5 pixels for a point across and 1.67 down, so
 *    a square picture was 11 percent too tall. After Apple's layout it is made 0.9 as high, about its middle.
 * After three quick crashes of SpringBoard one start runs without both. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <string.h>
#include "barsigns.h"

extern int extras_held(void);

#define LANDSCAPE "org.htcleo.music.landscape"
#define SAY(o, s) ((id (*)(id, SEL))objc_msgSend)((id)(o), sel_registerName(s))
#define NUM(o, s) ((int (*)(id, SEL))objc_msgSend)((id)(o), sel_registerName(s))
#define IS(o, s) ((NUM(o, s) & 0xff) != 0)

static int has(const char *cls, const char *sel, const char *types)
{
    Class k = (Class)objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, sel_registerName(sel)) : 0;
    const char *t = m ? method_getTypeEncoding(m) : 0;

    return t && !strcmp(t, types);
}

/* ---- 1. the button ---- */
static dispatch_queue_t line_;
static int token = -1, hidden;
static CFRunLoopTimerRef beat;

static int button_is_on(void)                           /* the service is started by the first message: with the button off its program ends at once and
                                                           leaves the message there, so launchd starts it again every second, for ever */
{
    Boolean known = 0;

    CFPreferencesAppSynchronize(CFSTR("com.apple.Accessibility"));
    return CFPreferencesGetAppBooleanValue(CFSTR("AssistiveTouchEnabled"), CFSTR("com.apple.Accessibility"), &known) && known;
}

static void send(void *hide)                            /* on its own queue: SpringBoard never waits for the other process */
{
    static id center;
    const void *key = CFSTR("controlsHidden"), *value = hide ? kCFBooleanTrue : kCFBooleanFalse;
    id pool = SAY(SAY(objc_getClass("NSAutoreleasePool"), "alloc"), "init");
    CFDictionaryRef info = !button_is_on() ? 0 : CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    if (!center) {
        id k = (id)objc_getClass("CPDistributedMessagingCenter");

        if (k)
            center = SAY(((id (*)(id, SEL, CFStringRef))objc_msgSend)(k, sel_registerName("centerNamed:"), CFSTR("UIASTNotificationCenter")), "retain");
    }
    if (center && info)
        (void)((int (*)(id, SEL, CFStringRef, CFDictionaryRef))objc_msgSend)(center, sel_registerName("sendNonBlockingMessageName:userInfo:"), CFSTR("UIAXASTVideoControlStatus"), info);
    if (info)
        CFRelease(info);
    SAY(pool, "drain");
}

static int wanted(void)
{
    id app = SAY(objc_getClass("UIApplication"), "sharedApplication"), away = SAY(objc_getClass("SBAwayController"), "sharedAwayController"), front;
    CFTypeRef name;
    uint64_t is = 0;

    if (!app || !away || token < 0 || notify_get_state(token, &is) || (is & 0xff) != 1 || IS(away, "isLocked") || IS(away, "isDimmed"))
        return 0;
    front = SAY(app, "_accessibilityFrontMostApplication");
    name = front ? (CFTypeRef)SAY(front, "displayIdentifier") : 0;
    return name && CFEqual(name, CFSTR("com.apple.mobileipod")) && is >> 8 == (uint64_t)(unsigned)NUM(front, "pid");
}

static void still(void *unused)                         /* "show" once more: one that was lost must not leave the button away */
{
    (void)unused;
    if (!hidden)
        dispatch_async_f(line_, 0, send);
}

static void again(void *unused)                         /* a page that comes or goes shows the button again by itself */
{
    (void)unused;
    if (hidden && wanted())
        dispatch_async_f(line_, &hidden, send);
}

static void look(void);
static void tick(CFRunLoopTimerRef t, void *info) { (void)t, (void)info; look(); }

static void look(void)
{
    int now = wanted();

    if (now == hidden)
        return;
    hidden = now;
    dispatch_async_f(line_, now ? &hidden : 0, send);
    if (now) {
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 700 * 1000000LL), dispatch_get_main_queue(), 0, again);
        beat = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 3, 3, 0, 0, tick, 0);
        if (beat)
            CFRunLoopAddTimer(CFRunLoopGetMain(), beat, kCFRunLoopCommonModes);
    } else {
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 700 * 1000000LL), dispatch_get_main_queue(), 0, still);
        dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 3 * 1000000000LL), dispatch_get_main_queue(), 0, still);
        if (beat) {
            CFRunLoopTimerInvalidate(beat);
            CFRelease(beat);
            beat = 0;
        }
    }
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    look();
}

static int line_ready(void)                             /* also in a start without extras: SpringBoard may have ended while the button was hidden */
{
    if (!has("CPDistributedMessagingCenter", "sendNonBlockingMessageName:userInfo:", "c16@0:4@8@12") || !(line_ = dispatch_queue_create("org.htcleo.assist", 0)))
        return 0;
    dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 5 * 1000000000LL), dispatch_get_main_queue(), 0, still);
    return 1;
}

static void button(void)
{
    static const CFStringRef names[] = { CFSTR("SBFrontmostDisplayChangedNotification"), CFSTR("SBAwayViewDimmedNotification"), CFSTR("SBAwayViewActivatedNotification"),
        CFSTR("SBAwayControllerFrontLockedNotification"), CFSTR("SBAwayViewAnimatedOutNotification") };
    unsigned i;

    if (!has("SpringBoard", "_accessibilityFrontMostApplication", "@8@0:4") || !has("SBApplication", "displayIdentifier", "@8@0:4") || !has("SBApplication", "pid", "i8@0:4")
        || !has("SBAwayController", "isLocked", "c8@0:4") || !has("SBAwayController", "isDimmed", "c8@0:4"))
        return;
    if (notify_register_check(LANDSCAPE, &token))
        return;
    for (i = 0; i < sizeof names / sizeof *names; i++)
        CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &token, changed, names[i], 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &token, changed, CFSTR(LANDSCAPE), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
}

/* ---- 2. the cover ---- */
#define ART "NowPlayingArtPluginController"
#define FLAT 0.9f
static IMP apple_layout, apple_load;

static void press(id self, const char *name, CGAffineTransform t)
{
    Ivar v = class_getInstanceVariable(object_getClass(self), name);
    id view = v ? object_getIvar(self, v) : 0;

    if (view)
        ((void (*)(id, SEL, CGAffineTransform))objc_msgSend)(view, sel_registerName("setTransform:"), t);
}

static void our_layout(id self, SEL _cmd, int way)
{
    static const CGAffineTransform none = { 1, 0, 0, 1, 0, 0 }, flat = { 1, 0, 0, FLAT, 0, 0 },
        below = { 1, 0, 0, FLAT, 0, -(1 - FLAT) * (320 + 100) / 2 };          /* its reflection stays at its lower edge */

    press(self, "_imageView", none);                    /* Apple gives frames, they count only without a transform */
    press(self, "_reflection", none);
    ((void (*)(id, SEL, int))apple_layout)(self, _cmd, way);
    press(self, "_imageView", flat);
    press(self, "_reflection", below);
}

static void art(void)
{
    static int done;

    if (!done && objc_getClass(ART))
        done = 1 + bar_hook(ART, "_layoutForInterfaceOrientation:", "v12@0:4i8", (IMP)our_layout, &apple_layout);
}

static Class our_load(id self, SEL _cmd, id bundle)     /* the class comes with its bundle, just before its first use */
{
    Class k = ((Class (*)(id, SEL, id))apple_load)(self, _cmd, bundle);

    art();
    return k;
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int once;
    int ready;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (once++)
        return;
    ready = line_ready();
    if (extras_held())
        return;
    if (ready)
        button();
    art();
    (void)bar_hook("SBPluginManager", "loadPluginBundle:", "#12@0:4@8", (IMP)our_load, &apple_load);
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &beat, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
