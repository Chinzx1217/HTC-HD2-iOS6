/* "Voice Control" of Settings > HTC HD2: hold Home for it, or not.
 * Linked into leo-search.dylib (SpringBoard) beside winkey.c.
 *
 * On (nothing in the file = on): everything is Apple's.
 * Off: -[SBVoiceControlController handleHomeButtonHeld] comes back at once, so holding Home opens nothing and nobody asks
 * for voiced. Around it SpringBoard goes on as always: the hold is used up, letting go is no press. A press and a double press
 * never come through here. SpringBoard's listener for new names and songs, which talks to voiced as well, is stopped with
 * SpringBoard's own +unregisterForAlerts, the way it does it when Siri takes over. A voiced that still runs ends by itself
 * (10 s without work); it is never killed here.
 * The button of a wired headset is not touched.
 *
 * The page finds the switch by the notify state VOICE_NOTIFY = 1; it is there only while this code runs. After a change
 * the page posts the same name. Main thread only, no timer.
 * Any method missing, inherited or of another type: off, SpringBoard stays as Apple made it and the page shows no switch. */
#include <CoreFoundation/CoreFoundation.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include "winkey_choice.h"

#define VOICE_DOMAIN CFSTR("org.htcleo.hd2settings")
enum { HELD_HOME, LISTEN, DEAF, SHARED_ONE, VOICES };
static const struct { char kind; const char *cls, *sel, *types; } voice[VOICES] = {
    { '-', "SBVoiceControlController", "handleHomeButtonHeld", "c8@0:4" },
    { '+', "SBVoiceControlAlert", "registerForAlerts", "v8@0:4" },
    { '+', "SBVoiceControlAlert", "unregisterForAlerts", "v8@0:4" },
    { '+', "SBVoiceControlController", "sharedInstance", "@8@0:4" },
};
static IMP apple[VOICES];
static int listening;                   /* SpringBoard's listener for names and songs runs */

#define CLASS_(i) ((id)objc_getClass(voice[i].cls))
#define NAME_(i) sel_registerName(voice[i].sel)

static int wanted(void)
{
    Boolean there = 0, on;

    (void)CFPreferencesAppSynchronize(VOICE_DOMAIN);
    on = CFPreferencesGetAppBooleanValue(CFSTR(VOICE_KEY), VOICE_DOMAIN, &there);
    return !there || on;
}

/* for the Windows key: as if Home were held, whatever the switch says */
void leo_voice_control(void)
{
    if (apple[HELD_HOME])
        (void)((int (*)(id, SEL))apple[HELD_HOME])(((id (*)(id, SEL))objc_msgSend)(CLASS_(SHARED_ONE), NAME_(SHARED_ONE)), NAME_(HELD_HOME));
}

static int home_held(id self, SEL name)
{
    return wanted() ? ((int (*)(id, SEL))apple[HELD_HOME])(self, name) : 0;
}

static void listen_(id self, SEL name)
{
    if (!wanted())
        return;
    listening = 1;
    ((void (*)(id, SEL))apple[LISTEN])(self, name);
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    int on = wanted();

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (on && !listening) {
        listen_(CLASS_(LISTEN), NAME_(LISTEN));
    } else if (!on && listening) {
        listening = 0;
        ((void (*)(id, SEL))apple[DEAF])(CLASS_(DEAF), NAME_(DEAF));
    }
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;
    Method m[VOICES];
    int i, token;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++)
        return;
    for (i = 0; i < VOICES; i++) {
        Class k = (Class)objc_getClass(voice[i].cls), up = k ? class_getSuperclass(k) : 0;
        int plus = voice[i].kind == '+';
        const char *types;

        m[i] = !k ? 0 : plus ? class_getClassMethod(k, NAME_(i)) : class_getInstanceMethod(k, NAME_(i));
        types = m[i] ? method_getTypeEncoding(m[i]) : 0;
        if (!types || strcmp(types, voice[i].types) ||
            (i <= LISTEN && (plus ? class_getClassMethod(up, NAME_(i)) : class_getInstanceMethod(up, NAME_(i))) == m[i]))
            return;
    }
    if (notify_register_check(VOICE_NOTIFY, &token))
        return;
    for (i = 0; i < VOICES; i++)
        apple[i] = method_getImplementation(m[i]);
    method_setImplementation(m[HELD_HOME], (IMP)home_held);
    method_setImplementation(m[LISTEN], (IMP)listen_);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &listening, changed, CFSTR(VOICE_NOTIFY), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    (void)notify_set_state(token, 1);
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &listening, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"),
        0, CFNotificationSuspensionBehaviorDeliverImmediately);
}
