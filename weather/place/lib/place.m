/* leo-weather-place: Apple's Weather app shows the local page although the HD2 rarely gets a new position indoors.
 *
 * The kernel (leo_weather_loc=1) names this library in DYLD_INSERT_LIBRARIES of /Applications/Weather.app/Weather, nowhere else.
 * Apple's WeatherLocationManager stays in charge. Added:
 *  - it asks for 100 m instead of 1 km: at 1 km locationd starts only the GPS, at 100 m also Wi-Fi Location, if the owner has that on;
 *  - after LEO_WAIT seconds without a new position the last one is used, with its own time; the search goes on, a new one replaces it;
 *  - the last accepted place is kept rounded to 0.01 degree in org.htcleo.weather-place, and removed when Weather is refused;
 *  - no place name from Apple's server: LocationUpdater would send it the exact position when the weather server does not answer.
 * No position is ever written to the log. */
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include "choose.h"

@interface NSObject (LeoWeather)                            // WeatherLocationManager of Weather.framework, iOS 6.1.6
- (CLLocationManager *)locationManager;
- (int)authorizationStatus;
- (id)delegate;
- (void)locationManager:(CLLocationManager *)m didUpdateToLocation:(CLLocation *)now fromLocation:(CLLocation *)before;
@end

#define PLACES CFSTR("org.htcleo.weather-place")
#define KEY CFSTR("Place")
static unsigned round_;                                     // main thread; every start, stop and accepted position is a new one
static void (*appleActive)(id, SEL, BOOL), (*appleStart)(id, SEL, id), (*appleTake)(id, SEL, id), (*appleStatus)(id, SEL, id, int), (*appleFailed)(id, SEL, int);
static ptrdiff_t geocodingAt;

static LeoPlace From(CLLocation *l) {
    CLLocationCoordinate2D c = l.coordinate;
    return (LeoPlace){c.latitude, c.longitude, l.horizontalAccuracy, [l.timestamp timeIntervalSince1970]};
}
static void Keep(const LeoPlace *p) {
    NSArray *a = p ? @[@(p->latitude), @(p->longitude), @(p->accuracy), @(p->time)] : nil;
    CFPreferencesSetAppValue(KEY, (__bridge CFArrayRef)a, PLACES);
    CFPreferencesAppSynchronize(PLACES);
}
static BOOL Kept(LeoPlace *p) {
    NSArray *a = CFBridgingRelease(CFPreferencesCopyAppValue(KEY, PLACES));
    if (![a isKindOfClass:[NSArray class]] || a.count != 4) return NO;
    double v[4];
    for (int i = 0; i < 4; i++) {
        if (![a[i] isKindOfClass:[NSNumber class]]) return NO;
        v[i] = [a[i] doubleValue];
    }
    *p = (LeoPlace){v[0], v[1], v[2], v[3]};
    return YES;
}

static void UseLast(id self) {
    CLLocationManager *m = [self locationManager];
    id app = [self delegate];
    if (!m || ![app respondsToSelector:@selector(locationManager:didUpdateToLocation:fromLocation:)]) return;
    CLLocation *known = m.location;                         // what locationd remembers by itself
    LeoPlace a = {0, 0, -1, 0}, b = a;
    if (known) a = From(known);
    double now = [[NSDate date] timeIntervalSince1970];
    const LeoPlace *best = leo_place_choose(known ? &a : NULL, Kept(&b) ? &b : NULL, now, [CLLocationManager locationServicesEnabled], [self authorizationStatus]);
    if (!best) { NSLog(@"leo-weather: no position yet, and no last place to use"); return; }
    LeoPlace p = leo_place_rounded(*best);
    CLLocation *l = [[CLLocation alloc] initWithCoordinate:CLLocationCoordinate2DMake(p.latitude, p.longitude) altitude:0 horizontalAccuracy:p.accuracy
                                           verticalAccuracy:-1 timestamp:[NSDate dateWithTimeIntervalSince1970:p.time]];
    NSLog(@"leo-weather: no position yet, last place is used, %d minutes old", (int)((now - p.time) / 60));
    [app locationManager:m didUpdateToLocation:l fromLocation:l];
}
static void Wait(id self) {
    unsigned mine = ++round_;
    [self locationManager].desiredAccuracy = 100;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, LEO_WAIT * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        if (mine == round_) UseLast(self);
    });
}

static void Active(id self, SEL s, BOOL on) {
    if (on) Wait(self); else ++round_;
    appleActive(self, s, on);
}
static void Start(id self, SEL s, id timer) {               // the next look after five minutes
    Wait(self);
    appleStart(self, s, timer);
}
static void Take(id self, SEL s, id what) {                 // Apple's code accepted a new position
    ++round_;
    NSDictionary *d = [what isKindOfClass:[NSTimer class]] ? [what userInfo] : what;
    CLLocation *l = [d isKindOfClass:[NSDictionary class]] ? d[@"NEW"] : nil;
    if ([l isKindOfClass:[CLLocation class]]) {
        LeoPlace p = leo_place_rounded(From(l));
        if (leo_place_usable(&p, [[NSDate date] timeIntervalSince1970])) Keep(&p);
    }
    appleTake(self, s, what);
}
static void Status(id self, SEL s, id manager, int status) {
    if (leo_place_forget([CLLocationManager locationServicesEnabled], status)) { ++round_; Keep(NULL); }
    appleStatus(self, s, manager, status);
}
static void Failed(id self, SEL s, int why) {               // "already asked for a name": goes on to the error as after a failed name
    if (why != 3) *((char *)(__bridge void *)self + geocodingAt) = 1;
    appleFailed(self, s, why);
}

__attribute__((constructor)) static void Begin(void) {
    @autoreleasepool {
        Class manager = (Class)objc_getClass("WeatherLocationManager"), updater = (Class)objc_getClass("LocationUpdater");
        struct { Class c; const char *name, *type; IMP with, *old; } all[] = {
            {manager, "setLocationTrackingActive:", "c", (IMP)Active, (IMP *)&appleActive},
            {manager, "updateLocation:", "@", (IMP)Start, (IMP *)&appleStart},
            {manager, "_updateLocation:", "@", (IMP)Take, (IMP *)&appleTake},
            {manager, "locationManager:didChangeAuthorizationStatus:", "@", (IMP)Status, (IMP *)&appleStatus},
            {updater, "_failed:", "i", (IMP)Failed, (IMP *)&appleFailed},
        };
        Ivar flag = updater ? class_getInstanceVariable(updater, "_isGeoCoding") : NULL;
        BOOL good = flag && ivar_getTypeEncoding(flag)[0] == 'c';
        for (unsigned i = 0; i < sizeof all / sizeof *all; i++) {
            Method m = all[i].c ? class_getInstanceMethod(all[i].c, sel_registerName(all[i].name)) : NULL;
            char type[16] = "";
            if (m) method_getArgumentType(m, 2, type, sizeof type);
            if (strcmp(type, all[i].type)) { NSLog(@"leo-weather: %s is not as in 6.1.6 (%s)", all[i].name, type); good = NO; }
        }
        if (!good) { NSLog(@"leo-weather: nothing changed"); return; }      // all or nothing
        geocodingAt = ivar_getOffset(flag);
        for (unsigned i = 0; i < sizeof all / sizeof *all; i++) {
            SEL s = sel_registerName(all[i].name);
            Method m = class_getInstanceMethod(all[i].c, s);
            *all[i].old = method_getImplementation(m);
            class_replaceMethod(all[i].c, s, all[i].with, method_getTypeEncoding(m));
        }
        NSLog(@"leo-weather: in place");
    }
}
