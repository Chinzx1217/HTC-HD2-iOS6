/* leo-switches: quick switches beside the app switcher (Home pressed twice).
 *
 * Pages, going from the icons in the direction of Apple's music page:
 *   1  Wi-Fi, Bluetooth, GPS (Location Services), Brightness, Volume. A long press on the first three opens their page in
 *      Settings; the last two turn the row into Apple's own slider, a swipe beside the knob brings the buttons back
 *   2  Apple's music page, then Apple's volume and AirPlay page, both untouched
 *   3  the brightness, laid out like Apple's volume page
 *
 * The look is Apple's: SBAppSwitcherSlider for the sliders, the plate of the rotation button for the buttons, SpringBoard's own
 * sun and speaker, all read on the phone; only the other three signs are drawn here.
 *
 * Every switch goes the way Settings goes: BluetoothManager, CLLocationManager, our Wi-Fi driver's own commands,
 * SBBrightnessController, AVSystemController. What is shown is asked from the system once a second while page 1 is on
 * the screen, never otherwise. Calls that wait for a daemon run on two queues of our own, so the tray never waits.
 *
 * The kernel names this library in SpringBoard's DYLD_INSERT_LIBRARIES (leo_switches, bsd/kern/kern_exec.c) and leaves
 * it out after two early ends in a row. Methods are replaced only when every method in need[] exists with exactly
 * these types; else SpringBoard stays as Apple made it.
 */
#import <UIKit/UIKit.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <notify.h>
#include <objc/runtime.h>
#include <string.h>
#include <unistd.h>
#include "draw.h"
#include "texts.h"

/* ---- what we call and what we replace */
enum { VIEWS, APPEAR, DISAPPEAR, CANCEL, AIRPLAY, OFFSET, VOLUME_KEY, MUSIC_THERE, REPLACED };
static struct { char kind; const char *cls, *sel, *types; } const need[] = {
    { '-', "SBNowPlayingBar", "views", "@8@0:4" },
    { '-', "SBNowPlayingBar", "viewAtIndexDidAppear:", "v12@0:4i8" },
    { '-', "SBNowPlayingBar", "viewAtIndexDidDisappear:", "v12@0:4i8" },
    { '-', "SBNowPlayingBar", "shouldScrollCancelInContentForView:", "c12@0:4@8" },
    { '-', "SBAppSwitcherBarView", "airPlayControlsVisible", "c8@0:4" },
    { '-', "SBAppSwitcherBarView", "_newScrollContentOffsetFromOldOffset:oldSize:oldOrientation:toNewSize:newOrientation:",
      "{CGPoint=ff}40@0:4{CGPoint=ff}8{CGSize=ff}16i24{CGSize=ff}28i36" },
    { '-', "SBUIController", "handleVolumeEvent:", "v12@0:4^{__GSEvent=}8" },
    { '-', "SBAppSwitcherController", "nowPlayingControlsVisible", "c8@0:4" },
    /* only called */
    { '-', "SBAppSwitcherSlider", "initWithFrame:", "@24@0:4{CGRect={CGPoint=ff}{CGSize=ff}}8" },
    { '+', "SBUIController", "sharedInstance", "@8@0:4" },
    { '-', "SBUIController", "dismissSwitcherAnimated:", "v12@0:4c8" },
    { '-', "SpringBoard", "applicationOpenURL:publicURLsOnly:", "v16@0:4@8c12" },
    { '+', "SBBrightnessController", "sharedBrightnessController", "@8@0:4" },
    { '-', "SBBrightnessController", "setBrightnessLevel:", "v12@0:4f8" },
    { '+', "SBMediaController", "sharedInstance", "@8@0:4" },
    { '-', "SBMediaController", "isPlaying", "c8@0:4" },
    { '-', "SBMediaController", "setSuppressHUD:", "v12@0:4c8" },
    { '+', "VolumeControl", "sharedVolumeControl", "@8@0:4" },
    { '-', "VolumeControl", "addAlwaysHiddenCategory:", "v12@0:4@8" },
    { '-', "VolumeControl", "removeAlwaysHiddenCategory:", "v12@0:4@8" },
    { '+', "SBTelephonyManager", "sharedTelephonyManager", "@8@0:4" },
    { '-', "SBTelephonyManager", "isInAirplaneMode", "c8@0:4" },
    { '+', "BluetoothManager", "sharedInstance", "@8@0:4" },
    { '-', "BluetoothManager", "available", "c8@0:4" },
    { '-', "BluetoothManager", "powerState", "i8@0:4" },
    { '-', "BluetoothManager", "setEnabled:", "c12@0:4c8" },
    { '+', "CLLocationManager", "locationServicesEnabled", "c8@0:4" },
    { '+', "CLLocationManager", "setLocationServicesEnabled:", "v12@0:4c8" },
    { '+', "AVSystemController", "sharedAVSystemController", "@8@0:4" },
    { '-', "AVSystemController", "getVolume:forCategory:", "c16@0:4^f8@12" },
    { '-', "AVSystemController", "setVolumeTo:forCategory:", "c16@0:4f8@12" },
    { '-', "AVSystemController", "getActiveCategoryVolume:andName:fallbackCategory:", "c20@0:4^f8^@12@16" },
};
#define NEEDED ((int)(sizeof need / sizeof need[0]))
static IMP apple[REPLACED];

