/* The Windows key does what the user chose in Settings > HTC HD2 > Windows Key.
 * Linked into leo-search.dylib (SpringBoard) beside its own unchanged code.
 *
 * The kernel tells DOWN, HELD (0.5 s) and UP (leo_winkey.h). The times are taken there, so a busy SpringBoard cannot
 * turn a short press into a long one. Something chosen for "press and hold": a short press acts when the key comes up.
 * Nothing chosen for it: a short press acts at once.
 *
 * Every action is SpringBoard's own: the screenshot of Home + power (flash, sound, Camera Roll), the lock of the power
 * key, the launch function behind every app-to-app launch. The ringer goes through the green key's code in the kernel.
 * Voice Control is what SpringBoard does when Home is held (homevoice.c); it decides itself whether it may.
 * On the lock screen: screenshot, flashlight, mute and Voice Control only. SpringBoard refuses to open an app there as well.
 * A press that began with a dark screen has its own two choices, WinOffShort and WinOffLong; not in the file = those for the lit screen, as before.
 * There are only flashlight, mute and waking, and nothing: no app and no page opens from the dark, with a code or without.
 *
 * Screen: waking is the same call as turning off. SpringBoard itself does it for the power key: -[SBUIController lockFromSource:]
 * lights the lock screen when it is locked and dark, turns it off on a lit lock screen (an alarm that rings there: snooze or end, as
 * with the power key), and locks otherwise. Whether the screen was dark is looked at when the key goes down, so one press only does one of the two.
 *
 * Main thread only, no timer, no thread; nothing is read or done between two presses. Nothing is replaced in SpringBoard.
 * Any method missing or of another type, or a kernel without the key: off, and the page does not show its row. */
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include "leo_winkey.h"
#include "winkey_choice.h"
/* state 1 = this library knows WinOffShort and WinOffLong */
#define OFF_NOTIFY "org.htcleo.hd2settings.winoff"

typedef struct IONotificationPort *IONotificationPortRef;
typedef void (*InterestCallback)(void *, mach_port_t, uint32_t, void *);
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern CFMutableDictionaryRef IOServiceNameMatching(const char *);
extern mach_port_t IOServiceGetMatchingService(mach_port_t, CFDictionaryRef);
extern IONotificationPortRef IONotificationPortCreate(mach_port_t);
extern CFRunLoopSourceRef IONotificationPortGetRunLoopSource(IONotificationPortRef);
extern kern_return_t IOServiceAddInterestNotification(IONotificationPortRef, mach_port_t, const char *, InterestCallback, void *, mach_port_t *);
extern CFTypeRef IORegistryEntryCreateCFProperty(mach_port_t, CFStringRef, CFAllocatorRef, uint32_t);
extern kern_return_t IORegistryEntrySetCFProperties(mach_port_t, CFTypeRef);
extern kern_return_t IOObjectRelease(mach_port_t);

#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define TORCH_DOMAIN CFSTR("org.htcleo.flashlight")
extern void leo_voice_control(void);
extern int leo_code_locked(void);      /* passlock.c */
enum { LOCK_BUTTON = 0 };               /* -[SBUIController lockFromSource:] calls 0 "LOCK BUTTON" */

enum { SHOTS, SHOOT, AWAY, DARK, LOCKED, UI, LOCK, OPEN, COUNT };
static const struct { char kind; const char *cls, *sel, *types; } wants[COUNT] = {
    { '+', "SBScreenShotter", "sharedInstance", "@8@0:4" },
    { '-', "SBScreenShotter", "saveScreenshot:", "v12@0:4c8" },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4" },
    { '-', "SBAwayController", "isDimmed", "c8@0:4" },
    { '-', "SBAwayController", "isLocked", "c8@0:4" },
    { '+', "SBUIController", "sharedInstance", "@8@0:4" },
    { '-', "SBUIController", "lockFromSource:", "v12@0:4i8" },
    { '-', "SpringBoard", "launchApplicationWithIdentifier:suspended:", "c16@0:4@8c12" },
};
#define SEL_(i) sel_registerName(wants[i].sel)
#define SHARED(i) ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(wants[i].cls), SEL_(i))
#define YES_(o, i) ((((int (*)(id, SEL))objc_msgSend)((o), SEL_(i)) & 0xff) != 0)
#define DO_INT(o, i, n) ((void (*)(id, SEL, int))objc_msgSend)((o), SEL_(i), (n))

