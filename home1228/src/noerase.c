/* Nothing on this port erases the phone. For leo-search.dylib in SpringBoard. In lib5, with two log lines; not run yet (28 Dec 2026).
 *
 * Settings > General > Reset > "Erase All Content and Settings":
 *   Settings -[ResetPrefController eraseSettingsAndContent:] (1f4ad) -> _resetWithMode: 3 (5 with FastDataReset) -> SBDataReset
 *   -> SpringBoard _SBXXDataReset: [[SBResetManager sharedInstance] setMode:n], beginReset (693de).
 * Ten wrong codes: -[SpringBoard wipeDeviceNow] (76f5) -> the same two calls with mode 4; passlock.c of "home" stops that one earlier, without an alert.
 * Modes 3 to 6 then close the screen, ask CommCenter to erase the baseband settings (bc008, the only call of that kind in SpringBoard) and start
 * Apple's eraser. Here -beginReset stops before all of it. Modes 1 "Reset All Settings" and 2 "Reset Network Settings" go to Apple's code as before.
 *
 * Works without the extras switched on and also in a start without the extras after a crash. No timer, no setting. Main thread. */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include <syslog.h>

extern CFTypeRef CFUserNotificationCreate(CFAllocatorRef, double, unsigned long, int *, CFDictionaryRef);
extern const CFStringRef kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey, kCFUserNotificationDefaultButtonTitleKey;

static void (*apple_begin)(id, SEL);
static Ivar mode_place;

/* CFUserNotificationCreate only sends (mach_msg 31116dc8+402: send, 0.1 s at most) and never waits for the answer, so the main thread could call it too */
static void tell(void *unused)
{
    /* title, text, button: English, simplified and traditional Chinese, Japanese */
    static const char *const text[4][3] = {
        { "Not Available", "iOS on this HTC HD2 cannot erase all content and settings. Nothing was deleted.", "OK" },
        { "无法使用", "这台 HTC HD2 上的 iOS 不能抹掉所有内容和设置。没有删除任何东西。", "好" },
        { "無法使用", "這台 HTC HD2 上的 iOS 不能清除所有內容和設定。沒有刪除任何東西。", "好" },
        { "利用できません", "このHTC HD2のiOSでは、すべてのコンテンツと設定を消去できません。何も削除されていません。", "OK" },
    };
    CFArrayRef all = CFLocaleCopyPreferredLanguages();
    CFStringRef first = all && CFArrayGetCount(all) > 0 ? (CFStringRef)CFArrayGetValueAtIndex(all, 0) : 0;
    int language = !first ? 0 : CFStringHasPrefix(first, CFSTR("zh-Hant")) || CFStringHasPrefix(first, CFSTR("zh-TW")) || CFStringHasPrefix(first, CFSTR("zh-HK")) ? 2 :
        CFStringHasPrefix(first, CFSTR("zh")) ? 1 : CFStringHasPrefix(first, CFSTR("ja")) ? 3 : 0, i, error = 0;
    const CFStringRef keys[3] = { kCFUserNotificationAlertHeaderKey, kCFUserNotificationAlertMessageKey, kCFUserNotificationDefaultButtonTitleKey };
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFTypeRef alert;

    (void)unused;
    for (i = 0; d && i < 3; i++) {
        CFStringRef s = CFStringCreateWithCString(0, text[language][i], kCFStringEncodingUTF8);

        if (s) {
            CFDictionarySetValue(d, keys[i], s);
            CFRelease(s);
        }
    }
    alert = d ? CFUserNotificationCreate(0, 0, 3 /* plain, no icon */, &error, d) : 0;
    if (alert)
        CFRelease(alert);               /* it stays on the screen until OK */
    if (d)
        CFRelease(d);
    if (all)
        CFRelease(all);
}

static void begin(id self, SEL name)
{
    int *mode = (int *)((char *)self + ivar_getOffset(mode_place));

    if (*mode == 1 || *mode == 2) {
        apple_begin(self, name);
        return;
    }
    syslog(LOG_ERR, "leo-search: erase of all content refused, mode %d", *mode);
    *mode = 0;
    dispatch_async_f(dispatch_get_global_queue(0, 0), 0, tell);
}

static Method place(const char *cls, const char *sel, const char *types)
{
    Class k = (Class)objc_getClass(cls);
    Method m = k ? class_getInstanceMethod(k, sel_registerName(sel)) : 0;
    const char *t = m ? method_getTypeEncoding(m) : 0;

    return t && !strcmp(t, types) ? m : 0;
}

__attribute__((constructor)) static void start(void)
{
    Method reset = place("SBResetManager", "beginReset", "v8@0:4");
    const char *t;

    mode_place = reset ? class_getInstanceVariable((Class)objc_getClass("SBResetManager"), "_mode") : 0;
    t = mode_place ? ivar_getTypeEncoding(mode_place) : 0;
    if (t && !strcmp(t, "i")) {
        apple_begin = (void (*)(id, SEL))method_getImplementation(reset);
        (void)method_setImplementation(reset, (IMP)begin);
    }
    syslog(LOG_NOTICE, "leo-search: erase of all content %s", apple_begin ? "off" : "NOT FOUND");
}
