/* FM radio for the HD2. The arrangement follows the FM Radio that HTC shipped with the phone: dark panel with station name,
 * large frequency and signal bars, below it search and step keys, speaker / mono / mute, six stations, "Presets" and "Menu".
 * Everything is drawn here; no file of HTC is used. The sliding scale in the panel is our own addition.
 *
 * The kernel service "leo-fm" does the work (IOS6LeoFM.h); this program sets numbers and reads its properties.
 * A silent sound of our own keeps the app alive with the screen off, makes the side keys mean the media volume, and tells iOS
 * that music has to stop meanwhile. When this program ends the kernel switches the receiver off by itself. */
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <AVFoundation/AVFoundation.h>
#import <MediaPlayer/MediaPlayer.h>
#include <mach/mach.h>

#define L(key) NSLocalizedString(key, nil)

enum { Low = 87500, High = 108000, Step = 100, Presets = 20, OnScreen = 6 };
enum { StateOff, StateStarting, StateOn, StateTuning, StateSeeking };

// ---- the kernel service ----
typedef mach_port_t io_object_t;
extern CFMutableDictionaryRef IOServiceNameMatching(const char *name);
extern io_object_t IOServiceGetMatchingService(mach_port_t master, CFDictionaryRef matching);
extern kern_return_t IORegistryEntryCreateCFProperties(io_object_t entry, CFMutableDictionaryRef *properties, CFAllocatorRef allocator, uint32_t options);
extern kern_return_t IORegistryEntrySetCFProperties(io_object_t entry, CFTypeRef properties);

static io_object_t Service(void) {
    static io_object_t service;
    if (!service) service = IOServiceGetMatchingService(0, IOServiceNameMatching("leo-fm"));
    return service;
}
static NSDictionary *Receiver(void) {
    CFMutableDictionaryRef d = NULL;
    if (!Service() || IORegistryEntryCreateCFProperties(Service(), &d, kCFAllocatorDefault, 0)) return nil;
    return CFBridgingRelease(d);
}
static BOOL Set(NSDictionary *wishes) {
    return Service() && !IORegistryEntrySetCFProperties(Service(), (__bridge CFTypeRef)wishes);
}
/* The kernel service is asked and told on a queue of its own, in this order, never on the main thread: the screen waits for nobody.
 * The sound session has a second one, because switching it can take long and the receiver must not wait for it. */
static dispatch_queue_t Chip(void) {
    static dispatch_queue_t q;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ q = dispatch_queue_create("org.htcleo.radio.chip", NULL); });
    return q;
}
static dispatch_queue_t Sound(void) {
    static dispatch_queue_t q;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ q = dispatch_queue_create("org.htcleo.radio.sound", NULL); });
    return q;
}
static void Tell(NSDictionary *wishes) { dispatch_async(Chip(), ^{ Set(wishes); }); }
#ifdef FMLOG
static double Clock(void) { return CACurrentMediaTime() * 1000; }
#endif
static int Number(NSDictionary *d, NSString *key) { return (int)[d[key] unsignedIntValue]; }

// RDS characters: ASCII, and the accented letters of the EBU table (IEC 62106, annex E)
static NSString *RDSText(NSData *data, int length) {
    static const unichar high[32] = {0xe1,0xe0,0xe9,0xe8,0xed,0xec,0xf3,0xf2,0xfa,0xf9,0xd1,0xc7,0x15e,0xdf,0xa1,0x132,
                                     0xe2,0xe4,0xea,0xeb,0xee,0xef,0xf4,0xf6,0xfb,0xfc,0xf1,0xe7,0x15f,0x11f,0x131,0x133};
    NSMutableString *s = [NSMutableString string];
    const uint8_t *p = data.bytes;
    for (int i = 0; i < length && i < (int)data.length; i++) {
        unichar c = p[i] < 0x20 ? ' ' : p[i] < 0x7f ? p[i] : p[i] >= 0x80 && p[i] < 0xa0 ? high[p[i] - 0x80] : ' ';
        [s appendString:[NSString stringWithCharacters:&c length:1]];
    }
    return [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
}
static NSString *MHz(int khz) { return [NSString stringWithFormat:@"%d.%d", khz / 1000, khz / 100 % 10]; }

// ---- drawing ----
static UIColor *Teal(void) { return [UIColor colorWithRed:0.16f green:0.57f blue:0.53f alpha:1]; }
static UIColor *Ink(void) { return [UIColor colorWithWhite:0.25f alpha:1]; }
static UIFont *Thin(CGFloat size) { return [UIFont fontWithName:@"HelveticaNeue-Light" size:size] ?: [UIFont systemFontOfSize:size]; }

static void Shade(CGContextRef c, CGRect r, const CGFloat *colors, const CGFloat *places, size_t n) {
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGGradientRef g = CGGradientCreateWithColorComponents(space, colors, places, n);
    CGContextDrawLinearGradient(c, g, CGPointMake(0, CGRectGetMinY(r)), CGPointMake(0, CGRectGetMaxY(r)), 0);
    CGGradientRelease(g);
    CGColorSpaceRelease(space);
}
static UIImage *Plate(BOOL down) {
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(16, 46), NO, 0);
    CGContextRef c = UIGraphicsGetCurrentContext();
    CGRect r = CGRectMake(0.5f, 0.5f, 15, 45);
    UIBezierPath *edge = [UIBezierPath bezierPathWithRoundedRect:r cornerRadius:3];
    CGContextSaveGState(c);
    [edge addClip];
    const CGFloat up[] = {1, 1, 1, 1, 0.93f, 0.92f, 0.94f, 1, 0.84f, 0.83f, 0.85f, 1}, pressed[] = {0.72f, 0.82f, 0.81f, 1, 0.78f, 0.87f, 0.86f, 1, 0.84f, 0.91f, 0.90f, 1}, at[] = {0, 0.5f, 1};
    Shade(c, r, down ? pressed : up, at, 3);
    CGContextRestoreGState(c);
    [[UIColor colorWithWhite:0.68f alpha:1] setStroke];
    [edge stroke];
    UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return [i resizableImageWithCapInsets:UIEdgeInsetsMake(5, 5, 5, 5)];
}