/* a BOOL that comes back is only its low byte, as Apple's own code reads it; so these are int here, and YES_() looks */
#define YES_(b) (((b) & 0xff) != 0)
@interface NSObject (LeoSwitchesCalls)
+ (id)sharedBrightnessController;
- (void)setBrightnessLevel:(float)level;
+ (id)sharedInstance;
- (void)dismissSwitcherAnimated:(BOOL)animated;
- (void)applicationOpenURL:(NSURL *)url publicURLsOnly:(BOOL)only;
- (int)isPlaying;
- (void)setSuppressHUD:(BOOL)yes;
+ (id)sharedVolumeControl;
- (void)addAlwaysHiddenCategory:(NSString *)category;
- (void)removeAlwaysHiddenCategory:(NSString *)category;
+ (id)sharedTelephonyManager;
- (int)isInAirplaneMode;
- (int)available;
- (int)powerState;
- (BOOL)setEnabled:(BOOL)on;
+ (int)locationServicesEnabled;
+ (void)setLocationServicesEnabled:(BOOL)on;
+ (id)sharedAVSystemController;
- (int)getVolume:(float *)volume forCategory:(NSString *)category;
- (BOOL)setVolumeTo:(float)volume forCategory:(NSString *)category;
- (int)getActiveCategoryVolume:(float *)volume andName:(NSString **)name fallbackCategory:(NSString *)category;
@end

extern CFTypeRef BKSDisplayBrightnessTransactionCreate(CFAllocatorRef allocator);
extern float BKSDisplayBrightnessGetCurrent(void);
extern NSString *const AVSystemController_EffectiveVolumeDidChangeNotification;
typedef unsigned int io_port;
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern io_port IOServiceGetMatchingService(io_port master, CFDictionaryRef matching);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_port entry, CFStringRef key, CFAllocatorRef allocator, unsigned options);
extern int IORegistryEntrySetCFProperties(io_port entry, CFTypeRef properties);

#define PAGES (1 + APPLES + 1)          /* the buttons, Apple's, the brightness */
#define LAST (PAGES - 1)
#define APPLES 2                        /* pages Apple has on an iPhone */
#define MEDIA @"Audio/Video"
#define IDLE @"Ringtone"                /* what the volume keys change while nothing sounds */
#define WIFI_OFF_STATE "org.htcleo.wifi.off"    /* notify(3) state, 1 = switched off, 2 = switched on although the plane is on; the Wi-Fi page of Settings shares it */

static int shown = -1;                  /* the page on the screen as Apple counts them, 0 = beside the icons; -1 none of these */
static int language;

static NSString *text(int i) { return texts[language][i]; }

static void find_language(void)
{
    NSArray *all = [NSLocale preferredLanguages];
    NSString *s = [all count] ? [all objectAtIndex:0] : @"en";

    language = [s hasPrefix:@"zh-Hans"] ? 1 : [s hasPrefix:@"zh"] ? 2 : [s hasPrefix:@"ja"] ? 3 : 0;
}

static CGRect rect(struct leo_rect r) { return CGRectMake(r.x, r.y, r.w, r.h); }

/* ---- pictures, each painted once */
static UIImage *apples(int which) { return [UIImage imageNamed:which == BRIGHTNESS ? @"brightness" : which == VOLUME ? @"speaker" : @"RotationUnlockButton"]; }

static CGContextRef paper(float w, float h)
{
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(w, h), NO, 0);
    return UIGraphicsGetCurrentContext();
}

static UIImage *painted(void)
{
    UIImage *p = UIGraphicsGetImageFromCurrentImageContext();

    UIGraphicsEndImageContext();
    return p;
}

/* Apple's rotation button without its arrow; nil if it is not the one we know */
static UIImage *empty_plate(void)
{
    CGImageRef from = apples(-1).CGImage, made = 0;
    CGColorSpaceRef rgb;
    CGContextRef c;
    UIImage *p = nil;

    if (!from || CGImageGetWidth(from) != PLATE_W || CGImageGetHeight(from) != PLATE_H)
        return nil;
    rgb = CGColorSpaceCreateDeviceRGB();
    c = rgb ? CGBitmapContextCreate(0, PLATE_W, PLATE_H, 8, 0, rgb, kCGImageAlphaPremultipliedLast) : 0;
    if (c && CGBitmapContextGetData(c)) {
        CGContextDrawImage(c, CGRectMake(0, 0, PLATE_W, PLATE_H), from);
        leo_empty_plate(CGBitmapContextGetData(c), CGBitmapContextGetBytesPerRow(c));
        made = CGBitmapContextCreateImage(c);
    }
    if (made)
        p = [UIImage imageWithCGImage:made];
    CGImageRelease(made);
    CGContextRelease(c);
    CGColorSpaceRelease(rgb);
    return p;
}

