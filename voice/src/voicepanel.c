/* The Voice Control panel over an app or the home screen: its blue background and the moving words.
 * Linked into leo-search.dylib (SpringBoard) beside homevoice.c.
 *
 * SBSlidingAlertDisplay sets the middle of every sliding panel to alpha 0 before the bars slide in and back to 1 afterwards, but the
 * second half (0x809a4 in SpringBoard) is left out on a phone that is not activated, as this port is. Only the wave, which has an
 * alpha of its own, is seen then, on black. From the lock screen nothing slides, so there the panel was always complete.
 * Here the second half is done for the Voice Control panel and nothing else, when its bars have arrived. The answer to "is this
 * phone activated" is not touched, nor anything that asks for it; it is drawing only.
 *
 * Closing: a press of Home plays the cancel sound and the end of that sound closes the panel. The panel keeps just one "after the
 * sound" order, and the cancelled recognition can put its own there; then nothing closes it. So the panel is asked once more, by
 * SpringBoard's own _dismissIfWeHavent, which does nothing when the panel is already on its way out.
 *
 * A press of Home on the home screen itself never got to the panel: SpringBoard ignores Home while the app in front is the setup
 * assistant, and compares the two (0x15668). This port has no Setup.app, so on the home screen both are "none" and count as equal.
 * Here Apple's -[SBUIController clickedMenuButton] runs first and answers as always. Only if a Voice Control panel stands there and
 * was not told, it gets the press by its own handleMenuButtonTap, the call SpringBoard makes over an app. Letting go after the
 * hold that opened the panel is no click and does not come here; neither do a double press or the lock screen.
 *
 * Any method missing or of another type: off, SpringBoard stays as Apple made it. Main thread only. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>

#define FADE 0.3                        /* seconds; Apple fades it in while the bars slide */
#define CLOSE_AFTER 2.0                 /* seconds; the cancel sound is far shorter */
enum { ARRIVED, MIDDLE, LEAVING, CANCEL, CLOSE, PARTS };
static const struct { char kind; const char *cls, *sel, *types; } part[PARTS] = {
    { '-', "SBSlidingAlertDisplay", "finishedAnimatingIn", "v8@0:4" },
    { '-', "SBVoiceControlAlertDisplay", "setMiddleContentAlpha:", "v12@0:4f8" },
    { '-', "SBSlidingAlertDisplay", "isAnimatingOut", "c8@0:4" },
    { '-', "SBVoiceControlAlertDisplay", "handleButtonUpCancel", "v8@0:4" },
    { '-', "SBVoiceControlAlertDisplay", "_dismissIfWeHavent", "v8@0:4" },
};
static IMP apple[PARTS];
enum { CLICK, THE_ALERT, TAP, DISPLAY, CLICKS };
static const struct { char kind; const char *cls, *sel, *types; } click[CLICKS] = {
    { '-', "SBUIController", "clickedMenuButton", "c8@0:4" },
    { '+', "SBVoiceControlAlert", "pendingOrActiveAlert", "@8@0:4" },
    { '-', "SBVoiceControlAlert", "handleMenuButtonTap", "c8@0:4" },
    { '-', "SBAlert", "display", "@8@0:4" },
};
static IMP clicked_apple;
static int told;                        /* the panel got this press from SpringBoard */

#define SEL_(i) sel_registerName(part[i].sel)

static void arrived(id self, SEL name)
{
    id view = (id)objc_getClass("UIView");

    ((void (*)(id, SEL))apple[ARRIVED])(self, name);
    if (((int (*)(id, SEL))apple[LEAVING])(self, SEL_(LEAVING)) & 255)
        return;
    ((void (*)(id, SEL, id, void *))objc_msgSend)(view, sel_registerName("beginAnimations:context:"), 0, 0);
    ((void (*)(id, SEL, double))objc_msgSend)(view, sel_registerName("setAnimationDuration:"), FADE);
    ((void (*)(id, SEL, float))apple[MIDDLE])(self, SEL_(MIDDLE), 1.0f);
    ((void (*)(id, SEL))objc_msgSend)(view, sel_registerName("commitAnimations"));
}

static void cancelled(id self, SEL name)
{
    told = 1;
    ((void (*)(id, SEL))apple[CANCEL])(self, name);
    ((void (*)(id, SEL, SEL, id, double))objc_msgSend)(self, sel_registerName("performSelector:withObject:afterDelay:"), SEL_(CLOSE), 0, CLOSE_AFTER);
}

static int clicked(id self, SEL name)
{
    int answer;
    id alert, display;

    told = 0;
    answer = ((int (*)(id, SEL))clicked_apple)(self, name);
    if (told)
        return answer;
    alert = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(click[THE_ALERT].cls), sel_registerName(click[THE_ALERT].sel));
    display = alert ? ((id (*)(id, SEL))objc_msgSend)(alert, sel_registerName(click[DISPLAY].sel)) : 0;
    /* no display yet: not on the screen. On its way out: closed already */
    if (display && object_getClass(display) == objc_getClass(part[CANCEL].cls) &&
        !(((int (*)(id, SEL))apple[LEAVING])(display, SEL_(LEAVING)) & 255))
        (void)((int (*)(id, SEL))objc_msgSend)(alert, sel_registerName(click[TAP].sel));
    return answer;
}

static void home_click(void)
{
    Method m[CLICKS];
    int i;

    for (i = 0; i < CLICKS; i++) {
        Class k = (Class)objc_getClass(click[i].cls);
        const char *types;

        m[i] = !k ? 0 : click[i].kind == '+' ? class_getClassMethod(k, sel_registerName(click[i].sel))
                                             : class_getInstanceMethod(k, sel_registerName(click[i].sel));
        types = m[i] ? method_getTypeEncoding(m[i]) : 0;
        if (!types || strcmp(types, click[i].types))
            return;
    }
    if (class_getInstanceMethod(class_getSuperclass((Class)objc_getClass(click[CLICK].cls)), sel_registerName(click[CLICK].sel)))
        return;
    clicked_apple = method_getImplementation(m[CLICK]);
    method_setImplementation(m[CLICK], (IMP)clicked);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    Class panel = (Class)objc_getClass(part[MIDDLE].cls);
    Method m[PARTS];
    int i;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++ || !panel || !objc_getClass("UIView"))
        return;
    for (i = 0; i < PARTS; i++) {       /* all as the panel itself answers them */
        const char *types;

        m[i] = class_getInstanceMethod(panel, SEL_(i));
        types = m[i] ? method_getTypeEncoding(m[i]) : 0;
        if (!types || strcmp(types, part[i].types))
            return;
        apple[i] = method_getImplementation(m[i]);
    }
    if (class_getInstanceMethod(class_getSuperclass(panel), SEL_(CANCEL)))
        return;                         /* it must be the panel's own, or other panels would change */
    /* finishedAnimatingIn is inherited: the panel gets one of its own, the other sliding panels keep theirs */
    if (class_addMethod(panel, SEL_(ARRIVED), (IMP)arrived, part[ARRIVED].types)) {
        method_setImplementation(m[CANCEL], (IMP)cancelled);
        home_click();
    }
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), apple, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
