/* The turn of the screen without stretching. A point of this screen is 1.5 pixels wide and 1.667 high, so a picture that iOS turns step by step
 * from upright to lying leans like a parallelogram on the way (about 6 degrees at the half). While a window turns, the steps are given
 * to CoreAnimation as they must be for this glass: first and last step are iOS's own, those between are a true turn. Only the numbers
 * of an animation that is made anyway change; nothing runs per picture, and nothing happens unless a window turns. */
#include <math.h>
#define WIDTH_TO_HEIGHT .9f                     /* 1.5 / 1.667 */
#define STEPS 12

typedef struct { float m[16]; } LeoMatrix;
static uint64_t turning_until;
static void (*add_plain)(id, SEL, id, id);
static void (*turn_plain)(id, SEL, int, double, signed char);

static uint64_t after(double seconds)
{
    static mach_timebase_info_data_t base;
    if (!base.denom)
        mach_timebase_info(&base);
    return mach_absolute_time() + (uint64_t)(seconds * 1e9 * base.denom / base.numer);
}

/* a flat turn by whole quarters: 0 to 3, else -1 */
static int quarter(const LeoMatrix *t)
{
    static const signed char c[4] = {1, 0, -1, 0}, s[4] = {0, 1, 0, -1};
    for (int q = 0; q < 4; q++) {
        float off = fabsf(t->m[0] - c[q]) + fabsf(t->m[1] - s[q]) + fabsf(t->m[4] + s[q]) + fabsf(t->m[5] - c[q]) + fabsf(t->m[12]) + fabsf(t->m[13]);
        if (off < .01f)
            return q;
    }
    return -1;
}

static id true_turn(id layer, id plain, id key)
{
    if (!key || CFGetTypeID(key) != CFStringGetTypeID() || !CFEqual(key, CFSTR("transform")) || !is_a(plain, "CABasicAnimation"))
        return 0;
    id from = ID(plain, "fromValue"), to = ID(plain, "toValue");
    if (!can(from, "CATransform3DValue") || (to && !can(to, "CATransform3DValue")) || YES_(plain, "isAdditive"))
        return 0;
    LeoMatrix (*read)(id, SEL) = (LeoMatrix (*)(id, SEL))objc_msgSend_stret;
    LeoMatrix a = read(from, SEL_("CATransform3DValue")), b = to ? read(to, SEL_("CATransform3DValue")) : read(layer, SEL_("transform"));
    int qa = quarter(&a), qb = quarter(&b);
    if (qa < 0 || qb < 0 || !((qb - qa) & 1))
        return 0;
    float way = ((qb - qa) & 3) == 1 ? 1 : -1;
    CFMutableArrayRef values = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    id maker = (id)objc_getClass("NSValue"), turn = ID((id)objc_getClass("CAKeyframeAnimation"), "animation");
    if (!values || !turn)
        return 0;
    for (int k = 0; k <= STEPS; k++) {
        float angle = (qa + way * k / STEPS) * (float)M_PI_2, c = cosf(angle), s = sinf(angle);
        float x = WIDTH_TO_HEIGHT + (1 - WIDTH_TO_HEIGHT) * s * s, y = WIDTH_TO_HEIGHT + (1 - WIDTH_TO_HEIGHT) * c * c;
        LeoMatrix t = {{c * x / WIDTH_TO_HEIGHT, s * x, 0, 0, -s * y / WIDTH_TO_HEIGHT, c * y, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
        CFArrayAppendValue(values, ((id (*)(id, SEL, LeoMatrix))objc_msgSend)(maker, SEL_("valueWithCATransform3D:"), k == 0 ? a : k == STEPS ? b : t));
    }
#define PUT(set, type, value) ((void (*)(id, SEL, type))objc_msgSend)(turn, SEL_(set), (value))
#define NUMBER(get) ((double (*)(id, SEL))objc_msgSend)(plain, SEL_(get))
    PUT("setKeyPath:", id, (id)CFSTR("transform"));
    PUT("setValues:", id, (id)values);
    CFRelease(values);
    PUT("setDuration:", double, NUMBER("duration"));
    PUT("setBeginTime:", double, NUMBER("beginTime"));
    PUT("setTimeOffset:", double, NUMBER("timeOffset"));
    PUT("setSpeed:", float, ((float (*)(id, SEL))objc_msgSend)(plain, SEL_("speed")));
    PUT("setTimingFunction:", id, ID(plain, "timingFunction"));
    PUT("setFillMode:", id, ID(plain, "fillMode"));
    PUT("setRemovedOnCompletion:", signed char, YES_(plain, "isRemovedOnCompletion"));
    PUT("setDelegate:", id, ID(plain, "delegate"));
    return turn;
}

static void add_turn(id layer, SEL sel, id animation, id key)
{
    if (turning_until) {
        if (mach_absolute_time() > turning_until)
            turning_until = 0;
        else {
            id turn = true_turn(layer, animation, key);
            if (turn)
                animation = turn;
        }
    }
    add_plain(layer, sel, animation, key);
}

static void window_turn(id window, SEL sel, int way, double seconds, signed char force)
{
    if (seconds > 0)
        turning_until = after(seconds + .5);
    turn_plain(window, sel, way, seconds, force);
}

static void watch_turns(void)
{
    Class window = (Class)objc_getClass("UIWindow"), layer = (Class)objc_getClass("CALayer");
    Method turn = window ? class_getInstanceMethod(window, SEL_("_updateToInterfaceOrientation:duration:force:")) : 0;
    Method add = layer ? class_getInstanceMethod(layer, SEL_("addAnimation:forKey:")) : 0;
    if (add_plain || !turn || !add)
        return;
    turn_plain = (void (*)(id, SEL, int, double, signed char))method_getImplementation(turn);
    add_plain = (void (*)(id, SEL, id, id))method_getImplementation(add);
    method_setImplementation(add, (IMP)add_turn);
    method_setImplementation(turn, (IMP)window_turn);
}