static UIImage *button_picture(int which, int how)
{
    static UIImage *made[BUTTONS][SIGNS], *plate;
    CGContextRef c;
    UIImage *p;

    if (made[which][how])
        return made[which][how];
    if (!plate)
        plate = [empty_plate() retain];
    if ((c = paper(PLATE_W, PLATE_H))) {
        if (plate)
            [plate drawInRect:CGRectMake(0, 0, PLATE_W, PLATE_H)];
        else
            leo_draw_plate(c);
        if (how != SIGN_NONE) {
            leo_metal_begin(c);
            p = which >= BRIGHTNESS ? apples(which) : nil;
            if (p) {
                float w = SIGN, h = SIGN * p.size.height / p.size.width;
                [p drawInRect:CGRectMake(MIDDLE_X - w / 2, MIDDLE_Y - h / 2, w, h)];
            } else
                leo_draw_sign(c, which, MIDDLE_X, MIDDLE_Y, SIGN);
            leo_metal_end(c, how == SIGN_BLUE);
        }
    }
    return made[which][how] = [painted() retain];
}

/* the sign below a slider: Apple's for the volume, a sun of the same size for the brightness */
static UIImage *slider_sign(int kind)
{
    static UIImage *sun;
    CGContextRef c;

    if (kind == VOLUME)
        return [UIImage imageNamed:@"SwitcherVolumeIcon"];
    if (!sun) {
        if ((c = paper(19, 20))) {
            UIImage *p = apples(BRIGHTNESS);
            CGContextSetShadowWithColor(c, CGSizeMake(0, 1), 0, [UIColor blackColor].CGColor);
            if (p)
                [p drawInRect:CGRectMake(0, 0, 19, 19)];
            else
                leo_draw_sign(c, BRIGHTNESS, 9.5f, 9.5f, 19);
        }
        sun = [painted() retain];
    }
    return sun;
}

/* a name as SpringBoard writes it under the icons */
static UIImage *name_picture(NSString *name, float width)
{
    CGContextRef c = paper(width, LABEL_H);

    if (c) {
        CGContextSetShadowWithColor(c, CGSizeMake(0, 2), 1.5f, [UIColor colorWithWhite:0 alpha:.75f].CGColor);
        [[UIColor whiteColor] set];
        [name drawInRect:CGRectMake(1, 0, width - 2, LABEL_H) withFont:[UIFont boldSystemFontOfSize:11] lineBreakMode:NSLineBreakByTruncatingTail alignment:NSTextAlignmentCenter];
    }
    return painted();
}

/* ---- Apple's slider with its sign below, joined to the system */
@interface LeoTrayRow : UIView {
    int _leoKind;
    UISlider *_slider;                  /* SBAppSwitcherSlider */
    UIImageView *_sign;
    BOOL _leoRuns;
    CFTypeRef _leoHold;                 /* the brightness transaction, while the finger is on the knob */
    NSString *_leoCategory;             /* what the volume slider changes */
    CFAbsoluteTime _leoNext;            /* no volume before this moment, so the sound server is never flooded */
}
- (id)initWithKind:(int)kind;
- (void)leoStart;
- (void)leoStop;
- (void)leoLook;
- (BOOL)leoBusy;
@end

@implementation LeoTrayRow
- (id)initWithKind:(int)kind
{
    if ((self = [super initWithFrame:CGRectMake(0, 0, 320, 96)])) {
        _leoKind = kind;
        _sign = [[UIImageView alloc] initWithImage:slider_sign(kind)];
        _slider = [[objc_getClass("SBAppSwitcherSlider") alloc] initWithFrame:CGRectZero];
        _slider.accessibilityLabel = text(kind == VOLUME ? T_VOLUME : T_BRIGHTNESS);
        [_slider addTarget:self action:@selector(leoMoved) forControlEvents:UIControlEventValueChanged];
        [_slider addTarget:self action:@selector(leoLeft) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
        [self addSubview:_sign];
        [self addSubview:_slider];
    }
    return self;
}

- (void)dealloc
{
    [self leoStop];
    [_sign release];
    [_slider release];
    [super dealloc];
}

- (void)layoutSubviews
{
    struct leo_rect slider, sign;
    CGSize s = self.bounds.size, i = _sign.image.size;

    leo_place_slider(s.width, s.height, _slider.bounds.size.height, i.width, i.height, &slider, &sign);
    _slider.frame = rect(slider);
    _sign.frame = rect(sign);
}

/* Only the knob takes a finger, from a little outside too; a finger beside it belongs to the swipe. */
- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)event
{
    UIView *v = [super hitTest:p withEvent:event];
    CGRect b = _slider.bounds, knob = [_slider thumbRectForBounds:b trackRect:[_slider trackRectForBounds:b] value:_slider.value];

    if (v && _slider.enabled && CGRectContainsPoint(CGRectInset(knob, -18, -18), [self convertPoint:p toView:_slider]))
        return _slider;
    return v ? self : nil;
}