struct choice { int action; char app[128]; };
static struct choice press, hold;       /* of the press that is going on */
static int held, was_dark;            /* was_dark: the screen when the key went down */

static int number(CFStringRef name, CFStringRef domain)
{
    int n = 0;
    CFTypeRef v = CFPreferencesCopyAppValue(name, domain);

    if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n))
        n = 0;
    if (v)
        CFRelease(v);
    return n;
}

static void choose(struct choice *c, CFStringRef action, CFStringRef app)
{
    CFTypeRef v;

    c->action = number(action, HD2_DOMAIN);
    c->app[0] = 0;
    if (c->action != WIN_APP)
        return;
    v = CFPreferencesCopyAppValue(app, HD2_DOMAIN);
    if (v && CFGetTypeID(v) == CFStringGetTypeID() && !CFStringGetCString((CFStringRef)v, c->app, sizeof c->app, kCFStringEncodingUTF8))
        c->app[0] = 0;
    if (v)
        CFRelease(v);
}

/* for a press in the dark; an app may be chosen for the lit screen: here it is nothing */
static void choose_dark(struct choice *c, CFStringRef own, CFStringRef lit)
{
    CFTypeRef v = CFPreferencesCopyAppValue(own, HD2_DOMAIN);
    int action = number(v && CFGetTypeID(v) == CFNumberGetTypeID() ? own : lit, HD2_DOMAIN);

    if (v)
        CFRelease(v);
    c->app[0] = 0;
    c->action = action == WIN_SCREEN ? WIN_WAKE : action == WIN_FLASHLIGHT || action == WIN_MUTE || action == WIN_WAKE ? action : WIN_NONE;
}

static void tell(unsigned key, unsigned value)
{
    struct leo_winkey_set s = { LEO_WINKEY_VERSION, key, value };

    (void)sysctlbyname("kern.leowinkey", 0, 0, &s, sizeof s);
}

/* the service of the Flashlight app; on = the brightness chosen there */
static void flashlight(void)
{
    mach_port_t torch = IOServiceGetMatchingService(0, IOServiceNameMatching("leo-torch"));
    const void *key[2] = { CFSTR("level"), CFSTR("step") }, *value[2] = { 0, 0 };
    CFTypeRef now;
    CFDictionaryRef order;
    int level = 0, step = 0;

    if (!torch)
        return;
    now = IORegistryEntryCreateCFProperty(torch, (CFStringRef)key[0], 0, 0);
    if (now && CFGetTypeID(now) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)now, kCFNumberIntType, &level);
    if (now)
        CFRelease(now);
    if (level) {
        level = 0;
    } else {
        (void)CFPreferencesAppSynchronize(TORCH_DOMAIN);
        level = number((CFStringRef)key[0], TORCH_DOMAIN);
        step = number((CFStringRef)key[1], TORCH_DOMAIN);      /* the slider of the Flashlight page; an older kernel does not look at it */
        if (level < 1 || level > 3)
            level = 1;
    }
    value[0] = CFNumberCreate(0, kCFNumberIntType, &level);
    if (step >= 1 && step <= 23)
        value[1] = CFNumberCreate(0, kCFNumberIntType, &step);
    order = value[0] ? CFDictionaryCreate(0, key, value, value[1] ? 2 : 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : 0;
    if (order) {
        (void)IORegistryEntrySetCFProperties(torch, order);     /* battery too low: refused there, stays dark */
        CFRelease(order);
    }
    if (value[0])
        CFRelease(value[0]);
    if (value[1])
        CFRelease(value[1]);
    (void)IOObjectRelease(torch);
}

static void open_app(const char *name)
{
    id board = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("UIApplication"), sel_registerName("sharedApplication"));
    CFStringRef s = board && name[0] ? CFStringCreateWithCString(0, name, kCFStringEncodingUTF8) : 0;

    if (!s)
        return;
    (void)((int (*)(id, SEL, CFStringRef, int))objc_msgSend)(board, SEL_(OPEN), s, 0);
    CFRelease(s);
}

