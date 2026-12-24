/* A key of the on-screen keyboard tells the kernel (kern.leokeyvib), which makes the pulse or not.
 * Linked into leo-back.dylib (apps) and leo-search.dylib (SpringBoard) beside their own unchanged code.
 *
 * UIKit asks for the key click with -[UIDevice _playSystemSound:] at the moment a key is accepted; the setting
 * "Keyboard Clicks" is looked at only inside that method and the mute key later still, so the call comes always.
 * 1104 = a key, 1103 = a key that the text field refused. 1105, the repeats of a held delete key, is left out.
 * The wheels of a picker use 1104 as well, through one method of their own: that one is marked and does not count.
 * Nothing is replaced on a kernel without the node, or if UIKit differs. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/runtime.h>
#include <string.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include "leo_keyvib.h"

static int node[4];
static unsigned node_n;
static int wheel;               /* main thread only, like all of the keyboard */
static void (*sound_was)(id, SEL, unsigned long);
static void (*wheel_was)(id, SEL);

static void sound(id self, SEL name, unsigned long number)
{
    if (!wheel && (number == 1104 || number == 1103)) {
        struct leo_keyvib_set tap = { LEO_KEYVIB_VERSION, LEO_KEYVIB_TAP, 0 };
        (void)sysctl(node, node_n, 0, 0, &tap, sizeof tap);
    }
    sound_was(self, name, number);
}

static void wheel_click(id self, SEL name)
{
    wheel++;
    wheel_was(self, name);
    wheel--;
}

static Method own_method(const char *cls, const char *sel, const char *types)
{
    Class k = (Class)objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, sel_registerName(sel)) : 0;
    const char *t = m ? method_getTypeEncoding(m) : 0;

    return t && !strcmp(t, types) && class_getInstanceMethod(class_getSuperclass(k), sel_registerName(sel)) != m ? m : 0;
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    size_t count = sizeof node / sizeof node[0];
    Method a, b;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++ || sysctlnametomib("kern.leokeyvib", node, &count))
        return;
    node_n = (unsigned)count;
    a = own_method("UIDevice", "_playSystemSound:", "v12@0:4L8");
    b = own_method("UIPickerTableView", "_playClickIfNecessary", "v8@0:4");
    if (!a || !b)
        return;
    wheel_was = (void (*)(id, SEL))method_getImplementation(b);
    sound_was = (void (*)(id, SEL, unsigned long))method_getImplementation(a);
    method_setImplementation(b, (IMP)wheel_click);
    method_setImplementation(a, (IMP)sound);
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), node, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