- (BOOL)leoBusy { return _slider.tracking; }

/* the volume that sounds now: the music's while it plays, else what the volume keys would change */
- (BOOL)leoVolume:(float *)v
{
    id av = [objc_getClass("AVSystemController") sharedAVSystemController];
    NSString *name = nil;
    BOOL ok;

    if (YES_([[objc_getClass("SBMediaController") sharedInstance] isPlaying])) {
        name = MEDIA;
        ok = YES_([av getVolume:v forCategory:name]);
    } else
        ok = YES_([av getActiveCategoryVolume:v andName:&name fallbackCategory:IDLE]);
    if (!ok || ![name isKindOfClass:[NSString class]])
        return NO;
    if (![name isEqualToString:_leoCategory]) {
        [_leoCategory release];
        _leoCategory = [name copy];
    }
    return YES;
}

- (void)leoLook
{
    float v = 0;

    if (_slider.tracking)
        return;
    if (_leoKind == BRIGHTNESS)
        v = BKSDisplayBrightnessGetCurrent();
    else {
        BOOL there = [self leoVolume:&v];
        _slider.enabled = there;
        _slider.alpha = there ? 1 : .5f;
    }
    if (v >= 0 && v <= 1)               /* not for a value that is no number */
        [_slider setValue:v animated:NO];
}

- (void)leoVolumeNow
{
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent(), took;

    if (!_leoCategory)
        return;
    [[objc_getClass("AVSystemController") sharedAVSystemController] setVolumeTo:_slider.value forCategory:_leoCategory];
    took = CFAbsoluteTimeGetCurrent() - now;
    if (took < 0 || took > 1)
        took = 0;                       /* the clock was set in between */
    _leoNext = now + (took * 3 > .03 ? took * 3 : .03);         /* at most a third of the time in there */
}

- (void)leoMoved
{
    if (_leoKind == BRIGHTNESS) {       /* as -[SBNowPlayingBar _brightnessSliderChanged:] does it */
        if (!_leoHold)
            _leoHold = BKSDisplayBrightnessTransactionCreate(kCFAllocatorDefault);
        [[objc_getClass("SBBrightnessController") sharedBrightnessController] setBrightnessLevel:_slider.value];
    } else {
        CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
        if (now >= _leoNext || _leoNext - now > 1)
            [self leoVolumeNow];
    }
}

- (void)leoLeft
{
    if (_leoKind == VOLUME)
        [self leoVolumeNow];            /* the last place always counts */
    if (_leoHold)
        CFRelease(_leoHold);
    _leoHold = 0;
}

- (void)leoHideHUD:(BOOL)hide
{
    id control = [objc_getClass("VolumeControl") sharedVolumeControl];

    [[objc_getClass("SBMediaController") sharedInstance] setSuppressHUD:hide];
    if (hide)
        [control addAlwaysHiddenCategory:IDLE];
    else
        [control removeAlwaysHiddenCategory:IDLE];
}

- (void)leoStart
{
    NSNotificationCenter *n = [NSNotificationCenter defaultCenter];

    if (_leoRuns)
        return;
    _leoRuns = YES;
    if (_leoKind == BRIGHTNESS)
        [n addObserver:self selector:@selector(leoLook) name:UIScreenBrightnessDidChangeNotification object:nil];
    else {
        [n addObserver:self selector:@selector(leoTold) name:AVSystemController_EffectiveVolumeDidChangeNotification object:nil];
        [self leoHideHUD:YES];          /* the slider shows it already */
    }
    [self leoLook];
}

- (void)leoTold { [self performSelectorOnMainThread:@selector(leoLook) withObject:nil waitUntilDone:NO]; }

- (void)leoStop
{
    if (!_leoRuns)
        return;
    _leoRuns = NO;
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    if (_leoHold)
        CFRelease(_leoHold);
    _leoHold = 0;
    if (_leoKind == VOLUME)
        [self leoHideHUD:NO];
}

- (void)didMoveToWindow
{
    [super didMoveToWindow];
    if (!self.window)
        [self leoStop];
    else if (_leoKind == BRIGHTNESS)
        [self leoLook];                 /* right before the page comes into view */
}
@end

/* ---- the switches */
enum { GONE = -1, OFF, ON, TURNING };
enum { K_IDLE = 2, K_JOINING = 3, K_CONNECTED = 4 };            /* the driver's states, leo_wifi_runtime.h */
static struct { int now, want; CFAbsoluteTime until; } sw[3] = { { GONE, -1, 0 }, { GONE, -1, 0 }, { GONE, -1, 0 } };
static NSObject *bluetooth;             /*BluetoothManager, made on the main thread */
static dispatch_queue_t slow, quick;    /* Bluetooth's server may think for seconds; the driver and locationd do not */
static int asked_slow, asked_quick;     /* questions on their way */
static int off_token = -1;
static CFAbsoluteTime wifi_off_at;
static void told(int which, int is);

