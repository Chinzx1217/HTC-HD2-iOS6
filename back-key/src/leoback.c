/* leo-back: the HD2's back key inside iOS apps.
 *
 * The kernel (leo_back_key=1) names this library in DYLD_INSERT_LIBRARIES of
 * programs under /Applications; see leo_back_insert() in bsd/kern/kern_exec.c.
 * It listens for the key only while its app is active, on the main run loop:
 * no thread, no polling, nothing patched.
 *
 * A press does what a tap on the navigation bar's own back button does, by the
 * same two UINavigationBar calls that UIKit's touch handling makes, so custom
 * back actions and navigationBar:shouldPopItem: are respected. The button must
 * be reachable by touch at that moment; under an alert, a sheet or a page that
 * covers it, nothing happens. In Safari the page before is shown.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <objc/message.h>
#include <objc/runtime.h>

#define LEO_BACK_MESSAGE 0xE3FF81EBU            /* iokit_vendor_specific_msg(0x1eb), IOS7LeoHIDTouch.cpp */

typedef struct IONotificationPort *IONotificationPortRef;
typedef void (*InterestCallback)(void *, mach_port_t, uint32_t, void *);
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern IONotificationPortRef IONotificationPortCreate(mach_port_t);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef);
extern kern_return_t IOServiceAddInterestNotification(IONotificationPortRef, mach_port_t, const char *, InterestCallback, void *, mach_port_t *);
extern kern_return_t IOObjectRelease(mach_port_t);

typedef struct { float x, y; } LeoPoint;
typedef struct { LeoPoint origin; float w, h; } LeoRect;

static IONotificationPortRef port;
static mach_port_t service, interest;
static uint64_t last;

#define SEL_(n) sel_registerName(n)
#define ID(o, n) ((id (*)(id, SEL))objc_msgSend)((o), SEL_(n))
#define INT(o, n) ((int (*)(id, SEL))objc_msgSend)((o), SEL_(n))
#define YES_(o, n) (((signed char (*)(id, SEL))objc_msgSend)((o), SEL_(n)) != 0)

static int can(id o, const char *name)
{
    return o && class_respondsToSelector(object_getClass(o), SEL_(name));
}

static int is_a(id o, const char *name)
{
    Class want = (Class)objc_getClass(name);
    for (Class c = o && want ? object_getClass(o) : 0; c; c = class_getSuperclass(c))
        if (c == want)
            return 1;
    return 0;
}

static LeoRect bounds(id view)
{
    return ((LeoRect (*)(id, SEL))objc_msgSend_stret)(view, SEL_("bounds"));
}

static LeoPoint from_view(id to, LeoPoint p, id from)
{
    /* a point is returned through memory on armv7 */
    return ((LeoPoint (*)(id, SEL, LeoPoint, id))objc_msgSend_stret)(to, SEL_("convertPoint:fromView:"), p, from);
}

static id hit(id window, LeoPoint p)
{
    return ((id (*)(id, SEL, LeoPoint, id))objc_msgSend)(window, SEL_("hitTest:withEvent:"), p, (id)0);
}

/* Tap the back button of the first bar that shows one and can be touched. */
static int pop_bar(id window, id view, int depth)
{
    if (YES_(view, "isHidden"))
        return 0;
    if (is_a(view, "UINavigationBar")) {
        if (!can(view, "currentBackButton") || !can(view, "_shouldPopForTouchAtPoint:") || !can(view, "_popForTouchAtPoint:"))
            return 0;
        id button = ID(view, "currentBackButton");
        if (!is_a(button, "UIView"))
            return 0;
        LeoRect b = bounds(button);
        LeoPoint middle = { b.origin.x + b.w / 2, b.origin.y + b.h / 2 };
        LeoPoint p = from_view(view, middle, button);
        id top = hit(window, from_view(window, middle, button));
        if (!top || !((signed char (*)(id, SEL, id))objc_msgSend)(top, SEL_("isDescendantOfView:"), view))
            return 0;
        if (!((signed char (*)(id, SEL, LeoPoint))objc_msgSend)(view, SEL_("_shouldPopForTouchAtPoint:"), p))
            return 0;
        ((void (*)(id, SEL, LeoPoint))objc_msgSend)(view, SEL_("_popForTouchAtPoint:"), p);
        return 1;
    }
    if (depth >= 16)
        return 0;
    CFArrayRef subs = (CFArrayRef)ID(view, "subviews");
    for (CFIndex i = subs ? CFArrayGetCount(subs) : 0; i-- > 0;)          /* front view first */
        if (pop_bar(window, (id)CFArrayGetValueAtIndex(subs, i), depth + 1))
            return 1;
    return 0;
}

/* Safari: only when the web page itself is what a finger would touch. */
static void safari_back(id window)
{
    id browser = (id)objc_getClass("BrowserController");
    if (!can(browser, "sharedBrowserController"))
        return;
    browser = ID(browser, "sharedBrowserController");
    if (!can(browser, "goBack") || !can(browser, "tabController"))
        return;
    id tabs = ID(browser, "tabController");
    id page = can(tabs, "activeTabDocument") ? ID(tabs, "activeTabDocument") : 0;
    if (!can(page, "canGoBack") || !YES_(page, "canGoBack"))
        return;
    LeoRect b = bounds(window);
    LeoPoint middle = { b.w / 2, b.h / 2 };
    for (id v = hit(window, middle); v; v = ID(v, "superview"))
        if (is_a(v, "UIWebBrowserView") || is_a(v, "UIWebView")) {
            ID(browser, "goBack");
            return;
        }
}

static void pressed(void *ref, mach_port_t from, uint32_t type, void *argument)
{
    (void)ref, (void)from, (void)argument;
    if (type != LEO_BACK_MESSAGE)
        return;
    static mach_timebase_info_data_t base;
    if (!base.denom)
        mach_timebase_info(&base);
    uint64_t now = mach_absolute_time();
    if (last && (now - last) * base.numer / base.denom < 400000000ULL)
        return;
    id app = (id)objc_getClass("UIApplication");
    app = app ? ID(app, "sharedApplication") : 0;
    if (!app || INT(app, "applicationState") != 0 || YES_(app, "isIgnoringInteractionEvents"))
        return;
    id window = ID(app, "keyWindow");
    if (!window)
        return;
    last = now;
    if (!pop_bar(window, window, 0))
        safari_back(window);
}

static void inactive(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (interest)
        IOObjectRelease(interest);
    interest = 0;
}

static void active(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (interest)
        return;
    if (!service) {
        CFMutableDictionaryRef match = IOServiceMatching("IOHIDEventService");
        const void *key = CFSTR("LeoButtons"), *value = kCFBooleanTrue;
        CFDictionaryRef property = CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!match || !property)
            return;
        CFDictionarySetValue(match, CFSTR("IOPropertyMatch"), property);
        CFRelease(property);
        service = IOServiceGetMatchingService(0, match);        /* takes the dictionary */
        if (!service)
            return;
    }
    if (!port) {
        port = IONotificationPortCreate(0);
        if (!port)
            return;
        CFRunLoopAddSource(CFRunLoopGetMain(), IONotificationPortGetRunLoopSource(port), kCFRunLoopDefaultMode);
    }
    if (IOServiceAddInterestNotification(port, service, "IOGeneralInterest", pressed, 0, &interest))
        interest = 0;
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterRef c = CFNotificationCenterGetLocalCenter();
    CFNotificationCenterAddObserver(c, &port, active, CFSTR("UIApplicationDidBecomeActiveNotification"), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(c, &port, inactive, CFSTR("UIApplicationWillResignActiveNotification"), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
