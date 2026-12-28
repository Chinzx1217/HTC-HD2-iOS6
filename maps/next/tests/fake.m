// Only in the test app for the emulator (build_app.py --test), never on the phone.
// Positions are made up: first standing at a public square, then along the way that is shown. The app's own code gets them as from the system.
// Over the status bar: what the "receiver" was told, and two places to touch: left = two fingers that pinch, right = the next language (the app ends).
#import <CoreLocation/CoreLocation.h>
#import <objc/runtime.h>
#import "HD2MapView.h"

static CLLocationManager *who;
static int starts, stops, given, givenAway;
static double gone;
static UILabel *line;

@interface HD2TestPinch : UIPinchGestureRecognizer
@property (nonatomic) UIGestureRecognizerState tState;
@property (nonatomic) CGFloat tScale;
@property (nonatomic) NSUInteger tTouches;
@property (nonatomic) CGPoint tPoint;
@end
@implementation HD2TestPinch
- (UIGestureRecognizerState)state { return self.tState; }
- (CGFloat)scale { return self.tScale; }
- (NSUInteger)numberOfTouches { return self.tTouches; }
- (CGPoint)locationInView:(UIView *)v { return self.tPoint; }
@end

@interface HD2Test : NSObject
@end

@implementation HD2Test {
    HD2TestPinch *_pinch;
    int _at;
}

static id Maps(void) { return ((UIWindow *)[UIApplication sharedApplication].windows[0]).rootViewController; }
static BOOL Away(void) { return [UIApplication sharedApplication].applicationState == UIApplicationStateBackground; }

static void Say(void) {
    line.text = [NSString stringWithFormat:@"PINCH  gps %@ start %d stop %d fix %d away %d  LANG", who ? @"ON" : @"off", starts, stops, given, givenAway];
}

- (void)tick {
    Say();
    if (!who) return;
    HD2Route *r = [Maps() valueForKey:@"_route"];
    degrees d = { 52.40090, 13.06330 };
    double acc = given < 4 ? 180 : 12;
    if (r && r.count > 1) {                             // 25 m further each second
        gone += 25;
        double left = gone;
        for (int i = 1; i < r.count; i++) {
            degrees a = degrees_of(r.points[i - 1]), b = degrees_of(r.points[i]);
            double m = metres_between(a, b);
            d = b;
            if (left <= m && m > 0) { d.lat = a.lat + (b.lat - a.lat) * left / m; d.lon = a.lon + (b.lon - a.lon) * left / m; break; }
            left -= m;
        }
    } else gone = 0;
    given++;
    if (Away()) givenAway++;
    CLLocationCoordinate2D c = { d.lat, d.lon };
    CLLocation *l = [[CLLocation alloc] initWithCoordinate:c altitude:35 horizontalAccuracy:acc verticalAccuracy:20 timestamp:[NSDate date]];
    [who.delegate locationManager:who didUpdateLocations:@[ l ]];
}

- (void)touched:(UITapGestureRecognizer *)g {
    if ([g locationInView:g.view].x < 160) {
        _pinch = [HD2TestPinch new];
        _at = 0;
        [self step];
        return;
    }
    NSArray *all = @[ @"en", @"zh-Hans", @"zh-Hant", @"ja" ];
    NSUserDefaults *u = [NSUserDefaults standardUserDefaults];
    NSUInteger now = [all indexOfObject:[u arrayForKey:@"AppleLanguages"][0]];
    [u setObject:@[ all[now == NSNotFound ? 1 : (now + 1) % 4] ] forKey:@"AppleLanguages"];
    [u synchronize];
    exit(0);
}

// Out to a quarter while the middle of the two fingers wanders, then one finger is lifted first, as people do
- (void)step {
    UIView *map = [Maps() valueForKey:@"_map"];
    _pinch.tPoint = CGPointMake(160 + _at, 150 + _at);
    _pinch.tTouches = _at < 30 ? 2 : 1;
    if (_at == 30) _pinch.tPoint = CGPointMake(20, 20);
    _pinch.tScale = powf(0.25f, MIN(_at, 29) / 29.0f);
    _pinch.tState = !_at ? UIGestureRecognizerStateBegan : _at < 31 ? UIGestureRecognizerStateChanged : UIGestureRecognizerStateEnded;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
    [map performSelector:NSSelectorFromString(@"pinch:") withObject:_pinch];
#pragma clang diagnostic pop
    if (_at++ < 31) [self performSelector:@selector(step) withObject:nil afterDelay:0.05];
}

- (void)ready {
    static UIWindow *w;
    w = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 320, 20)];
    w.windowLevel = UIWindowLevelStatusBar + 1;
    line = [[UILabel alloc] initWithFrame:w.bounds];
    line.backgroundColor = [UIColor blackColor];
    line.textColor = [UIColor greenColor];
    line.font = [UIFont systemFontOfSize:11];
    line.adjustsFontSizeToFitWidth = YES;
    [w addSubview:line];
    [w addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(touched:)]];
    w.hidden = NO;
    [NSTimer scheduledTimerWithTimeInterval:1 target:self selector:@selector(tick) userInfo:nil repeats:YES];
}

@end

static void Put(Class c, SEL s, id block) { method_setImplementation(class_getInstanceMethod(c, s), imp_implementationWithBlock(block)); }

__attribute__((constructor)) static void begin(void) {
    @autoreleasepool {
        Class c = [CLLocationManager class], meta = object_getClass(c);
        Put(meta, @selector(locationServicesEnabled), ^BOOL(id me) { return YES; });
        Put(meta, @selector(authorizationStatus), ^int(id me) { return kCLAuthorizationStatusAuthorized; });
        Put(c, @selector(startUpdatingLocation), ^(CLLocationManager *me) { who = me; starts++; });
        Put(c, @selector(stopUpdatingLocation), ^(CLLocationManager *me) { who = nil; stops++; });
        static HD2Test *t;
        t = [HD2Test new];
        [[NSNotificationCenter defaultCenter] addObserver:t selector:@selector(ready) name:UIApplicationDidFinishLaunchingNotification object:nil];
    }
}
