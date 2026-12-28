/* A lock screen with a code. Linked into leo-search.dylib (SpringBoard 10B500), after DEF0A1CC. No switch: always, also in a start after a crash.
 *
 * 1. "Emergency Call" is not shown while the phone cannot call: a button that promises help and does nothing is worse than none.
 *    -[SBSlidingAlertDisplay shouldShowEmergencyCallButton] (0x83c00) only asks for the capability "telephony"; its one caller (0x816f4) gives the
 *    answer to newWithStyle:interfaceOrientation:showsEmergencyCall:. The capability itself stays, calls need it.
 *    WHEN CALLS WORK ON THE PHONE: set CALLS_WORK to 1 in the same library.
 * 2. -[SpringBoard wipeDeviceNow] (0x76f4: setMode:4, beginReset) does nothing. It is called after the tenth wrong code with "Erase Data" on.
 *    The erase program knows nothing of this storage. The count of wrong codes and the waiting times are Apple's and stay.
 * 3. leo_code_locked(): 1 = a code is needed now. For everything of ours that opens an app (winkey.c). Not sure = 1. */
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include <syslog.h>

#define CALLS_WORK 0

enum { SHARED_ONE, NEEDED, BUTTON, WIPE, COUNT };
static const struct { char kind; const char *cls, *sel, *types; } wants[COUNT] = {
    { '+', "SBDeviceLockController", "sharedController", "@8@0:4" },
    { '-', "SBDeviceLockController", "isDeviceLockedOrBlocked", "c8@0:4" },
    { '-', "SBSlidingAlertDisplay", "shouldShowEmergencyCallButton", "c8@0:4" },
    { '-', "SpringBoard", "wipeDeviceNow", "v8@0:4" },
};

/* 0 = not there or not as in this SpringBoard */
static Method method(int i)
{
    Class k = (Class)objc_getClass(wants[i].cls);
    SEL s = sel_registerName(wants[i].sel);
    Method m = !k ? 0 : wants[i].kind == '+' ? class_getClassMethod(k, s) : class_getInstanceMethod(k, s);
    const char *types = m ? method_getTypeEncoding(m) : 0;

    return types && !strcmp(types, wants[i].types) ? m : 0;
}

int leo_code_locked(void)
{
    id lock;

    if (!method(SHARED_ONE) || !method(NEEDED))
        return 1;
    lock = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(wants[SHARED_ONE].cls), sel_registerName(wants[SHARED_ONE].sel));
    return !lock || (((int (*)(id, SEL))objc_msgSend)(lock, sel_registerName(wants[NEEDED].sel)) & 0xff) != 0;
}

static int no_button(id self, SEL name)
{
    (void)self, (void)name;
    return 0;
}

static void no_wipe(id self, SEL name)
{
    (void)self, (void)name;
    syslog(LOG_ERR, "leo-search: erase after wrong codes refused");
}

__attribute__((constructor)) static void start(void)
{
    Method button = method(BUTTON), wipe = method(WIPE);

    if (!CALLS_WORK && button)
        (void)method_setImplementation(button, (IMP)no_button);
    if (wipe)
        (void)method_setImplementation(wipe, (IMP)no_wipe);
    syslog(LOG_NOTICE, "leo-search: lock code: button %s, erase %s", CALLS_WORK ? "Apple's" : button ? "hidden" : "NOT FOUND", wipe ? "off" : "NOT FOUND");
}
