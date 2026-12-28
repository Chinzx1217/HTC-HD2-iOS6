/* needle_test.c   the order of things in needle.inc: first heading, notice, timer. A clock of its own, nothing of iOS. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
typedef void *id, *SEL, *Class, *Method, *Ivar, *IMP; typedef const void *CFTypeRef, *CFStringRef;
typedef struct T { double at; void (*f)(struct T *, void *); void *info; int on; } *CFRunLoopTimerRef;
typedef void *CFMutableArrayRef, *CFNumberRef;
typedef struct { long v; void *info; void *a, *b, *c; } CFRunLoopTimerContext;
typedef struct { uint32_t numer, denom; } mach_timebase_info_data_t;
static double clk = 100;
static struct T *list[64]; static int count;
static void mach_timebase_info(mach_timebase_info_data_t *b) { b->numer = b->denom = 1; }
static uint64_t mach_absolute_time(void) { return (uint64_t)(clk * 1e9); }
static double CFAbsoluteTimeGetCurrent(void) { return clk + 5e8; }
static CFRunLoopTimerRef CFRunLoopTimerCreate(void *a, double at, double i, int f, int o, void (*g)(CFRunLoopTimerRef, void *), CFRunLoopTimerContext *c)
{ (void)a, (void)i, (void)f, (void)o; CFRunLoopTimerRef t = calloc(1, sizeof *t); t->at = at - 5e8, t->f = g, t->info = c->info; return t; }
static void *CFRunLoopGetMain(void) { return 0; }
static void CFRunLoopAddTimer(void *l, CFRunLoopTimerRef t, int m) { (void)l, (void)m; t->on = 1; list[count++] = t; }
static void CFRunLoopTimerInvalidate(CFRunLoopTimerRef t) { t->on = 0; }
static void CFRelease(CFTypeRef o) { (void)o; } static CFTypeRef CFRetain(CFTypeRef o) { return o; }
#define kCFRunLoopCommonModes 0
#define kCFTypeArrayCallBacks callbacks
#define kCFNumberDoubleType 13
static int callbacks;
static CFMutableArrayRef CFArrayCreateMutable(void *a, int n, void *c) { (void)a, (void)n, (void)c; return 0; }     /* -> the plain way */
static void CFArrayAppendValue(void *a, void *b) { (void)a, (void)b; }
static CFNumberRef CFNumberCreate(void *a, int t, void *v) { (void)a, (void)t, (void)v; return 0; }
#define CFSTR(s) s
#define SEL_(n) ((SEL)(n))
static int may = 1;
static int64_t message(void) { return may; }
static void *objc_msgSend = (void *)message;
#define ID(o, n) ((id)0)
static int is_a(id o, const char *n) { (void)o, (void)n; return 0; }
static Class objc_getClass(const char *n) { return (Class)n; }
static Method class_getInstanceMethod(Class c, SEL s) { (void)c; return s; }
static Ivar class_getInstanceVariable(Class c, const char *n) { (void)c; return (Ivar)n; }
static ptrdiff_t ivar_getOffset(Ivar v) { (void)v; return 0; }
static void notice_real(id s, SEL q, signed char on, signed char an);
static void show_real(id s, SEL q, signed char an);
static void set_real(id s, SEL q, double h, signed char an) { (void)s, (void)q, (void)h, (void)an; }
static IMP method_getImplementation(Method m)
{ return !strcmp(m, "setUncalibrated:animated:") ? (IMP)notice_real : !strcmp(m, "updateHeadingDisplayAnimated:") ? (IMP)show_real : (IMP)set_real; }
static void method_setImplementation(Method m, IMP i) { (void)m, (void)i; }
#include "needle.inc"
static int notice, shows, stands; static double heading, shown, first_at;
static void notice_real(id s, SEL q, signed char on, signed char an) { (void)s, (void)q, (void)an; notice = on; }
static void show_real(id s, SEL q, signed char an) { (void)s, (void)q; shown = heading, ++shows, stands += !an; if (shows == 1) first_at = clk; }
static void until(double t)
{
    for (;;) {
        int k = -1;
        for (int i = 0; i < count; i++) if (list[i]->on && list[i]->at <= t && (k < 0 || list[i]->at < list[k]->at)) k = i;
        if (k < 0) break;
        if (list[k]->at > clk) clk = list[k]->at;
        struct T *x = list[k]; list[k] = list[--count]; x->f(x, x->info);
    }
    for (int i = 0; i < count;) if (!list[i]->on) list[i] = list[--count]; else i++;
    clk = t;
}
static char me[64];
static void given(double at, double h, int poor)        /* as didUpdateHeading: does it */
{
    until(at);
    notice_set(me, "setUncalibrated:animated:", poor, 1);
    heading = h;
    if (!poor && may) display_set(me, "updateHeadingDisplayAnimated:", 1);
}
static int bad, quiet = 1;
#define SAY(what, ok) do { int o_ = (ok); printf("%-6s %s\n", o_ ? "ok" : "FAILED", what); bad |= !o_; } while (0)
int main(void)
{
    watch_needle();
    given(100.0, 10, 0);                                /* 1: the phone lies still, one single heading */
    until(100.29); SAY("still phone: nothing yet at 0.29 s", shows == 0);
    until(100.31); SAY("still phone: the heading at 0.3 s, it stands at once", shows == 1 && stands == 1 && shown == 10);
    given(101.0, 12, 0); SAY("the next one turns", shows == 2 && stands == 1 && shown == 12);
    given(102.0, 0, 1); SAY("not calibrated: the notice at once", notice == 1 && shows == 2);
    for (int i = 0; i < 40; i++) given(103 + i * .025, i < 8 ? 160 : 50, 0), quiet &= i > 11 || (notice == 1 && shows == 2);
    SAY("calibrated: the notice stays 0.3 s, no wrong heading", quiet);
    SAY("then the right heading, standing, and the notice goes", notice == 0 && stands == 2 && shown == 50);
    SAY("at most 25 a second after that", shows - 2 <= 19 && shows - 2 >= 14);
    until(104.5); given(105, 0, 1); given(106, 70, 0); given(106.1, 0, 1); int before = shows; until(107);
    SAY("bad again while waiting: the notice stays, nothing shown", notice == 1 && shows == before);
    given(108, 80, 0); until(109); SAY("one heading after the notice is enough", notice == 0 && shown == 80 && shows == before + 1);
    may = 0; given(110, 0, 1); given(111, 90, 0); until(112); SAY("back side in front: notice gone, heading not drawn", notice == 0 && shows == before + 1);
    may = 1; given(113, 91, 0); SAY("in front again: stands at the heading", shows == before + 2 && shown == 91);
    before = shows; int s = stands; watch_needle(); given(120, 200, 0); until(121);
    SAY("app opened again: waits, then turns there from the old one", shows == before + 1 && stands == s && shown == 200);
    int o = 1; double sp;                               /* the pull never goes past the stop */
    for (double v = 0; v <= 360; v += 15) for (double w = 0; w < .5; w += .005) {
        needle.from = -2 * v / PULL, needle.to = 0, needle.speed = v; o &= needle_at(w, &sp) < 1e-9; }
    SAY("a turn that stops: the disc never goes past", o);
    return bad;
}