static io_port wifi_service(void)
{
    static io_port s;                   /* used on the quick queue only */

    if (!s) {
        CFMutableDictionaryRef m = IOServiceMatching("IOS6LeoWiFiController");
        if (m)
            s = IOServiceGetMatchingService(0, m);              /* takes m */
    }
    return s;
}

static int wifi_state(void)
{
    io_port s = wifi_service();
    CFTypeRef d = s ? IORegistryEntryCreateCFProperty(s, CFSTR("HD2WiFiStatus"), 0, 0) : 0, v;
    int state = -1;

    if (d && CFGetTypeID(d) == CFDictionaryGetTypeID() && (v = CFDictionaryGetValue(d, CFSTR("State"))) && CFGetTypeID(v) == CFNumberGetTypeID())
        (void)CFNumberGetValue(v, kCFNumberIntType, &state);
    if (d)
        CFRelease(d);
    return state;
}

static int wifi_command(CFStringRef name)
{
    const void *key = CFSTR("HD2WiFiCommand"), *value = name;
    io_port s = wifi_service();
    CFDictionaryRef d = s ? CFDictionaryCreate(0, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks) : 0;
    int bad = d ? IORegistryEntrySetCFProperties(s, d) : -1;

    if (d)
        CFRelease(d);
    return bad;
}

static BOOL in_plane(void) { return YES_([[objc_getClass("SBTelephonyManager") sharedTelephonyManager] isInAirplaneMode]); }

static uint64_t wifi_is_off(void)
{
    uint64_t off = 0;

    return off_token >= 0 && !notify_get_state(off_token, &off) ? off : 0;
}

static void wifi_set_off(int off)
{
    if (off_token >= 0) {
        (void)notify_set_state(off_token, (uint64_t)off);
        (void)notify_post(WIFI_OFF_STATE);
    }
}

/* answers, on the main thread; an answer is packed as state * 4 + which */
static void answer(void *packed)
{
    long p = (long)packed;
    int which = (int)(p & 3), is = (int)(p >> 2);

    if (which == BLUETOOTH)
        asked_slow--;
    else if (which == GPS)
        asked_quick--;
    told(which, is);
}

static void send_answer(int which, int is) { dispatch_async_f(dispatch_get_main_queue(), (void *)((long)is * 4 + which), answer); }

static void ask_slow(void *none)
{
    int p = [bluetooth powerState];

    (void)none;
    send_answer(BLUETOOTH, p);
}

static void ask_quick(void *none)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    (void)none;
    send_answer(WIFI, wifi_state());
    send_answer(GPS, YES_([objc_getClass("CLLocationManager") locationServicesEnabled]));
    [pool release];
}

static void do_bluetooth(void *on)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    [bluetooth setEnabled:on != 0];
    [pool release];
}

static void do_gps(void *on)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    [objc_getClass("CLLocationManager") setLocationServicesEnabled:on != 0];
    [pool release];
}

/* the same commands as the switch on the Wi-Fi page of Settings */
static void do_wifi(void *on)
{
    if (!on)
        (void)wifi_command(CFSTR("disconnect"));
    else if (wifi_command(CFSTR("reconnect")))
        (void)wifi_command(CFSTR("scan"));
}

/* ---- page 1 */
@interface LeoTrayPage : UIView {
    UIView *_board;                     /* the five buttons */
    UIButton *_button[BUTTONS];
    UIImageView *_name[BUTTONS];
    UIActivityIndicatorView *_wait;
    LeoTrayRow *_row;                   /* the slider in place of the buttons */
    int _leoOpen;                       /* BRIGHTNESS or VOLUME, -1: the buttons */
    float _leoFrom;
    BOOL _leoGoing;                     /* to Settings, after a long press */
    CFRunLoopTimerRef _leoTimer;
}
- (void)leoStart;
- (void)leoStop;
- (void)leoAsk;
- (void)leoShow;
- (BOOL)leoHoldsTouches;
@end

static LeoTrayPage *page;
static LeoTrayRow *light;               /* the last page */

static void second(CFRunLoopTimerRef t, void *info)
{
    (void)t;
    [(LeoTrayPage *)info leoAsk];
}

static void told(int which, int is)
{
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    int real;

    if (which == BLUETOOTH)
        real = !YES_([bluetooth available]) ? GONE : is == 2 ? ON : OFF;
    else if (which == GPS)
        real = is ? ON : OFF;
    else {
        BOOL moving = is == K_JOINING || is == K_CONNECTED, plane = in_plane();

        if ((moving && wifi_is_off() == 1 && fabs(now - wifi_off_at) > 5) || (!plane && wifi_is_off() == 2))
            wifi_set_off(0);            /* somebody joined a network by hand; the plane is over */
        if (is < 0)
            real = GONE;
        else if (wifi_is_off() == 1)    /* K_OFF alone is no "off": the radio sleeps until somebody asks for it, Settings says ON then */
            real = OFF;
        else                            /* airplane mode takes the connection away and leaves the driver waiting */
            real = moving || !plane || wifi_is_off() == 2 ? ON : OFF;
    }
    if (sw[which].want >= 0) {
        if (real == sw[which].want || now > sw[which].until || sw[which].until - now > 60)
            sw[which].want = -1;
        else
            real = which == BLUETOOTH && sw[which].want == ON ? TURNING : sw[which].want;
    }
    if (real != sw[which].now) {
        sw[which].now = real;
        [page leoShow];
    }
}