typedef enum { SignSeekDown, SignStepDown, SignStepUp, SignSeekUp, SignSpeaker, SignPlug, SignMute, SignPower, SignCross, SignTick } Sign;

static void Triangle(UIBezierPath *p, CGFloat x, CGFloat w, CGFloat h) {       // w below 0 points to the left
    [p moveToPoint:CGPointMake(x, -h / 2)];
    [p addLineToPoint:CGPointMake(x + w, 0)];
    [p addLineToPoint:CGPointMake(x, h / 2)];
    [p closePath];
}
static UIImage *Picture(Sign sign, UIColor *color) {
    CGFloat side = 32;
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(side, side), NO, 0);
    CGContextTranslateCTM(UIGraphicsGetCurrentContext(), side / 2, side / 2);
    [color set];
    UIBezierPath *fill = [UIBezierPath bezierPath], *line = [UIBezierPath bezierPath];
    line.lineWidth = 2;
    CGFloat way = sign == SignSeekDown || sign == SignStepDown ? -1 : 1;
    switch (sign) {
        case SignSeekDown: case SignSeekUp:
            Triangle(fill, -13 * way, 13 * way, 15);
            Triangle(fill, 0, 13 * way, 15);
            break;
        case SignStepDown: case SignStepUp:
            Triangle(fill, -8 * way, 12 * way, 15);
            [fill appendPath:[UIBezierPath bezierPathWithRect:CGRectMake(way > 0 ? 5 : -8, -7.5f, 3, 15)]];
            break;
        case SignSpeaker:                                                       // the phone with its waves
            [line appendPath:[UIBezierPath bezierPathWithRoundedRect:CGRectMake(-12, -10, 11, 20) cornerRadius:2]];
            [fill appendPath:[UIBezierPath bezierPathWithRect:CGRectMake(-10, -7, 7, 11)]];
            for (int i = 0; i < 3; i++) {
                UIBezierPath *wave = [UIBezierPath bezierPathWithArcCenter:CGPointMake(0, 0) radius:4 + 4 * i startAngle:-0.8f endAngle:0.8f clockwise:YES];
                wave.lineWidth = 1.8f;
                [wave stroke];
            }
            break;
        case SignPlug: {                                                        // headphones
            [line appendPath:[UIBezierPath bezierPathWithArcCenter:CGPointMake(0, 1) radius:10 startAngle:(CGFloat)M_PI endAngle:0 clockwise:YES]];
            [fill appendPath:[UIBezierPath bezierPathWithRoundedRect:CGRectMake(-12, 1, 6, 10) cornerRadius:2]];
            [fill appendPath:[UIBezierPath bezierPathWithRoundedRect:CGRectMake(6, 1, 6, 10) cornerRadius:2]];
            break;
        }
        case SignMute:
            [fill moveToPoint:CGPointMake(-13, -4)];
            [fill addLineToPoint:CGPointMake(-8, -4)];
            [fill addLineToPoint:CGPointMake(-1, -10)];
            [fill addLineToPoint:CGPointMake(-1, 10)];
            [fill addLineToPoint:CGPointMake(-8, 4)];
            [fill addLineToPoint:CGPointMake(-13, 4)];
            [fill closePath];
            [line appendPath:[UIBezierPath bezierPathWithOvalInRect:CGRectMake(2, -5.5f, 11, 11)]];
            [line moveToPoint:CGPointMake(4, 3.5f)];
            [line addLineToPoint:CGPointMake(11, -3.5f)];
            break;
        case SignPower:
            [line appendPath:[UIBezierPath bezierPathWithArcCenter:CGPointZero radius:9 startAngle:-0.95f endAngle:(CGFloat)M_PI + 0.95f clockwise:YES]];
            [line moveToPoint:CGPointMake(0, -12)];
            [line addLineToPoint:CGPointMake(0, -2)];
            break;
        case SignCross:
            line.lineWidth = 4;
            [line moveToPoint:CGPointMake(-6, -6)];
            [line addLineToPoint:CGPointMake(6, 6)];
            [line moveToPoint:CGPointMake(6, -6)];
            [line addLineToPoint:CGPointMake(-6, 6)];
            break;
        case SignTick:
            line.lineWidth = 3.5f;
            [line moveToPoint:CGPointMake(-9, 0)];
            [line addLineToPoint:CGPointMake(-3, 6)];
            [line addLineToPoint:CGPointMake(10, -7)];
            break;
    }
    [fill fill];
    [line stroke];
    UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return i;
}
static UIButton *Key(CGRect frame, id target, SEL action) {
    static UIImage *up, *down;
    if (!up) { up = Plate(NO); down = Plate(YES); }
    UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
    b.frame = frame;
    [b setBackgroundImage:up forState:UIControlStateNormal];
    [b setBackgroundImage:down forState:UIControlStateHighlighted];
    [b setBackgroundImage:down forState:UIControlStateSelected];
    [b setBackgroundImage:down forState:UIControlStateSelected | UIControlStateHighlighted];
    [b setTitleColor:Ink() forState:UIControlStateNormal];
    b.titleLabel.adjustsFontSizeToFitWidth = YES;
    [b addTarget:target action:action forControlEvents:UIControlEventTouchUpInside];
    return b;
}

