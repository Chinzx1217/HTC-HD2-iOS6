/* The X of the home screen for apps that belong to the system: it hides them, nothing is deleted. Linked into leo-search.dylib.
 *
 * Apps from an .ipa file lie in /var/mobile/Applications, SpringBoard calls them "user" apps and Apple's own X, question and removal work for
 * them. This file does not touch those. Apps in /Applications (Apple's and the port's) are "system" apps and have no X.
 * With the switch on they get one, except the ones in never[]. The question says "hide". After it Apple's own code runs: the icon shrinks away,
 * an empty folder goes, the order is saved (0xaa258, 0xa9f9c). Its last step, -completeUninstall, is the one that would remove the app: for a
 * system app it is left out here, always. (installd refuses system apps too.)
 * A hidden app is an entry in HiddenApps, and -[SBIconModel isIconVisible:] says NO for it, also after a restart.
 *
 * Domain org.htcleo.hd2settings, EXTRAS_CHANGED after a change (extras_choice.h):
 *   HideApps    0 1, not there = 0. Off: Apple's look, every hidden app is back; the list is kept
 *   HiddenApps  dictionary, identifier of the app -> its name when it was hidden. The page takes an entry out to bring the app back;
 *               it comes to the first free place, not to its old one
 * Off = no method replaced; they are replaced when it is switched on for the first time. After a crash of SpringBoard one start runs without.
 * Main thread only, no timer. If one method is missing or of another type nothing is replaced. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include "extras_choice.h"

extern int extras_held(void);   /* extras.c: 1 = this start runs without the extras. Right also when it is asked before the constructor there */