@implementation LeoTrayPage
- (id)initWithFrame:(CGRect)frame
{
    int i;

    if ((self = [super initWithFrame:frame])) {
        _leoOpen = -1;
        _board = [[UIView alloc] initWithFrame:self.bounds];
        [self addSubview:_board];
        for (i = 0; i < BUTTONS; i++) {
            _button[i] = [[UIButton buttonWithType:UIButtonTypeCustom] retain];
            _button[i].tag = i;
            _button[i].exclusiveTouch = YES;
            _button[i].accessibilityLabel = text(i == GPS ? T_LOCATION : i);
            [_button[i] addTarget:self action:@selector(leoTap:) forControlEvents:UIControlEventTouchUpInside];
            _button[i].adjustsImageWhenDisabled = NO;
            _name[i] = [[UIImageView alloc] init];
            if (i < BRIGHTNESS) {
                UILongPressGestureRecognizer *g = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(leoLong:)];
                [_button[i] addGestureRecognizer:g];            /* half a second; it takes the finger away from the button */
                [g release];
            }
            [_board addSubview:_button[i]];
            [_board addSubview:_name[i]];
        }
        _wait = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleWhite];
        _wait.userInteractionEnabled = NO;
        [_board addSubview:_wait];
        [self leoShow];
    }
    return self;
}

- (void)leoShow
{
    int i;

    for (i = 0; i < BUTTONS; i++) {
        int now = i < 3 ? sw[i].now : ON, slider = i >= BRIGHTNESS;
        [_button[i] setImage:button_picture(i, slider ? SIGN_SILVER : now == TURNING ? SIGN_NONE : now == ON ? SIGN_BLUE : SIGN_SILVER) forState:UIControlStateNormal];
        _button[i].enabled = now != GONE;
        _button[i].alpha = now == GONE ? .45f : 1;
        _name[i].alpha = now == GONE ? .45f : 1;
        if (!slider)
            _button[i].accessibilityValue = text(now == GONE ? T_MISSING : now == TURNING ? T_TURNING : now == ON ? T_ON : T_OFF);
    }
    if (sw[BLUETOOTH].now == TURNING)
        [_wait startAnimating];
    else
        [_wait stopAnimating];
}

- (void)layoutSubviews
{
    CGRect b = self.bounds;
    struct leo_rect plate, name;
    int i;

    _board.bounds = b;
    _board.center = CGPointMake(CGRectGetMidX(b), CGRectGetMidY(b));
    for (i = 0; i < BUTTONS; i++) {
        leo_place_button(b.size.width, b.size.height, i, &plate, &name);
        _button[i].frame = rect(plate);
        if (_name[i].bounds.size.width != name.w)
            _name[i].image = name_picture(text(i), name.w);
        _name[i].frame = rect(name);
        if (i == BLUETOOTH)
            _wait.center = CGPointMake(plate.x + (int)MIDDLE_X, plate.y + (int)MIDDLE_Y);
    }
    _row.bounds = b;                    /* bounds and centre: the row may be on its way, with a transform */
    _row.center = CGPointMake(CGRectGetMidX(b), CGRectGetMidY(b));
}

/* the slider grows out of its button; back the same way */
- (CGAffineTransform)leoSmall:(int)which
{
    CGAffineTransform t = CGAffineTransformMakeTranslation(_button[which].center.x - CGRectGetMidX(self.bounds), 0);

    return CGAffineTransformScale(t, .16f, .8f);
}

- (void)leoOpen:(int)which
{
    if (_leoOpen >= 0)
        return;
    [_row leoStop];
    [_row removeFromSuperview];
    [_row release];
    _row = [[LeoTrayRow alloc] initWithKind:which];
    if (!_row)
        return;
    _leoOpen = which;
    _row.bounds = self.bounds;
    _row.center = CGPointMake(CGRectGetMidX(self.bounds), CGRectGetMidY(self.bounds));
    [self addSubview:_row];
    [_row leoStart];
    [_row layoutIfNeeded];
    _row.alpha = 0;
    _row.transform = [self leoSmall:which];
    _board.userInteractionEnabled = NO;
    [UIView beginAnimations:nil context:0];
    [UIView setAnimationDuration:.28];
    _row.alpha = 1;
    _row.transform = CGAffineTransformIdentity;
    _board.alpha = 0;
    [UIView commitAnimations];
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
}

- (void)leoBack:(BOOL)animated
{
    int which = _leoOpen;

    if (which < 0)
        return;
    _leoOpen = -1;
    [_row leoStop];
    _row.userInteractionEnabled = NO;
    if (animated) {
        [UIView beginAnimations:nil context:0];
        [UIView setAnimationDuration:.28];
        [UIView setAnimationBeginsFromCurrentState:YES];
    }
    _row.alpha = 0;
    _row.transform = [self leoSmall:which];
    _board.alpha = 1;
    if (animated)
        [UIView commitAnimations];
    _board.userInteractionEnabled = YES;
    UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification, nil);
}