// The dark panel behind everything, with the two waves; and the bars left and right of the frequency.
@interface FMPanel : UIView
@property (nonatomic) int bars;     // 0..10
@property (nonatomic) BOOL lit;
@end
@implementation FMPanel
- (void)setBars:(int)bars { if (bars != _bars) { _bars = bars; [self setNeedsDisplayInRect:CGRectMake(0, 56, self.bounds.size.width, 66)]; } }
- (void)setLit:(BOOL)lit { if (lit != _lit) { _lit = lit; [self setNeedsDisplay]; } }
- (void)drawRect:(CGRect)dirty {
    CGContextRef c = UIGraphicsGetCurrentContext();
    CGRect b = self.bounds;
    const CGFloat colors[] = {0, 0.02f, 0.03f, 1, 0.06f, 0.22f, 0.26f, 1, 0.02f, 0.10f, 0.13f, 1}, at[] = {0, 0.55f, 1};
    Shade(c, b, colors, at, 3);
    CGFloat w = b.size.width, y = 88;
    [[UIColor colorWithRed:0.35f green:0.60f blue:0.62f alpha:self.lit ? 0.45f : 0.2f] setStroke];
    for (int i = -1; i <= 1; i += 2) {
        UIBezierPath *wave = [UIBezierPath bezierPath];
        [wave moveToPoint:CGPointMake(18, y)];
        [wave addCurveToPoint:CGPointMake(w / 2, y) controlPoint1:CGPointMake(w * 0.22f, y - 40 * i) controlPoint2:CGPointMake(w * 0.34f, y - 34 * i)];
        [wave addCurveToPoint:CGPointMake(w - 18, y) controlPoint1:CGPointMake(w * 0.66f, y + 34 * i) controlPoint2:CGPointMake(w * 0.78f, y + 40 * i)];
        [wave stroke];
        [[UIBezierPath bezierPathWithOvalInRect:CGRectMake(i < 0 ? 10 : w - 18, y - 4, 8, 8)] stroke];
    }
    for (int i = 0; i < 10; i++) {
        [[UIColor colorWithWhite:1 alpha:self.lit && i < self.bars ? 0.95f : 0.13f] setFill];
        CGFloat top = 88 + 24 - 5 * (i + 1);
        CGContextFillRect(c, CGRectMake(44, top, 13, 3.5f));
        CGContextFillRect(c, CGRectMake(w - 57, top, 13, 3.5f));
    }
}
@end

// The sliding scale: 9 points for each 0.1 MHz.
enum { Tick = 9 };
@interface FMScale : UIView
@end
@implementation FMScale
- (void)drawRect:(CGRect)dirty {
    int first = MAX(0, (int)(dirty.origin.x / Tick) - 4), last = MIN((High - Low) / Step, (int)(CGRectGetMaxX(dirty) / Tick) + 4);
    CGContextRef c = UIGraphicsGetCurrentContext();
    UIFont *font = Thin(13);
    for (int i = first; i <= last; i++) {
        int khz = Low + i * Step;
        BOOL whole = khz % 1000 == 0, half = khz % 500 == 0;
        [[UIColor colorWithWhite:1 alpha:whole ? 0.9f : half ? 0.6f : 0.3f] set];
        CGContextFillRect(c, CGRectMake(i * Tick + Tick / 2.0f - 0.5f, 4, 1, whole ? 18 : half ? 13 : 8));
        if (whole) [[NSString stringWithFormat:@"%d", khz / 1000] drawInRect:CGRectMake(i * Tick - 20, 25, 40 + Tick, 18) withFont:font lineBreakMode:NSLineBreakByClipping alignment:NSTextAlignmentCenter];
    }
}
@end

// ---- one saved station in the list ----
@interface FMRow : UITableViewCell
@property (strong, nonatomic) UILabel *number, *place, *title;
@property (strong, nonatomic) UIButton *cross, *tick;
@end
@implementation FMRow
@end

@interface FMScreen : UIViewController <UIScrollViewDelegate, UITableViewDataSource, UITableViewDelegate, UIActionSheetDelegate, UIAlertViewDelegate>
@end

@implementation FMScreen {
    FMPanel *_panel;
    UILabel *_name, *_frequency, *_unit, *_text;
    UIView *_dot, *_keys;
    UIScrollView *_slide;
    UIButton *_power, *_speaker, *_mono, *_mute, *_left, *_right;
    NSMutableArray *_quick;                 // the six keys
    UITableView *_list;
    NSTimer *_timer;
    NSMutableArray *_saved;                 // 20 of { khz, name }; khz 0 = empty
    AVAudioPlayer *_silence;
    NSDictionary *_now;                     // what the receiver said last
    int _khz;                               // the frequency shown
    BOOL _dragging, _wanted, _resume, _quiet, _begun, _reading, _again, _still;     // _still: the menu is moving, nothing else is drawn
    int _asked, _pending;                   // "done" when a frequency was asked for; until it moves on, our own number counts
    CFAbsoluteTime _askedAt;
    BOOL _scanning;                         // scan and save
    int _scanDone, _scanLast;               // _scanLast: -2 not begun, -1 on the way to the upper end, 0 first search, else the last find
    NSMutableArray *_found;
    NSString *_shown;                       // on the lock screen
}

