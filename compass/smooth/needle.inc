/* Apple's Compass app on this phone. For every new heading the app starts a new animation of its disc: from the angle it sees at that moment to
 * the new one, 0.1 s even or 0.3 s slow-fast-slow. On an iPhone that is given to the screen at once. Here the drawing of the number and the
 * layout take 10 to 50 ms, the old animation runs on in that time, and the new one then begins at an angle that is already behind: the disc
 * jumps back, again and again while it turns. And at every small change of direction it stops for a moment.
 * Here every new heading gives one movement that goes on with the angle AND the speed the disc has, softly to the new angle, and whose time
 * begins at the moment it was worked out: given late, it still shows the right angle. Nothing runs per picture. Headings are taken at most
 * 25 times a second, the newest one counts.
 *
 * The first heading: locationd's last filters hold the means of 5 and the headings of 7 values. While it is not calibrated yet, those headings
 * mean nothing, and when the calibration comes they are still in there: the first 2 to 8 headings it gives out are wrong by up to 160 degrees
 * (compass\smooth\sim2.py, with Apple's own calibration routine). So after the app was opened, and after "not calibrated", nothing is shown
 * for the time those values need to leave (12 x 25 ms); Apple's notice stays that long. Then the disc stands at the heading at once. */
#define PULL 18.                /* 1/s: how fast the disc goes to the new angle; compass\smooth\sim.py */
#define NEEDLE_POINTS 14
#define NEEDLE_LENGTH (8. / PULL)
#define NEEDLE_GAP .040
#define NEEDLE_SETTLE .300
#define TURN (2 * M_PI)

static void (*heading_plain)(id, SEL, double, signed char);
static void (*display_plain)(id, SEL, signed char);
static void (*notice_plain)(id, SEL, signed char, signed char);
static ptrdiff_t needle_kind, needle_heading, needle_face;
static struct { double from, to, speed, begin; int valid; } needle;     /* radians, seconds */
static double display_next;
static CFRunLoopTimerRef display_timer;
static enum { SETTLED, NO_HEADING, SETTLING } needle_state;
static double needle_settled;           /* SETTLING: until then */
static int needle_stand = 1;            /* no heading of now is on the disc: do not turn there, stand there */

static double needle_now(void)          /* = CACurrentMediaTime() */
{
    static mach_timebase_info_data_t base;
    if (!base.denom)
        mach_timebase_info(&base);
    return (double)mach_absolute_time() * base.numer / base.denom / 1e9;
}

/* critically damped: angle and speed s seconds after the begin */
static double needle_at(double s, double *speed)
{
    if (s < 0)
        s = 0;
    double a = needle.from - needle.to, b = needle.speed + PULL * a, e = exp(-PULL * s);
    if (s >= NEEDLE_LENGTH) {
        *speed = 0;
        return needle.to;
    }
    *speed = (b - PULL * (a + b * s)) * e;
    return needle.to + (a + b * s) * e;
}

static void needle_heading_set(id self, SEL sel, double heading, signed char animated)
{
    id face = *(id *)((char *)self + needle_face), layer = face ? ID(face, "layer") : 0, seen = layer ? ID(layer, "presentationLayer") : 0;
    id move = animated && seen ? ID((id)objc_getClass("CAKeyframeAnimation"), "animation") : 0;
    CFMutableArrayRef values = move && heading == heading ? CFArrayCreateMutable(0, NEEDLE_POINTS, &kCFTypeArrayCallBacks) : 0;
    if (!values) {
        needle.valid = 0;
        heading_plain(self, sel, heading, animated);
        return;
    }
    double now = needle_now(), speed = 0, angle, to = -heading * M_PI / 180;
    id running = ((id (*)(id, SEL, id))objc_msgSend)(layer, SEL_("animationForKey:"), (id)CFSTR("rotation"));
    if (needle.valid && running && is_a(running, "CAKeyframeAnimation"))
        angle = needle_at(now - needle.begin, &speed);
    else {
        id n = ((id (*)(id, SEL, id))objc_msgSend)(seen, SEL_("valueForKeyPath:"), (id)CFSTR("transform.rotation.z"));
        angle = n ? ((double (*)(id, SEL))objc_msgSend)(n, SEL_("doubleValue")) : to;
    }
    angle -= TURN * floor(angle / TURN + .5);
    to += TURN * floor((angle - to) / TURN + .5);              /* the short way round */
    needle.from = angle, needle.to = to, needle.speed = speed, needle.begin = now, needle.valid = 1;
    for (int i = 0; i < NEEDLE_POINTS; i++) {
        double unused, v = i == NEEDLE_POINTS - 1 ? to : needle_at(NEEDLE_LENGTH * i / (NEEDLE_POINTS - 1), &unused);
        CFNumberRef n = CFNumberCreate(0, kCFNumberDoubleType, &v);
        if (n)
            CFArrayAppendValue(values, n), CFRelease(n);
    }
#define GIVE(o, set, type, value) ((void (*)(id, SEL, type))objc_msgSend)(o, SEL_(set), (value))
    GIVE(move, "setKeyPath:", id, (id)CFSTR("transform"));
    GIVE(move, "setValueFunction:", id, ((id (*)(id, SEL, id))objc_msgSend)((id)objc_getClass("CAValueFunction"), SEL_("functionWithName:"), (id)CFSTR("rotateZ")));
    GIVE(move, "setValues:", id, (id)values);
    CFRelease(values);
    GIVE(move, "setDuration:", double, NEEDLE_LENGTH);
    GIVE(move, "setBeginTime:", double, now);
    GIVE(move, "setFillMode:", id, (id)CFSTR("both"));
    GIVE(move, "setRemovedOnCompletion:", signed char, 0);     /* these three as in Apple's own */
    GIVE(move, "setDelegate:", id, self);
    ((void (*)(id, SEL, id, id))objc_msgSend)(layer, SEL_("addAnimation:forKey:"), move, (id)CFSTR("rotation"));
    CFNumberRef n = CFNumberCreate(0, kCFNumberDoubleType, &to);
    if (n) {
        ((void (*)(id, SEL, id, id))objc_msgSend)(layer, SEL_("setValue:forKeyPath:"), (id)n, (id)CFSTR("transform.rotation.z"));
        CFRelease(n);
    }
    *(int *)((char *)self + needle_kind) = to > angle ? 1 : to < angle ? -1 : 0;
    *(double *)((char *)self + needle_heading) = heading;
}