static void run(const struct choice *c)
{
    id away;

    if (c->action == WIN_FLASHLIGHT)
        flashlight();
    if (c->action == WIN_MUTE)
        tell(LEO_WINKEY_RINGER, 0);
    if (c->action <= WIN_NONE || c->action >= WIN_END || c->action == WIN_FLASHLIGHT || c->action == WIN_MUTE)
        return;
    away = SHARED(AWAY);
    if (!away)
        return;
    if (c->action == WIN_WAKE || c->action == WIN_LOCK || c->action == WIN_SCREEN) {
        int dark = YES_(away, DARK);

        if (dark == was_dark && (dark ? c->action != WIN_LOCK && YES_(away, LOCKED) : c->action != WIN_WAKE))
            DO_INT(SHARED(UI), LOCK, LOCK_BUTTON);
        return;
    }
    if (YES_(away, DARK))
        return;
    if (c->action == WIN_SCREENSHOT) {
        DO_INT(SHARED(SHOTS), SHOOT, 1);
        return;
    }
    if (c->action == WIN_VOICE_CONTROL) {
        leo_voice_control();
        return;
    }
    if (YES_(away, LOCKED) || leo_code_locked())
        return;
    switch (c->action) {
    case WIN_MEMOS: open_app(WIN_MEMOS_ID); break;
    case WIN_CAMERA: open_app(WIN_CAMERA_ID); break;
    case WIN_APP: open_app(c->app); break;
    }
}

static void heard(void *ref, mach_port_t from, uint32_t type, void *argument)
{
    (void)ref, (void)from, (void)argument;
    if (type == LEO_WINKEY_DOWN) {
        (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
        was_dark = SHARED(AWAY) && YES_(SHARED(AWAY), DARK);
        if (was_dark) {
            choose_dark(&press, CFSTR("WinOffShort"), CFSTR("WinShort"));
            choose_dark(&hold, CFSTR("WinOffLong"), CFSTR("WinLong"));
        } else {
            choose(&press, CFSTR("WinShort"), CFSTR("WinShortApp"));
            choose(&hold, CFSTR("WinLong"), CFSTR("WinLongApp"));
        }
        held = 0;
        if (hold.action == WIN_NONE) {
            run(&press);
            press.action = WIN_NONE;
        }
    } else if (type == LEO_WINKEY_HELD) {
        held = 1;
        run(&hold);
    } else if (type == LEO_WINKEY_UP) {
        if (!held)
            run(&press);
        press.action = hold.action = WIN_NONE;
    }
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    const void *key = CFSTR("LeoButtons"), *value = kCFBooleanTrue;
    size_t size = sizeof(struct leo_winkey_state);
    struct leo_winkey_state state;
    CFMutableDictionaryRef match;
    CFDictionaryRef property;
    IONotificationPortRef port;
    mach_port_t service, interest;
    int i, token;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++ || sysctlbyname("kern.leowinkey", &state, &size, 0, 0) || size != sizeof state || state.version != LEO_WINKEY_VERSION)
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(wants[i].cls);
        Method m = !k ? 0 : wants[i].kind == '+' ? class_getClassMethod(k, SEL_(i)) : class_getInstanceMethod(k, SEL_(i));
        const char *types = m ? method_getTypeEncoding(m) : 0;

        if (!types || strcmp(types, wants[i].types))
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
    CFRunLoopAddSource(CFRunLoopGetMain(), IONotificationPortGetRunLoopSource(port), kCFRunLoopCommonModes);
    if (!IOServiceAddInterestNotification(port, service, "IOGeneralInterest", heard, 0, &interest)) {
        tell(LEO_WINKEY_LISTEN, 1);
        if (!notify_register_check(SCREEN_NOTIFY, &token))
            (void)notify_set_state(token, 1);
        if (!notify_register_check(OFF_NOTIFY, &token))
            (void)notify_set_state(token, 1);
    }
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &press, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