// ---- layout ----
- (UILabel *)label:(CGRect)frame size:(CGFloat)size {
    UILabel *l = [[UILabel alloc] initWithFrame:frame];
    l.backgroundColor = [UIColor clearColor];
    l.textColor = [UIColor whiteColor];
    l.font = Thin(size);
    l.textAlignment = NSTextAlignmentCenter;
    l.adjustsFontSizeToFitWidth = YES;
    [_panel addSubview:l];
    return l;
}
- (UIButton *)sign:(Sign)sign frame:(CGRect)frame action:(SEL)action says:(NSString *)says {
    UIButton *b = Key(frame, self, action);
    [b setImage:Picture(sign, Ink()) forState:UIControlStateNormal];
    b.accessibilityLabel = says;
    [_keys addSubview:b];
    return b;
}
- (UIButton *)word:(CGRect)frame action:(SEL)action {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
    b.frame = frame;
    b.titleLabel.font = [UIFont boldSystemFontOfSize:16];
    b.titleLabel.adjustsFontSizeToFitWidth = YES;
    [b setTitleColor:Teal() forState:UIControlStateHighlighted];
    [b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:b];
    return b;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    CGFloat w = self.view.bounds.size.width, h = self.view.bounds.size.height;
    self.view.backgroundColor = [UIColor blackColor];
    NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
    _khz = (int)[d integerForKey:@"khz"];
    if (_khz < Low || _khz > High) _khz = Low;
    _saved = [([d arrayForKey:@"stations"] ?: @[]) mutableCopy];
    while (_saved.count < Presets) [_saved addObject:@{@"khz": @0, @"name": @""}];

    CGFloat top = 210, bar = 42;
    _panel = [[FMPanel alloc] initWithFrame:CGRectMake(0, 0, w, top)];
    [self.view addSubview:_panel];
    _name = [self label:CGRectMake(56, 14, w - 112, 28) size:22];
    UIView *rule = [[UIView alloc] initWithFrame:CGRectMake(w / 2 - 60, 46, 120, 1)];
    rule.backgroundColor = Teal();
    [_panel addSubview:rule];
    _frequency = [self label:CGRectMake(62, 60, w - 124, 56) size:50];
    _frequency.adjustsFontSizeToFitWidth = NO;
    _unit = [self label:CGRectMake(w - 92, 90, 34, 18) size:13];
    _unit.textColor = [UIColor colorWithWhite:0.6f alpha:1];
    _unit.text = @"MHz";
    _dot = [[UIView alloc] initWithFrame:CGRectMake(w - 84, 68, 15, 15)];
    _dot.layer.cornerRadius = 7.5f;
    _dot.backgroundColor = Teal();
    [_panel addSubview:_dot];
    _text = [self label:CGRectMake(12, 122, w - 24, 34) size:13];
    _text.numberOfLines = 2;
    _text.adjustsFontSizeToFitWidth = NO;
    _text.textColor = [UIColor colorWithWhite:0.85f alpha:1];

    CGFloat length = ((High - Low) / Step + 1) * Tick;
    _slide = [[UIScrollView alloc] initWithFrame:CGRectMake(0, 162, w, 46)];
    _slide.contentSize = CGSizeMake(length, 46);
    _slide.contentInset = UIEdgeInsetsMake(0, w / 2 - Tick / 2.0f, 0, w / 2 - Tick / 2.0f);
    _slide.showsHorizontalScrollIndicator = NO;
    _slide.decelerationRate = UIScrollViewDecelerationRateFast;
    _slide.accessibilityLabel = L(@"Frequency");
    FMScale *scale = [[FMScale alloc] initWithFrame:CGRectMake(0, 0, length, 46)];
    scale.backgroundColor = [UIColor clearColor];
    [_slide addSubview:scale];
    _slide.contentOffset = [self placeOf:_khz];
    _slide.delegate = self;
    [_panel addSubview:_slide];
    UIView *needle = [[UIView alloc] initWithFrame:CGRectMake(w / 2 - 1, 162, 2, 28)];
    needle.backgroundColor = [UIColor colorWithRed:0.35f green:0.95f blue:0.85f alpha:1];
    needle.userInteractionEnabled = NO;
    [_panel addSubview:needle];

    _power = [UIButton buttonWithType:UIButtonTypeCustom];
    _power.frame = CGRectMake(w - 52, 2, 48, 48);
    [_power setImage:Picture(SignPower, [UIColor colorWithWhite:0.55f alpha:1]) forState:UIControlStateNormal];
    [_power setImage:Picture(SignPower, [UIColor whiteColor]) forState:UIControlStateSelected];
    _power.accessibilityLabel = L(@"Radio on or off");
    [_power addTarget:self action:@selector(power) forControlEvents:UIControlEventTouchUpInside];
    [_panel addSubview:_power];

    CGRect lower = CGRectMake(0, top, w, h - top - bar);
    _keys = [[UIView alloc] initWithFrame:lower];
    _keys.backgroundColor = [UIColor colorWithRed:0.93f green:0.92f blue:0.94f alpha:1];
    [self.view addSubview:_keys];
    CGFloat gap = 5, y = 6, four = (w - 5 * gap) / 4, three = (w - 4 * gap) / 3, high = floorf((lower.size.height - 6 * gap - 4) / 4.6f), small = floorf(high * 0.75f);
    const Sign signs[4] = {SignSeekDown, SignStepDown, SignStepUp, SignSeekUp};
    NSArray *says = @[L(@"Previous station"), L(@"Lower"), L(@"Higher"), L(@"Next station")];
    const SEL actions[4] = {@selector(seekDown), @selector(stepDown), @selector(stepUp), @selector(seekUp)};
    for (int i = 0; i < 4; i++) [self sign:signs[i] frame:CGRectMake(gap + i * (four + gap), y, four, high) action:actions[i] says:says[i]];
    y += high + gap;
    _speaker = [self sign:SignSpeaker frame:CGRectMake(gap, y, three, high) action:@selector(speaker) says:L(@"Speaker")];
    _mono = Key(CGRectMake(gap * 2 + three, y, three, high), self, @selector(mono));
    _mono.titleLabel.font = Thin(16);
    [_mono setTitle:L(@"Mono") forState:UIControlStateNormal];
    [_keys addSubview:_mono];
    _mute = [self sign:SignMute frame:CGRectMake(gap * 3 + three * 2, y, three, high) action:@selector(mute) says:L(@"Mute")];
    y += high + gap + 4;
    _quick = [NSMutableArray array];
    for (int i = 0; i < OnScreen; i++) {
        UIButton *b = Key(CGRectMake(gap + i % 3 * (three + gap), y + i / 3 * (small + gap), three, small), self, @selector(quick:));
        b.tag = i;
        b.titleLabel.font = [UIFont systemFontOfSize:16];
        b.contentHorizontalAlignment = UIControlContentHorizontalAlignmentRight;
        b.contentEdgeInsets = UIEdgeInsetsMake(0, 24, 0, 8);
        UILabel *n = [[UILabel alloc] initWithFrame:CGRectMake(8, 0, 16, small)];
        n.backgroundColor = [UIColor clearColor];
        n.textColor = Teal();
        n.font = [UIFont systemFontOfSize:12];
        n.text = [NSString stringWithFormat:@"%d", i + 1];
        [b addSubview:n];
        [b addGestureRecognizer:[[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(held:)]];
        [_keys addSubview:b];
        [_quick addObject:b];
    }
    _list = [[UITableView alloc] initWithFrame:lower style:UITableViewStylePlain];
    _list.backgroundColor = _keys.backgroundColor;
    _list.rowHeight = 40;
    _list.dataSource = self;
    _list.delegate = self;
    _list.hidden = YES;
    [self.view addSubview:_list];
    _left = [self word:CGRectMake(0, h - bar, w / 2, bar) action:@selector(turn)];
    [_left setTitle:L(@"Presets") forState:UIControlStateNormal];
    _right = [self word:CGRectMake(w / 2, h - bar, w / 2, bar) action:@selector(menu)];
    [_right setTitle:L(@"Menu") forState:UIControlStateNormal];
    [self showStations];

    NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
    [center addObserver:self selector:@selector(interrupted:) name:AVAudioSessionInterruptionNotification object:nil];
    [center addObserver:self selector:@selector(front) name:UIApplicationDidBecomeActiveNotification object:nil];
    [center addObserver:self selector:@selector(back) name:UIApplicationDidEnterBackgroundNotification object:nil];

    // 75 us where the stations are sent with it (Americas, Korea); 50 us elsewhere
    NSString *country = [[NSLocale currentLocale] objectForKey:NSLocaleCountryCode];
    Tell(@{@"look": @1, @"us": @([@[@"US", @"CA", @"MX", @"KR"] containsObject:country ?: @""] ? 1 : 0)});
    [self draw];
    [self look];
    [self clock:0.4];
}
/* "107.3 MHz" stands in the middle as one: number, gap, unit. The stereo dot keeps its place over the unit. */
- (void)number:(int)khz {
    NSString *s = MHz(khz);
    if ([s isEqualToString:_frequency.text]) return;
    CGFloat w = _panel.bounds.size.width, n = ceilf([s sizeWithFont:_frequency.font].width), u = ceilf([_unit.text sizeWithFont:_unit.font].width), gap = 5;
    CGFloat x = floorf((w - n - gap - u) / 2);
    _frequency.text = s;
    _frequency.frame = CGRectMake(x, 60, n, 56);
    _unit.frame = CGRectMake(x + n + gap, 90, u, 18);
    _dot.center = CGPointMake(x + n + gap + u / 2, 75.5f);
}
- (BOOL)shouldAutorotate { return NO; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
- (BOOL)canBecomeFirstResponder { return YES; }

// ---- time ----
- (void)clock:(NSTimeInterval)seconds {
    [_timer invalidate];
    _timer = [NSTimer scheduledTimerWithTimeInterval:seconds target:self selector:@selector(look) userInfo:nil repeats:YES];
}
- (void)front { [self clock:0.4]; [self look]; }
- (void)back { [self clock:_scanning ? 0.4 : 3]; }        // only for the lock screen and an end that came from the kernel

// ---- on and off ----
- (BOOL)hold {                                            // silence that plays without end; on the queue Sound()
    if (!_silence) {
        enum { Rate = 8000, Bytes = Rate * 2 * 2 };
        struct { char riff[4]; uint32_t size; char wave[8]; uint32_t n; uint16_t kind, channels; uint32_t rate, second; uint16_t block, bits; char data[4]; uint32_t bytes; } head =
            {{'R', 'I', 'F', 'F'}, 36 + Bytes, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, 1, Rate, Rate * 2, 2, 16, {'d', 'a', 't', 'a'}, Bytes};
        NSMutableData *wav = [NSMutableData dataWithBytes:&head length:sizeof(head)];
        [wav increaseLengthBy:Bytes];
        _silence = [[AVAudioPlayer alloc] initWithData:wav error:NULL];
        _silence.numberOfLoops = -1;
    }
    AVAudioSession *s = [AVAudioSession sharedInstance];
    [s setCategory:AVAudioSessionCategoryPlayback error:NULL];
    return [s setActive:YES error:NULL] && [_silence play];
}
- (void)start {
    _wanted = YES;
    dispatch_async(Sound(), ^{ if (![self hold]) NSLog(@"HD2Radio: no sound session, the radio may stop with the screen off"); });
    [self ask:@{@"on": @1, @"khz": @(_khz), @"mute": @(_quiet)}];
}
- (void)stop {
    if (_scanning) [self scanEnd];
    _wanted = NO;
    Tell(@{@"on": @0});
    dispatch_async(Sound(), ^{
        [_silence stop];
        [[AVAudioSession sharedInstance] setActive:NO withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:NULL];
    });
}
- (void)power { _resume = NO; if (_wanted) [self stop]; else [self start]; [self look]; }
- (void)interrupted:(NSNotification *)n {
    if ([n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeBegan) {     // an alarm, or other music
        if (!_wanted) return;
        _resume = YES;
        [self stop];
    } else if (_resume) {
        _resume = NO;
        if ([n.userInfo[AVAudioSessionInterruptionOptionKey] unsignedIntegerValue] & AVAudioSessionInterruptionOptionShouldResume) [self start];
    }
    [self look];
}
- (void)remoteControlReceivedWithEvent:(UIEvent *)e {
    switch (e.subtype) {
        case UIEventSubtypeRemoteControlPlay: if (!_wanted) [self power]; break;
        case UIEventSubtypeRemoteControlPause: case UIEventSubtypeRemoteControlStop: if (_wanted) [self power]; break;
        case UIEventSubtypeRemoteControlTogglePlayPause: [self power]; break;
        case UIEventSubtypeRemoteControlNextTrack: [self beside:1]; break;
        case UIEventSubtypeRemoteControlPreviousTrack: [self beside:-1]; break;
        default: break;
    }
}
- (void)beside:(int)way {                                 // next saved station up or down the band; without any, a search
    int best = 0, edge = 0;
    for (NSDictionary *s in _saved) {
        int k = Number(s, @"khz");
        if (!k) continue;
        if ((k - _khz) * way > 0 && (!best || (best - k) * way > 0)) best = k;
        if (!edge || (edge - k) * way > 0) edge = k;
    }
    if (best || edge) [self tune:best ?: edge]; else [self seek:way > 0 ? 1 : 2];
}

// ---- tuning ----
- (void)ask:(NSDictionary *)wish {                        // a frequency, or on: until the receiver has done it, our own number counts
    _askedAt = CFAbsoluteTimeGetCurrent();
    _pending++;
    dispatch_async(Chip(), ^{
        int done = Number(Receiver(), @"done");
        BOOL ok = Set(wish);
        dispatch_async(dispatch_get_main_queue(), ^{
            _pending--;
            _asked = done;
            if (!ok && wish[@"on"]) { [self stop]; [self look]; }
        });
    });
}
- (CGPoint)placeOf:(int)khz {
    return CGPointMake((khz - Low) / Step * Tick + Tick / 2.0f - self.view.bounds.size.width / 2, 0);
}
- (void)show:(int)khz {
    if (khz != _khz) { _khz = khz; [[NSUserDefaults standardUserDefaults] setInteger:khz forKey:@"khz"]; }
    [self number:khz];
    if (!_dragging && fabsf(_slide.contentOffset.x - [self placeOf:khz].x) > 0.5f) {
        _slide.delegate = nil;                            // not a finger: does not tune
        _slide.contentOffset = [self placeOf:khz];
        _slide.delegate = self;
    }
    for (UIButton *b in _quick) b.selected = Number(_saved[b.tag], @"khz") == khz;
}
- (void)tune:(int)khz {
    if (_scanning) return;
    khz = MIN(High, MAX(Low, khz));
    if (_wanted) [self ask:@{@"khz": @(khz)}];
    [self show:khz];
    [self look];
}
- (void)seek:(int)way {
    if (_scanning) return;
    if (!_wanted) [self tune:_khz + (way == 1 ? Step : -Step)]; else Tell(@{@"seek": @(way)});
}
- (void)seekDown { [self seek:2]; }
- (void)seekUp { [self seek:1]; }
- (void)stepDown { [self tune:_khz <= Low ? High : _khz - Step]; }
- (void)stepUp { [self tune:_khz >= High ? Low : _khz + Step]; }
- (int)under:(CGFloat)x {
    int i = (int)floorf((x + self.view.bounds.size.width / 2) / Tick);
    return Low + MIN((High - Low) / Step, MAX(0, i)) * Step;
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)s { if (s == _slide) _dragging = YES; }
- (void)scrollViewDidScroll:(UIScrollView *)s { if (s == _slide && _dragging) [self number:[self under:s.contentOffset.x]]; }
- (void)scrollViewWillEndDragging:(UIScrollView *)s withVelocity:(CGPoint)v targetContentOffset:(inout CGPoint *)to {
    if (s == _slide) to->x = [self placeOf:[self under:to->x]].x;
}
- (void)scrollViewDidEndDragging:(UIScrollView *)s willDecelerate:(BOOL)more { if (s == _slide && !more) [self let]; }
- (void)scrollViewDidEndDecelerating:(UIScrollView *)s { if (s == _slide) [self let]; }
- (void)let { _dragging = NO; [self tune:[self under:_slide.contentOffset.x]]; }

// ---- the three switches ----
- (void)speaker { Tell(@{@"speaker": @(!Number(_now, @"speaker"))}); [self look]; }
- (void)mono { Tell(@{@"mono": @(!Number(_now, @"mono"))}); [self look]; }
- (void)mute { _quiet = !_quiet; Tell(@{@"mute": @(_quiet)}); [self look]; }

// ---- saved stations ----
- (void)showStations {
    for (UIButton *b in _quick) {
        int k = Number(_saved[b.tag], @"khz");
        [b setTitle:k ? MHz(k) : @"\u2013" forState:UIControlStateNormal];
        b.selected = k == _khz;
    }
    [_list reloadData];
}
- (void)keep { [[NSUserDefaults standardUserDefaults] setObject:_saved forKey:@"stations"]; [self showStations]; }
- (NSString *)stationName { return Number(_now, @"state") == StateOn ? RDSText(_now[@"ps"], 8) : @""; }
- (void)save:(NSInteger)i { _saved[i] = @{@"khz": @(_khz), @"name": [self stationName]}; [self keep]; }
- (void)quick:(UIButton *)b {
    int k = Number(_saved[b.tag], @"khz");
    if (k) [self tune:k]; else [self save:b.tag];
}
- (void)held:(UILongPressGestureRecognizer *)g { if (g.state == UIGestureRecognizerStateBegan && !_scanning) [self save:g.view.tag]; }
- (void)turn {
    _list.hidden = !_list.hidden;
    [_left setTitle:_list.hidden ? L(@"Presets") : L(@"Back") forState:UIControlStateNormal];
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section { return Presets; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)at {
    FMRow *r = [t dequeueReusableCellWithIdentifier:@"station"];
    CGFloat w = t.bounds.size.width;
    if (!r) {
        r = [[FMRow alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"station"];
        UILabel *all[3];
        const CGRect frames[3] = {{{8, 0}, {26, 40}}, {{36, 0}, {90, 40}}, {{130, 0}, {w - 232, 40}}};
        for (int i = 0; i < 3; i++) {
            UILabel *l = all[i] = [[UILabel alloc] initWithFrame:frames[i]];
            l.backgroundColor = [UIColor clearColor];
            l.font = i == 1 ? [UIFont systemFontOfSize:19] : [UIFont systemFontOfSize:14];
            l.textColor = i ? Ink() : Teal();
            [r.contentView addSubview:l];
        }
        r.number = all[0];
        r.place = all[1];
        r.title = all[2];
        r.cross = Key(CGRectMake(w - 98, 3, 44, 34), self, @selector(clear:));
        [r.cross setImage:Picture(SignCross, Ink()) forState:UIControlStateNormal];
        r.cross.accessibilityLabel = L(@"Delete station");
        r.tick = Key(CGRectMake(w - 50, 3, 44, 34), self, @selector(tick:));
        [r.tick setImage:Picture(SignTick, Ink()) forState:UIControlStateNormal];
        r.tick.accessibilityLabel = L(@"Save this frequency here");
        [r.contentView addSubview:r.cross];
        [r.contentView addSubview:r.tick];
        r.selectionStyle = UITableViewCellSelectionStyleGray;
    }
    NSDictionary *s = _saved[at.row];
    int k = Number(s, @"khz");
    r.number.text = [NSString stringWithFormat:@"%d", (int)at.row + 1];
    r.place.text = k ? MHz(k) : @"";
    r.title.text = s[@"name"];
    r.cross.enabled = k != 0;
    r.cross.tag = r.tick.tag = at.row;
    return r;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)at {
    [t deselectRowAtIndexPath:at animated:YES];
    int k = Number(_saved[at.row], @"khz");
    if (k) [self tune:k];
}
- (void)clear:(UIButton *)b { _saved[b.tag] = @{@"khz": @0, @"name": @""}; [self keep]; }
- (void)tick:(UIButton *)b { [self save:b.tag]; }

// ---- menu, scan and save ----
- (void)menu {
    if (_scanning) { [self scanEnd]; return; }
    UIActionSheet *s = [[UIActionSheet alloc] initWithTitle:nil delegate:self cancelButtonTitle:L(@"Cancel") destructiveButtonTitle:nil
        otherButtonTitles:L(@"Scan and save"), Number(_now, @"speaker") ? L(@"Listen with headphones") : L(@"Listen on the speaker"), _wanted ? L(@"Turn the radio off") : L(@"Turn the radio on"), nil];
    s.actionSheetStyle = UIActionSheetStyleBlackTranslucent;
    _still = YES;                                         // nothing else is drawn while it comes up or goes away
#ifdef FMLOG
    [self trace:@"menu"];
#endif
    [s showInView:self.view];
}
- (void)didPresentActionSheet:(UIActionSheet *)s {
    _still = NO;
#ifdef FMLOG
    [self trace:nil];
#endif
}
- (void)actionSheet:(UIActionSheet *)s willDismissWithButtonIndex:(NSInteger)i {
    _still = YES;
#ifdef FMLOG
    [self trace:@"away"];
#endif
}
- (void)actionSheet:(UIActionSheet *)s didDismissWithButtonIndex:(NSInteger)i {
    NSInteger first = s.firstOtherButtonIndex;
    _still = NO;
#ifdef FMLOG
    [self trace:nil];
#endif
    if (i == s.cancelButtonIndex) return;
    if (i == first + 1) [self speaker];
    else if (i == first + 2) [self power];
    else if (i == first) {
        BOOL any = NO;
        for (NSDictionary *n in _saved) any |= Number(n, @"khz") != 0;
        if (!any) { [self scan]; return; }
        [[[UIAlertView alloc] initWithTitle:L(@"Scan and save") message:L(@"The stations saved now are replaced by those that are found.") delegate:self cancelButtonTitle:L(@"Cancel") otherButtonTitles:L(@"Scan"), nil] show];
    }
}
- (void)alertView:(UIAlertView *)a didDismissWithButtonIndex:(NSInteger)i { if (i != a.cancelButtonIndex) [self scan]; }
- (void)scan {                                            // from the lower end upwards, one search after the other
    if (!_wanted) [self start];
    if (!_wanted) return;
    _scanning = YES;
    _scanLast = -2;
    _found = [NSMutableArray array];
    [_right setTitle:L(@"Stop") forState:UIControlStateNormal];
    [self look];
}
- (void)scanStep {
    if (Number(_now, @"state") != StateOn) return;
    int done = Number(_now, @"done"), khz = Number(_now, @"khz");
    if (_scanLast == -2) {                                  // a station right at the lower end is behind the search: begin at the upper end
        _scanLast = -1;
        _scanDone = done;
        Tell(@{@"khz": @(High)});
        return;
    }
    if (done == _scanDone) return;
    if (_scanLast >= 0) {
        if (Number(_now, @"nofind") || khz <= _scanLast || _found.count >= Presets) { [self scanEnd]; return; }
        [_found addObject:@{@"khz": @(khz), @"name": @""}];
        _scanLast = khz;
        if (_found.count >= Presets || khz >= High) { [self scanEnd]; return; }
    } else _scanLast = 0;
    _scanDone = done;
    Tell(@{@"seek": @1});
}
- (void)scanEnd {
    _scanning = NO;
    [_right setTitle:L(@"Menu") forState:UIControlStateNormal];
    if (_found.count) {
        while (_found.count < Presets) [_found addObject:@{@"khz": @0, @"name": @""}];
        _saved = _found;
        [self keep];
        [self tune:Number(_saved[0], @"khz")];
    }
    _found = nil;
}

// ---- what the receiver says ----
- (void)look {
    if (_reading) { _again = YES; return; }               // one question at a time; asked meanwhile: once more afterwards
    _reading = YES;
    BOOL off = !_wanted;
    dispatch_async(Chip(), ^{
        if (off) Set(@{@"look": @1});                     // headphones in or out
        NSDictionary *now = Receiver();
        dispatch_async(dispatch_get_main_queue(), ^{
            _reading = NO;
            _now = now;
            if (!_begun) {
                _begun = YES;
                if (Number(_now, @"jack") == 2 && !_wanted) [self start];       // as HTC's: with headphones in, it plays at once
            }
            if (!_still) [self draw];
            if (_again) { _again = NO; [self look]; }
        });
    });
}
- (void)draw {
    int state = Number(_now, @"state"), error = Number(_now, @"error"), jack = Number(_now, @"jack"), rssi = Number(_now, @"rssi");
    if (_wanted && state == StateOff && CFAbsoluteTimeGetCurrent() - _askedAt > 3) [self stop];       // the kernel gave up, or nothing plugged in for ten minutes
    BOOL on = _wanted && state != StateOff;
    if (_scanning && on) [self scanStep];
    if (on && !_dragging && !_pending && (Number(_now, @"done") != _asked || CFAbsoluteTimeGetCurrent() - _askedAt > 4) && state != StateTuning && state != StateStarting) [self show:Number(_now, @"khz")];
    else if (!_dragging) [self show:_khz];

    NSString *name = on ? [self stationName] : @"", *text = @"";
    if (!name.length) for (NSDictionary *s in _saved) if (Number(s, @"khz") == _khz && [s[@"name"] length]) { name = s[@"name"]; break; }
    if (!name.length) name = L(@"FM Radio");
    if (!_now) text = L(@"This system has no FM radio driver.");
    else if (jack == 1) text = L(@"Plug in headphones. Their cable is the antenna.");
    else if (error == 1) text = L(@"The FM receiver does not answer.");
    else if (error) text = L(@"The sound path for the radio does not open.");
    else if (_scanning) text = [NSString stringWithFormat:L(@"Scanning, %d stations found"), (int)_found.count];
    else if (on && state == StateStarting) text = L(@"Turning on\u2026");
    else if (on && state == StateSeeking) text = L(@"Searching\u2026");
    else if (on && Number(_now, @"nofind")) text = L(@"No station found");
    else if (on && state == StateOn) text = RDSText(_now[@"rt"], Number(_now, @"rtlen"));
    _name.text = name;
    _text.text = text;
    _frequency.alpha = on ? 1 : 0.45f;
    _dot.alpha = on && Number(_now, @"stereo") && !Number(_now, @"mono") ? 1 : 0.15f;
    _power.selected = on;
    _panel.lit = on;
    // the unit of the number is not published for this chip: below zero it is taken as dBm (-105 nothing, -55 full), else as 0..75
    _panel.bars = MIN(10, MAX(0, rssi < 0 ? (rssi + 105) / 5 : rssi / 7));
    BOOL loud = Number(_now, @"speaker") != 0;
    if (loud != _speaker.selected) _speaker.selected = loud;
    _mono.selected = Number(_now, @"mono") != 0;
    _mute.selected = _quiet;
    [self lockScreen:on ? [NSString stringWithFormat:@"%@\n%@ MHz", name, MHz(_khz)] : nil];
}
#ifdef FMLOG
/* Test build only: how long the main thread stands still while the menu comes up. */
static double beganAt, lastAt, worst;
static int beats;
static CADisplayLink *beater;
- (void)trace:(NSString *)name {
    if (name) { beganAt = lastAt = Clock(); worst = beats = 0; beater = [CADisplayLink displayLinkWithTarget:self selector:@selector(beat)]; [beater addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes]; NSLog(@"HD2Radio %@", name); }
    else if (beater) { [beater invalidate]; beater = nil; NSLog(@"HD2Radio there after %d ms, %d beats, longest pause %d ms", (int)(Clock() - beganAt), beats, (int)worst); }
}
- (void)beat { double n = Clock(); worst = MAX(worst, n - lastAt); lastAt = n; beats++; }
#endif
- (void)lockScreen:(NSString *)what {
    if (what == _shown || [what isEqualToString:_shown]) return;
    _shown = what;
    NSArray *two = [what componentsSeparatedByString:@"\n"];
    [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = what ? @{MPMediaItemPropertyTitle: two[0], MPMediaItemPropertyArtist: two[1]} : nil;
}
@end

@interface FMApp : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@property (strong, nonatomic) FMScreen *screen;
@end
@implementation FMApp
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    app.statusBarStyle = UIStatusBarStyleBlackOpaque;
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.screen = [FMScreen new];
    self.window.rootViewController = self.screen;
    [self.window makeKeyAndVisible];
    [app beginReceivingRemoteControlEvents];
    [self.screen becomeFirstResponder];
    return YES;
}
- (void)applicationWillTerminate:(UIApplication *)app { [self.screen stop]; dispatch_sync(Chip(), ^{}); }
@end

int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"FMApp"); }
}