/* YES: the scroll view leaves this finger to us */
- (BOOL)leoHoldsTouches { return _leoOpen >= 0; }

- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event
{
    if (_leoOpen >= 0)
        _leoFrom = [[touches anyObject] locationInView:self].x;
    else
        [super touchesBegan:touches withEvent:event];
}

- (void)touchesMoved:(NSSet *)touches withEvent:(UIEvent *)event
{
    if (_leoOpen < 0)
        [super touchesMoved:touches withEvent:event];
    else if (![_row leoBusy] && fabsf((float)[[touches anyObject] locationInView:self].x - _leoFrom) > 32)
        [self leoBack:YES];             /* to either side */
}

- (void)leoTap:(UIButton *)b
{
    int i = (int)b.tag, on;
    void *arg;

    if (_leoOpen >= 0 || i < 0 || i >= BUTTONS)
        return;
    if (i >= BRIGHTNESS) {
        [self leoOpen:i];
        return;
    }
    if (sw[i].now == GONE || sw[i].now == TURNING)
        return;
    on = sw[i].now != ON;
    arg = (void *)(long)on;
    sw[i].want = on;
    sw[i].until = CFAbsoluteTimeGetCurrent() + (i == BLUETOOTH ? 25 : i == WIFI && on ? 12 : 4);
    sw[i].now = i == BLUETOOTH && on ? TURNING : on;
    if (i == WIFI) {
        wifi_off_at = CFAbsoluteTimeGetCurrent();
        wifi_set_off(!on ? 1 : in_plane() ? 2 : 0);
        dispatch_async_f(quick, arg, do_wifi);
    } else if (i == GPS)
        dispatch_async_f(quick, arg, do_gps);
    else
        dispatch_async_f(slow, arg, do_bluetooth);
    [self leoShow];
    [self leoAsk];
}

/* the tray goes away first, else it would stay open over Settings when that is in front already */
- (void)leoLong:(UILongPressGestureRecognizer *)g
{
    if (g.state != UIGestureRecognizerStateBegan || _leoOpen >= 0 || _leoGoing)
        return;
    _leoGoing = YES;
    [[objc_getClass("SBUIController") sharedInstance] dismissSwitcherAnimated:YES];
    [self performSelector:@selector(leoGo:) withObject:[NSNumber numberWithInt:(int)g.view.tag] afterDelay:.4];
}

- (void)leoGo:(NSNumber *)which
{
    static NSString *const where[] = { @"prefs:root=WIFI", @"prefs:root=Bluetooth", @"prefs:root=Privacy&path=LOCATION" };

    _leoGoing = NO;
    [(id)[UIApplication sharedApplication] applicationOpenURL:[NSURL URLWithString:where[[which intValue]]] publicURLsOnly:NO];
}

- (void)leoAsk
{
    if (!self.window) {                 /* the tray is gone and nobody told us */
        [self leoStop];
        return;
    }
    if (asked_slow < 1) {
        asked_slow++;
        dispatch_async_f(slow, 0, ask_slow);
    }
    if (asked_quick < 1) {
        asked_quick++;
        dispatch_async_f(quick, 0, ask_quick);
    }
}

- (void)leoStart
{
    if (!_leoTimer) {
        CFRunLoopTimerContext c = { 0, self, 0, 0, 0 };

        [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(leoAsk) name:@"BluetoothPowerChangedNotification" object:nil];
        _leoTimer = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 1, 1, 0, 0, second, &c);
        if (_leoTimer)
            CFRunLoopAddTimer(CFRunLoopGetMain(), _leoTimer, kCFRunLoopDefaultMode);
    }
    [self leoAsk];
}

- (void)leoStop
{
    if (_leoTimer) {
        CFRunLoopTimerInvalidate(_leoTimer);
        CFRelease(_leoTimer);
        _leoTimer = 0;
        [[NSNotificationCenter defaultCenter] removeObserver:self];
    }
    [self leoBack:NO];
}

- (void)didMoveToWindow
{
    [super didMoveToWindow];
    if (!self.window)
        [self leoStop];
    else
        [self leoAsk];                  /* the state is right before the page comes into view */
}
@end

/* ---- Apple's methods, with ours around them */
static int broken, in_tray;             /* in_tray: the pages of the tray are ours and Apple's, not Apple's alone */

