/* The turning wheel beside the Wi-Fi sign, for leo-search.dylib (SpringBoard).
 * SpringBoard shows it only while the phone has a data connection: -[SBStatusBarDataManager _updateActivityItem] asks
 * -[SBTelephonyManager dataConnectionType], and that knows Wi-Fi only from Apple's wifid, which does not know our driver. leo-wifi-dhcp
 * says org.htcleo.wifi.link (state 1 = connected); this hands it to SpringBoard's own method, the one its Wi-Fi manager uses.
 * Main thread only. With a method missing or of another type, or an older leo-wifi-dhcp, nothing happens. */
#include <CoreFoundation/CoreFoundation.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>

#define LINK "org.htcleo.wifi.link"
enum { PHONE, USES, COUNT };
static struct { char kind; const char *cls, *sel, *types; } need[COUNT] = {
    { '+', "SBTelephonyManager", "sharedTelephonyManager", "@8@0:4" },
    { '-', "SBTelephonyManager", "setIsUsingWiFiConnection:", "v12@0:4c8" },
};
static int token, told;

static void look(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    uint64_t on = 0;
    id phone;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (notify_get_state(token, &on) || (on != 0) == told)
        return;
    phone = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(need[PHONE].cls), sel_registerName(need[PHONE].sel));
    if (!phone)
        return;
    told = on != 0;
    ((void (*)(id, SEL, signed char))objc_msgSend)(phone, sel_registerName(need[USES].sel), (signed char)told);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    if (done++ || notify_register_check(LINK, &token))
        return;
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &told, look, CFSTR(LINK), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    look(c, o, n, obj, info);
}

__attribute__((constructor)) static void start(void)
{
    int i;

    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        SEL s = sel_registerName(need[i].sel);
        Method m = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, s) : class_getInstanceMethod(k, s);
        const char *t = m ? method_getTypeEncoding(m) : 0;

        if (!t || strcmp(t, need[i].types))
            return;
    }
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &token, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