static void display_now(id self, signed char animated)
{
    double start = needle_now(), end;
    display_plain(self, SEL_("updateHeadingDisplayAnimated:"), animated);
    end = needle_now() + .015;
    display_next = start + NEEDLE_GAP > end ? start + NEEDLE_GAP : end;
}

static void display_later(CFRunLoopTimerRef, void *);

static int display_in(id self, double wait)
{
    if (display_timer)
        return 1;                                               /* the controller has the new heading already, the timer will take it */
    CFRunLoopTimerContext self_is = {0, self, CFRetain, CFRelease, 0};
    display_timer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + wait, 0, 0, 0, display_later, &self_is);
    if (display_timer)
        CFRunLoopAddTimer(CFRunLoopGetMain(), display_timer, kCFRunLoopCommonModes);
    return display_timer != 0;
}

/* 1 = not yet: the timer goes on from here */
static int needle_waits(id self)
{
    if (needle_state != SETTLING)
        return 0;
    double wait = needle_settled - needle_now();
    if (wait > .001 && wait <= NEEDLE_SETTLE && display_in(self, wait))
        return 1;
    needle_state = SETTLED;
    notice_plain(self, SEL_("setUncalibrated:animated:"), 0, 1);
    return 0;
}

static void notice_set(id self, SEL sel, signed char on, signed char animated)
{
    if (on) {
        needle_state = NO_HEADING, needle_stand = 1;
        notice_plain(self, sel, on, animated);
        return;
    }
    if (needle_state == NO_HEADING)
        needle_state = SETTLING, needle_settled = needle_now() + NEEDLE_SETTLE;
    if (!needle_waits(self))
        notice_plain(self, sel, on, animated);
}

static void display_later(CFRunLoopTimerRef timer, void *self)
{
    if (display_timer == timer)
        display_timer = 0;
    CFRunLoopTimerInvalidate(timer);
    CFRelease(timer);
    if (needle_state == NO_HEADING || needle_waits((id)self))
        return;
    if (((signed char (*)(id, SEL, double))objc_msgSend)((id)self, SEL_("shouldUpdateCompassWithHeading:"), 0.))
        display_now((id)self, !needle_stand), needle_stand = 0;
}

static void display_set(id self, SEL sel, signed char animated)
{
    (void)sel;
    if (animated && needle_waits(self))
        return;
    double wait = display_next - needle_now();
    if (animated && wait > .001 && wait < 1 && display_in(self, wait))
        return;
    if (display_timer) {
        CFRunLoopTimerRef old = display_timer;
        display_timer = 0;
        CFRunLoopTimerInvalidate(old);
        CFRelease(old);
    }
    display_now(self, animated && !needle_stand);
    if (animated)
        needle_stand = 0;
}

static void watch_needle(void)
{
    Class c = (Class)objc_getClass("CompassController");
    needle_state = NO_HEADING;                                  /* the app came to the front: locationd starts from nothing */
    if (heading_plain || !c || !objc_getClass("CAKeyframeAnimation") || !objc_getClass("CAValueFunction"))
        return;
    Method set = class_getInstanceMethod(c, SEL_("setCompassHeading:animated:")), show = class_getInstanceMethod(c, SEL_("updateHeadingDisplayAnimated:")),
           notice = class_getInstanceMethod(c, SEL_("setUncalibrated:animated:"));
    Ivar kind = class_getInstanceVariable(c, "_rotationType"), was = class_getInstanceVariable(c, "_compassHeading"), face = class_getInstanceVariable(c, "_compassFaceTextView");
    if (!set || !show || !notice || !kind || !was || !face || !class_getInstanceMethod(c, SEL_("shouldUpdateCompassWithHeading:")))
        return;
    needle_kind = ivar_getOffset(kind), needle_heading = ivar_getOffset(was), needle_face = ivar_getOffset(face);
    heading_plain = (void (*)(id, SEL, double, signed char))method_getImplementation(set);
    display_plain = (void (*)(id, SEL, signed char))method_getImplementation(show);
    notice_plain = (void (*)(id, SEL, signed char, signed char))method_getImplementation(notice);
    method_setImplementation(set, (IMP)needle_heading_set);
    method_setImplementation(notice, (IMP)notice_set);
    method_setImplementation(show, (IMP)display_set);
}
