/* The HD2's back key while the name of a folder is typed on the home screen: the keyboard goes down, nothing else.
 * Linked into leo-search.dylib (SpringBoard) beside its other, unchanged sources.
 *
 * In apps leo-back.dylib does that. It is not in SpringBoard, so there the key only vibrated.
 * The kernel sends the message only while the back key is switched on (leo_back_key). The order is SpringBoard's own
 * -[SBIconController dismissFolderKeyboard], the one it gives when an icon is picked up: the name field resigns, the name is
 * taken over as with Done, the folder stays open. No open folder or no typing: it does nothing, also behind an app.
 * Main thread, no timer, nothing replaced. A method missing or of another type: off. */
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>

#define LEO_BACK_MESSAGE 0xE3FF81EBU            /* iokit_vendor_specific_msg(0x1eb), IOS7LeoHIDTouch.cpp */

typedef struct IONotificationPort *IONotificationPortRef;
typedef void (*InterestCallback)(void *, mach_port_t, uint32_t, void *);
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern IONotificationPortRef IONotificationPortCreate(mach_port_t);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef);
extern kern_return_t IOServiceAddInterestNotification(IONotificationPortRef, mach_port_t, const char *, InterestCallback, void *, mach_port_t *);

enum { SHARED_ONE, DISMISS, CALLS };
static const struct { char kind; const char *cls, *sel, *types; } calls[CALLS] = {
    { '+', "SBIconController", "sharedInstance", "@8@0:4" },
    { '-', "SBIconController", "dismissFolderKeyboard", "v8@0:4" },
};

static void back(void *ref, mach_port_t from, uint32_t type, void *argument)
{
    id icons;

    (void)ref, (void)from, (void)argument;
    if (type != LEO_BACK_MESSAGE)
        return;
    icons = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(calls[SHARED_ONE].cls), sel_registerName(calls[SHARED_ONE].sel));
    if (icons)
        ((void (*)(id, SEL))objc_msgSend)(icons, sel_registerName(calls[DISMISS].sel));
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    const void *key = CFSTR("LeoButtons"), *value = kCFBooleanTrue;
    CFMutableDictionaryRef match;
    CFDictionaryRef property;
    IONotificationPortRef port;
    mach_port_t service, interest;
    int i;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++)
        return;
    for (i = 0; i < CALLS; i++) {
        Class k = (Class)objc_getClass(calls[i].cls);
        SEL s = sel_registerName(calls[i].sel);
        Method m = !k ? 0 : calls[i].kind == '+' ? class_getClassMethod(k, s) : class_getInstanceMethod(k, s);
        const char *types = m ? method_getTypeEncoding(m) : 0;

        if (!types || strcmp(types, calls[i].types))
            return;
    }
    match = IOServiceMatching("IOHIDEventService");
    property = CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!match || !property)
        return;
    CFDictionarySetValue(match, CFSTR("IOPropertyMatch"), property);
    CFRelease(property);
    service = IOServiceGetMatchingService(0, match);            /* takes the dictionary */
    port = service ? IONotificationPortCreate(0) : 0;
    if (!port)
        return;
    CFRunLoopAddSource(CFRunLoopGetMain(), IONotificationPortGetRunLoopSource(port), kCFRunLoopDefaultMode);
    (void)IOServiceAddInterestNotification(port, service, "IOGeneralInterest", back, 0, &interest);
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), calls, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