enum { CAN, REMOVE, FINISH, VISIBLE,                            /* replaced */
       TITLE, BODY, CONFIRM, CANCEL,                            /* of SBIcon; SBApplicationIcon gets its own */
       IS_APP, APP, SYSTEM, IDENT, NAME, ICONS, MODEL, ICON, ADD, APPS, FIND, TELL, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Class owner; Method method; } need[COUNT] = {
    { '-', "SBIconController", "canUninstallIcon:", "c12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconController", "uninstallIcon:animate:", "v16@0:4@8c12", 0, 0, 0, 0 },
    { '-', "SBApplicationIcon", "completeUninstall", "v8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconModel", "isIconVisible:", "c12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIcon", "uninstallAlertTitle", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "uninstallAlertBody", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "uninstallAlertConfirmTitle", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "uninstallAlertCancelTitle", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "isApplicationIcon", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplicationIcon", "application", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplication", "isSystemApplication", "c8@0:4", 0, 0, 0, 0 },
    { '-', "SBIcon", "leafIdentifier", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplicationIcon", "displayName", "@8@0:4", 0, 0, 0, 0 },
    { '+', "SBIconController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconController", "model", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBIconModel", "leafIconForIdentifier:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconModel", "addIconForApplication:", "v12@0:4@8", 0, 0, 0, 0 },
    { '+', "SBApplicationController", "sharedInstance", "@8@0:4", 0, 0, 0, 0 },
    { '-', "SBApplicationController", "applicationWithDisplayIdentifier:", "@12@0:4@8", 0, 0, 0, 0 },
    { '-', "SBIconModel", "_postIconVisibilityChangedNotificationShowing:hiding:", "v16@0:4@8@12", 0, 0, 0, 0 },
};
#define HD2_DOMAIN CFSTR("org.htcleo.hd2settings")
#define GET(i, o) ((id (*)(id, SEL))objc_msgSend)((o), need[i].name)
#define GET1(i, o, a) ((id (*)(id, SEL, id))objc_msgSend)((o), need[i].name, (a))
#define IS(i, o) ((((int (*)(id, SEL))objc_msgSend)((o), need[i].name) & 0xff) != 0)
#define SHARED(i) GET(i, (id)need[i].owner)

static int on;
static CFDictionaryRef hidden;          /* HiddenApps, 0 = none */

/* Phone; Settings, with the page HTC HD2 in it, the only way back; Cydia has its own switch on that page */
static int never(CFStringRef ident)
{
    return CFEqual(ident, CFSTR("com.apple.mobilephone")) || CFEqual(ident, CFSTR("com.apple.Preferences")) || CFEqual(ident, CFSTR("com.saurik.Cydia"));
}

static int out_of_sight(CFDictionaryRef list, CFStringRef ident)
{
    return list && ident && !never(ident) && CFDictionaryContainsKey(list, ident);
}

static int system_app(id icon)
{
    id app = icon && IS(IS_APP, icon) ? GET(APP, icon) : 0;

    return app && IS(SYSTEM, app);
}

static int can_hide(id icon)
{
    CFStringRef ident = on && system_app(icon) ? (CFStringRef)GET(IDENT, icon) : 0;

    return ident && !never(ident);
}

/* ---- words ---- */
static CFStringRef words(int which)
{
    static int language = -1;           /* SpringBoard starts again with another language */
    /* title, text, yes, no: English, simplified and traditional Chinese, Japanese */
    static const char *const text[4][4] = {
        { "Hide \xE2\x80\x9C%@\xE2\x80\x9D", "\xE2\x80\x9C%@\xE2\x80\x9D will disappear from the home screen. Nothing is deleted. To bring it back, go to Settings > HTC HD2 > Extras.",
          "Hide", "Cancel" },
        { "隐藏“%@”", "“%@”会从主屏幕消失，但不会删除任何东西。要让它回来，请到“设置”>“HTC HD2”>“额外功能”。", "隐藏", "取消" },
        { "隱藏“%@”", "“%@”會從主畫面消失，但不會刪除任何東西。要讓它回來，請到“設定”>“HTC HD2”>“額外功能”。", "隱藏", "取消" },
        { "“%@”を隠す", "“%@”はホーム画面から消えますが、何も削除されません。元に戻すには、“設定”>“HTC HD2”>“追加機能”を開いてください。", "隠す", "キャンセル" },
    };

    if (language < 0) {
        CFArrayRef all = CFLocaleCopyPreferredLanguages();
        CFStringRef first = all && CFArrayGetCount(all) > 0 ? (CFStringRef)CFArrayGetValueAtIndex(all, 0) : 0;

        language = !first ? 0 : CFStringHasPrefix(first, CFSTR("zh-Hant")) || CFStringHasPrefix(first, CFSTR("zh-TW")) || CFStringHasPrefix(first, CFSTR("zh-HK")) ? 2 :
            CFStringHasPrefix(first, CFSTR("zh")) ? 1 : CFStringHasPrefix(first, CFSTR("ja")) ? 3 : 0;
        if (all)
            CFRelease(all);
    }
    return CFStringCreateWithCString(0, text[language][which], kCFStringEncodingUTF8);
}

static id say(id self, SEL name, int which)
{
    CFStringRef form, app, all;

    if (!can_hide(self))
        return ((id (*)(id, SEL))need[TITLE + which].imp)(self, name);
    form = words(which);
    app = (CFStringRef)GET(NAME, self);
    if (!form)
        return (id)CFSTR("");
    all = which < 2 ? CFStringCreateWithFormat(0, 0, form, app ? app : CFSTR("")) : CFRetain(form);
    CFRelease(form);
    return ((id (*)(id, SEL))objc_msgSend)((id)all, sel_registerName("autorelease"));
}
static id say_title(id self, SEL name) { return say(self, name, 0); }
static id say_body(id self, SEL name) { return say(self, name, 1); }
static id say_yes(id self, SEL name) { return say(self, name, 2); }
static id say_no(id self, SEL name) { return say(self, name, 3); }

/* ---- the list ---- */
static void read_choices(void)
{
    CFTypeRef v;
    int n = 0;

    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    v = CFPreferencesCopyAppValue(CFSTR(X_HIDE), HD2_DOMAIN);
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID())
        n = CFBooleanGetValue((CFBooleanRef)v);
    else if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &n);
    if (v)
        CFRelease(v);
    on = n == 1;
    v = CFPreferencesCopyAppValue(CFSTR(X_HIDDEN), HD2_DOMAIN);
    if (v && CFGetTypeID(v) != CFDictionaryGetTypeID()) {
        CFRelease(v);
        v = 0;
    }
    if (hidden)
        CFRelease(hidden);
    hidden = (CFDictionaryRef)v;
}

static void remember(CFStringRef ident, CFStringRef name)
{
    CFMutableDictionaryRef list;
    int was = on;

    read_choices();                     /* what the page wrote last */
    on = was;
    list = hidden ? CFDictionaryCreateMutableCopy(0, 0, hidden) :
        CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!list)
        return;
    CFDictionarySetValue(list, ident, name ? name : ident);
    CFPreferencesSetAppValue(CFSTR(X_HIDDEN), list, HD2_DOMAIN);
    (void)CFPreferencesAppSynchronize(HD2_DOMAIN);
    if (hidden)
        CFRelease(hidden);
    hidden = list;
}

/* ---- the methods ---- */
static int can_remove(id self, SEL name, id icon)
{
    return ((int (*)(id, SEL, id))need[CAN].imp)(self, name, icon) & 0xff ? 1 : can_hide(icon);
}

