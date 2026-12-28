/* In the apps: tells SpringBoard when the status bar is hidden or the app is turned, so that the island is not over a film. See island.h.
 * Nothing is sent while the switch is off, and only when something has changed. Main thread only. */
#include <CoreFoundation/CoreFoundation.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "island.h"

static int on_token = -1, bar_token = -1;
static IMP apple_hide;

/* the types are compared with the phone's UIKit when this is built */
static const struct { char kind; const char *cls, *sel, *types; } asked[] = {
    { '-', "UIApplication", "setStatusBarHidden:animationParameters:changeApplicationFlag:", "v20@0:4c8@12c16" },
    { '-', "UIApplication", "isStatusBarHidden", "c8@0:4" },
    { '-', "UIApplication", "statusBarOrientation", "i8@0:4" },
};

static void tell(int always)
{
    static uint64_t told;
    uint64_t on = 0, now;
    id app = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("UIApplication"), sel_registerName("sharedApplication"));

    if (!app || notify_get_state(on_token, &on) || on != 1)
        return;
    now = (uint64_t)getpid() << 8 | ((((int (*)(id, SEL))objc_msgSend)(app, sel_registerName(asked[1].sel)) & 0xff) ? BAR_HIDDEN : 0) |
        (((int (*)(id, SEL))objc_msgSend)(app, sel_registerName(asked[2].sel)) != 1 ? BAR_TURNED : 0);
    if (now == told && !always)
        return;
    told = now;
    if (!notify_set_state(bar_token, now))
        (void)notify_post(ISLAND_BAR);
}

static void hide(id self, SEL name, signed char hidden, id how, signed char flag)
{
    ((void (*)(id, SEL, int, id, int))apple_hide)(self, name, hidden, how, flag);
    tell(0);
}

/* in front again: another app has written in between */
static void front(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    tell(1);
}

static void turned(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    tell(0);
}

void island_app_start(void)
{
    static int done;
    Class k = (Class)objc_getClass("UIApplication");
    CFNotificationCenterRef c = CFNotificationCenterGetLocalCenter();
    Method m;
    unsigned i;

    if (done++ || !k)
        return;
    for (i = 0; i < sizeof asked / sizeof *asked; i++) {
        const char *t = (m = class_getInstanceMethod(k, sel_registerName(asked[i].sel))) ? method_getTypeEncoding(m) : 0;

        if (!t || strcmp(t, asked[i].types))
            return;
    }
    if (notify_register_check(ISLAND_ON, &on_token) || notify_register_check(ISLAND_BAR, &bar_token))
        return;
    m = class_getInstanceMethod(k, sel_registerName(asked[0].sel));
    apple_hide = method_getImplementation(m);
    (void)method_setImplementation(m, (IMP)hide);
    CFNotificationCenterAddObserver(c, &on_token, front, CFSTR("UIApplicationDidBecomeActiveNotification"), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(c, &bar_token, turned, CFSTR("UIApplicationDidChangeStatusBarOrientationNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
