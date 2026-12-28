/* Respring (Settings > HTC HD2 > Extras asks first, then posts RESPRING_NOW). Linked into leo-search.dylib (SpringBoard 10B500).
 *
 * The end is Apple's own: -[SpringBoard relaunchSpringBoard] (0xa954, used after a change of the language) ends the apps, and at the latest after 4 seconds
 *   saves what is open and calls exit(0) (0x244b8). Should it hang there: _exit(0) after 20 s. Not during a call. kern.leocheck does not count an end with 0 as a crash.
 * The kernel leaves our library out after three ends in a row within a minute of the start, whatever the reason. So nothing is offered in the first
 *   OLD_ENOUGH seconds: an end after that sets the kernel's count to 0.
 * The wheel: nothing of SpringBoard is on the screen between its end and its new start, so another program draws it, leo-respring (../respring). It is
 *   told to go by the new SpringBoard as soon as the lock screen stands there, and goes by itself after 45 s. Without the program the screen is black.
 * Works in a start after a crash too. In normal use: one timer once after the start, nothing else. Main thread. */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <notify.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <spawn.h>
#include <string.h>
#include <sys/wait.h>
#include <syslog.h>
#include <unistd.h>

#define RESPRING_READY "org.htcleo.hd2settings.respringready"   /* state 0 = not here, 1 = not yet, 2 = now */
#define RESPRING_NOW "org.htcleo.hd2settings.respring"
#define RESPRING_DONE "org.htcleo.respring.done"                 /* to leo-respring: the lock screen is there */
#define PROGRAM "/usr/local/libexec/leo-respring"
#define MARK "/tmp/leo-respring"                                 /* this start comes from here */
#define OLD_ENOUGH 65                                            /* the kernel: 60 */

enum { END, END_NOW, AWAY, LOCKED, PHONE, CALL, COUNT };
static const struct { char kind; const char *cls, *sel, *types; } wants[COUNT] = {
    { '-', "SpringBoard", "relaunchSpringBoard", "v8@0:4" },
    { '-', "SpringBoard", "_relaunchSpringBoardNow", "v8@0:4" },
    { '+', "SBAwayController", "sharedAwayController", "@8@0:4" },
    { '-', "SBAwayController", "isLocked", "c8@0:4" },
    { '+', "SBTelephonyManager", "sharedTelephonyManager", "@8@0:4" },
    { '-', "SBTelephonyManager", "inCall", "c8@0:4" },
};
static int token, old_enough, busy, looks, begun;

static int there(int i)
{
    Class k = (Class)objc_getClass(wants[i].cls);
    SEL s = sel_registerName(wants[i].sel);
    Method m = !k ? 0 : wants[i].kind == '+' ? class_getClassMethod(k, s) : class_getInstanceMethod(k, s);
    const char *types = m ? method_getTypeEncoding(m) : 0;

    return types && !strcmp(types, wants[i].types);
}

static void say_state(int n)
{
    (void)notify_set_state(token, (unsigned long long)n);
    (void)notify_post(RESPRING_READY);
}

/* in every mode: a finger on the screen must not hold it up */
static CFRunLoopTimerRef after(double wait, double again, CFRunLoopTimerCallBack f)
{
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + wait, again, 0, 0, f, 0);

    if (t) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopCommonModes);
        CFRelease(t);
    }
    return t;
}

static void send(int i)
{
    id app = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("UIApplication"), sel_registerName("sharedApplication"));

    if (app)
        ((void (*)(id, SEL))objc_msgSend)(app, sel_registerName(wants[i].sel));
}

/* 1 = yes */
static int is(int shared, int what)
{
    id one = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(wants[shared].cls), sel_registerName(wants[shared].sel));

    return one && (((int (*)(id, SEL))objc_msgSend)(one, sel_registerName(wants[what].sel)) & 0xff);
}

/* not on the main thread: that one may hang in Apple's last work. 0 = a wanted end */
static void last(void *unused) { (void)unused; _exit(0); }

static void still_here(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    syslog(LOG_ERR, "leo-search: respring: still running, ended now");
    send(END_NOW);
}

static void end(CFRunLoopTimerRef t, void *info)
{
    int f = open(MARK, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    (void)t, (void)info;
    if (f >= 0)
        (void)close(f);
    (void)after(12, 0, still_here);
    dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 20LL * 1000000000), dispatch_get_global_queue(0, 0), 0, last);
    send(END);
}

/* its own group, or launchd ends it together with SpringBoard; an empty environment, or our library is put into it too */
static int wheel(void)
{
    char *arguments[] = { (char *)PROGRAM, 0 }, *environment[] = { 0 };
    posix_spawnattr_t a;
    int bad, pid = 0;

    if (posix_spawnattr_init(&a))
        return -1;
    (void)posix_spawnattr_setpgroup(&a, 0);
    (void)posix_spawnattr_setflags(&a, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_CLOEXEC_DEFAULT);
    bad = posix_spawn(&pid, PROGRAM, 0, &a, arguments, environment);
    (void)posix_spawnattr_destroy(&a);
    return bad;
}

static void asked(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    int bad;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (!old_enough || busy)
        return;
    if (is(PHONE, CALL)) {
        syslog(LOG_NOTICE, "leo-search: respring refused, a call is on");
        return;
    }
    busy = 1;
    say_state(1);
    bad = wheel();
    syslog(LOG_NOTICE, "leo-search: respring asked, wheel %d", bad);
    (void)after(bad ? 0.1 : 1, 0, end);         /* the wheel first, then what lies under it goes */
}

static void now_old(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    old_enough = 1;
    if (!busy)
        say_state(2);
}

/* the first look comes when the main thread is free, that is after the first picture; the second one half a second later */
static void lock_there(CFRunLoopTimerRef t, void *info)
{
    (void)info;
    if (++looks < 2 || (!is(AWAY, LOCKED) && looks < 20))
        return;
    CFRunLoopTimerInvalidate(t);
    (void)notify_post(RESPRING_DONE);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (begun++)
        return;
    if (!access(MARK, F_OK)) {
        (void)unlink(MARK);
        (void)after(0.5, 0.5, lock_there);
    }
    if (notify_register_check(RESPRING_READY, &token))
        return;
    say_state(1);
    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), &busy, asked, CFSTR(RESPRING_NOW), 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    (void)after(OLD_ENOUGH, 0, now_old);
}

__attribute__((constructor)) static void start(void)
{
    int i;

    for (i = 0; i < COUNT; i++)
        if (!there(i))
            return;
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &begun, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