static void remove_icon(id self, SEL name, id icon, int animate)
{
    if (system_app(icon)) {
        if (!can_hide(icon))
            return;                     /* switched off while the question was open */
        remember((CFStringRef)GET(IDENT, icon), (CFStringRef)GET(NAME, icon));
    }
    ((void (*)(id, SEL, id, int))need[REMOVE].imp)(self, name, icon, animate);
}

static void finish(id self, SEL name)
{
    if (!system_app(self))              /* a system app is never removed */
        ((void (*)(id, SEL))need[FINISH].imp)(self, name);
}

static int visible(id self, SEL name, id icon)
{
    if (on && hidden && icon && IS(IS_APP, icon) && out_of_sight(hidden, (CFStringRef)GET(IDENT, icon)) && system_app(icon))
        return 0;
    return ((int (*)(id, SEL, id))need[VISIBLE].imp)(self, name, icon);
}

static void hook(void)
{
    static const IMP says[4] = { (IMP)say_title, (IMP)say_body, (IMP)say_yes, (IMP)say_no };
    static int done;
    int i;

    if (!on || done++)
        return;
    (void)method_setImplementation(need[FINISH].method, (IMP)finish);           /* first: from here on no system app can be removed */
    for (i = 0; i < 4; i++)             /* user apps and web clips have their own words */
        (void)class_addMethod(need[FINISH].owner, need[TITLE + i].name, says[i], need[TITLE + i].types);
    (void)method_setImplementation(need[VISIBLE].method, (IMP)visible);
    (void)method_setImplementation(need[REMOVE].method, (IMP)remove_icon);
    (void)method_setImplementation(need[CAN].method, (IMP)can_remove);
}

/* ---- the page changed something ---- */
static void collect(CFDictionaryRef from, CFDictionaryRef other, id model, CFMutableSetRef to, int make)
{
    CFIndex n = from ? CFDictionaryGetCount(from) : 0, i;
    const void *keys[128];

    if (n <= 0 || n > 128)              /* there are not so many apps */
        return;
    CFDictionaryGetKeysAndValues(from, keys, 0);
    for (i = 0; i < n; i++) {
        CFStringRef ident = (CFStringRef)keys[i];
        id icon, app;

        if (CFGetTypeID(ident) != CFStringGetTypeID() || never(ident) || out_of_sight(other, ident))
            continue;
        icon = GET1(ICON, model, (id)ident);
        if (!icon && make && (app = GET1(FIND, SHARED(APPS), (id)ident)) && IS(SYSTEM, app)) {
            ((void (*)(id, SEL, id))objc_msgSend)(model, need[ADD].name, app);  /* its icon went when it was hidden */
            icon = GET1(ICON, model, (id)ident);
        }
        if (icon && system_app(icon) && (!make || ((int (*)(id, SEL, id))objc_msgSend)(model, need[VISIBLE].name, icon) & 0xff))
            CFSetAddValue(to, icon);
    }
}

static void changed(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    CFDictionaryRef old = on && hidden ? (CFDictionaryRef)CFRetain(hidden) : 0, now;
    CFMutableSetRef show = CFSetCreateMutable(0, 0, &kCFTypeSetCallBacks), hide = CFSetCreateMutable(0, 0, &kCFTypeSetCallBacks);
    id icons = SHARED(ICONS), model = icons ? GET(MODEL, icons) : 0;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    read_choices();
    hook();
    now = on ? hidden : 0;
    if (model && show && hide) {
        collect(old, now, model, show, 1);
        collect(now, old, model, hide, 0);
        if (CFSetGetCount(show) || CFSetGetCount(hide))         /* what SpringBoard does itself when restrictions change */
            ((void (*)(id, SEL, id, id))objc_msgSend)(model, need[TELL].name, (id)show, (id)hide);
    }
    if (show)
        CFRelease(show);
    if (hide)
        CFRelease(hide);
    if (old)
        CFRelease(old);
}

/* ---- start ---- */
static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int done;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (!done++)
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &on, changed, CFSTR(EXTRAS_CHANGED), 0,
            CFNotificationSuspensionBehaviorDeliverImmediately);
}

/* before the first icon is made, so a hidden app is never seen */
__attribute__((constructor)) static void start(void)
{
    int i;

    if (extras_held())
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].owner = k;
        need[i].name = sel_registerName(need[i].sel);
        need[i].method = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, need[i].name) : class_getInstanceMethod(k, need[i].name);
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        if (!types || strcmp(types, need[i].types))
            return;
        need[i].imp = method_getImplementation(need[i].method);
    }
    read_choices();
    hook();
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &hidden, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
