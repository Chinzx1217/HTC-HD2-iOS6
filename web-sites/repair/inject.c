/* inject.c   Safari only: repair\css.js + base.js + page.js run in every page before the page's own scripts (part of leo-tls.dylib).
 * WebKit tells Safari's TabDocument when a page gets its script world; right after Apple's own lines for that, ours run, in the page itself and with no
 * more rights than the page. Only the outermost page of a tab. Off: LeoWebRepairOff = YES in com.apple.mobilesafari.plist, read when Safari starts. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include "repair.inc"

static IMP apples;
static CFStringRef script;

static void did_clear(id self, SEL cmd, id view, id window, id frame)
{
	((void (*)(id, SEL, id, id, id))apples)(self, cmd, view, window, frame);
	if (!window || !frame || ((id (*)(id, SEL))objc_msgSend)(frame, sel_registerName("parentFrame"))) return;
	(void)((id (*)(id, SEL, CFStringRef))objc_msgSend)(window, sel_registerName("evaluateWebScript:"), script);
}

__attribute__((constructor)) static void start_repair(void)
{
	Class k = objc_getClass("TabDocument");
	Method m = k ? class_getInstanceMethod(k, sel_registerName("webView:didClearWindowObject:forFrame:")) : 0;
	Boolean there = 0;
	if (!m || CFPreferencesGetAppBooleanValue(CFSTR("LeoWebRepairOff"), kCFPreferencesCurrentApplication, &there)) return;
	script = CFStringCreateWithBytesNoCopy(0, repair_js, sizeof repair_js - 1, kCFStringEncodingASCII, 0, kCFAllocatorNull);
	if (script) apples = method_setImplementation(m, (IMP)did_clear);
}