static id our_views(id self, SEL name)
{
    id theirs = ((id (*)(id, SEL))apple[VIEWS])(self, name);

    in_tray = 0;
    if (broken || ![theirs isKindOfClass:[NSArray class]] || [theirs count] != APPLES)
        return theirs;
    @try {
        if (!page) {
            CGRect r = CGRectMake(0, 0, 320, 96);

            bluetooth = [[objc_getClass("BluetoothManager") sharedInstance] retain];
            page = [[LeoTrayPage alloc] initWithFrame:r];
            light = [[LeoTrayRow alloc] initWithKind:BRIGHTNESS];
        }
        if (page && light) {
            id all = [[[NSArray arrayWithObject:page] arrayByAddingObjectsFromArray:theirs] arrayByAddingObject:light];
            in_tray = 1;
            return all;
        }
    } @catch (id e) {
        (void)e;
    }
    broken = 1;
    return theirs;
}

static int there(void) { return in_tray; }

static void our_appear(id self, SEL name, int i)
{
    if (!there()) {
        ((void (*)(id, SEL, int))apple[APPEAR])(self, name, i);
        return;
    }
    shown = i;
    if (i == 0)
        [page leoStart];
    else if (i == LAST)
        [light leoStart];
    else
        ((void (*)(id, SEL, int))apple[APPEAR])(self, name, i - 1);
}

static void our_disappear(id self, SEL name, int i)
{
    if (!there()) {
        ((void (*)(id, SEL, int))apple[DISAPPEAR])(self, name, i);
        return;
    }
    if (shown == i)
        shown = -1;
    if (i == 0)
        [page leoStop];
    else if (i == LAST)
        [light leoStop];
    else
        ((void (*)(id, SEL, int))apple[DISAPPEAR])(self, name, i - 1);
}

static int our_cancel(id self, SEL name, UIView *v)
{
    if (there() && [v isKindOfClass:[UIView class]]) {
        if ([page leoHoldsTouches] && [v isDescendantOfView:page])
            return 0;
        if ([light leoBusy] && [v isDescendantOfView:light])
            return 0;
    }
    return ((int (*)(id, SEL, UIView *))apple[CANCEL])(self, name, v);
}

/* Apple: "further than one page away from the icons"; it means its own last page */
static int our_airplay(id self, SEL name)
{
    int yes = ((int (*)(id, SEL))apple[AIRPLAY])(self, name);

    return there() ? (yes & 0xff) && shown == APPLES : yes;
}

/* the page stays the same when the tray is laid out again; Apple goes to the far left end from any page beside the icons */
static CGPoint our_offset(id self, SEL name, CGPoint old, CGSize size, int turned, CGSize new_size, int turn)
{
    if (there() && size.width > 0 && old.x >= 0) {
        int i = (int)(old.x / size.width + .5f);

        if (i < PAGES)
            return CGPointMake(i * new_size.width, 0);
    }
    return ((CGPoint (*)(id, SEL, CGPoint, CGSize, int, CGSize, int))apple[OFFSET])(self, name, old, size, turned, new_size, turn);
}

/* Beside the music the volume keys always change the music's volume. Beside our pages they do what they do outside the tray. */
static int in_volume_key;

static void our_volume_key(id self, SEL name, void *event)
{
    in_volume_key++;
    ((void (*)(id, SEL, void *))apple[VOLUME_KEY])(self, name, event);
    in_volume_key--;
}

static int our_music_there(id self, SEL name)
{
    if (in_volume_key && there() && (shown == 0 || shown == LAST))
        return 0;
    return ((int (*)(id, SEL))apple[MUSIC_THERE])(self, name);
}

/* ---- start */
static void say(const char *what, const char *which)
{
    char line[200] = "leo-switches: ";

    strlcat(line, what, sizeof line);
    strlcat(line, which, sizeof line);
    strlcat(line, "\n", sizeof line);
    (void)!write(2, line, strlen(line));
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static const IMP ours[REPLACED] = { (IMP)our_views, (IMP)our_appear, (IMP)our_disappear, (IMP)our_cancel, (IMP)our_airplay, (IMP)our_offset,
                                        (IMP)our_volume_key, (IMP)our_music_there };
    static int done;
    Method m[REPLACED];
    int i;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (done++)
        return;
    for (i = 0; i < NEEDED; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        SEL sel = sel_registerName(need[i].sel);
        Method found = !k ? 0 : need[i].kind == '+' ? class_getClassMethod(k, sel) : class_getInstanceMethod(k, sel);
        const char *types = found ? method_getTypeEncoding(found) : 0;

        if (!types || strcmp(types, need[i].types) || (i < REPLACED && class_getInstanceMethod(class_getSuperclass(k), sel) == found)) {
            say("off, this SpringBoard differs: ", need[i].sel);
            return;
        }
        if (i < REPLACED)
            m[i] = found;
    }
    slow = dispatch_queue_create("org.htcleo.switches.bluetooth", 0);
    quick = dispatch_queue_create("org.htcleo.switches", 0);
    if (!slow || !quick) {
        say("off, no queue", "");
        return;
    }
    if (notify_register_check(WIFI_OFF_STATE, &off_token))
        off_token = -1;
    find_language();
    for (i = 0; i < REPLACED; i++)
        apple[i] = method_getImplementation(m[i]);
    for (i = 0; i < REPLACED; i++)
        (void)method_setImplementation(m[i], ours[i]);
    say("on", "");
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &apple, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
}
