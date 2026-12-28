/* leo-respring: a black screen with a white wheel above everything, while SpringBoard ends and starts again. Started by ../../src/respring.c.
 * Not an app and no window: one layer tree in a context of its own, which the render server in backboardd puts on the screen like any window. The wheel is
 * turned by the render server; this program only waits. It ends when the new SpringBoard says so, after 45 s in any case, and by alarm() if even that
 * stops. When it is gone, its picture is gone. Touches go through it. Own drawing.
 * Kernel from B27 on: kern.leowheel = 1, the kernel turns a wheel of its own in the middle, also while SpringBoard loads; ours is then hidden, the black stays. */
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define DONE CFSTR("org.htcleo.respring.done")
enum { SPOKES = 12, SIZE = 60 };

@interface CAContext : NSObject
+ (CAContext *)remoteContextWithOptions:(NSDictionary *)options;
- (void)setLevel:(float)level;
- (void)setLayer:(CALayer *)layer;
@end
@interface CADisplay : NSObject
+ (CADisplay *)mainDisplay;
- (CGRect)bounds;
@end
extern NSString *const kCAContextIgnoresHitTest;

/* 0 = the kernel took it; an older kernel does not know the name */
static int kernel_wheel(int on) { return sysctlbyname("kern.leowheel", 0, 0, &on, sizeof on); }

static void done(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info) { (void)kernel_wheel(0); _exit(0); }
static void late(CFRunLoopTimerRef t, void *info) { (void)kernel_wheel(0); _exit(1); }

/* as large as on an iPhone, 37 points = 55 pixels of the glass: the brightest spoke on top, the others behind it darker */
static CGImageRef wheel(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(0, SIZE, SIZE, 8, SIZE * 4, rgb, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGImageRef r = 0;
    int k;

    CGColorSpaceRelease(rgb);
    if (!c) return 0;
    CGContextTranslateCTM(c, SIZE / 2, SIZE / 2);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineWidth(c, 4.5f);
    for (k = 0; k < SPOKES; k++) {
        float a = 2 * (float)M_PI * k / SPOKES;                        /* clockwise from the top */
        CGContextSetRGBStrokeColor(c, 1, 1, 1, k ? 0.25f + 0.75f * k / SPOKES : 1);
        CGContextMoveToPoint(c, 13.5f * sinf(a), 13.5f * cosf(a));
        CGContextAddLineToPoint(c, 25.5f * sinf(a), 25.5f * cosf(a));
        CGContextStrokePath(c);
    }
    r = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    return r;
}

int main(void)
{
    sigset_t none;
    sigemptyset(&none);
    (void)sigprocmask(SIG_SETMASK, &none, 0);     /* SpringBoard hands down its own */
    (void)signal(SIGALRM, SIG_DFL);
    alarm(60);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CGRect all = [[CADisplay mainDisplay] bounds];
    if (!(all.size.width >= 100 && all.size.height >= 100)) all = CGRectMake(0, 0, 320, 480);
    CAContext *context = [[CAContext remoteContextWithOptions:[NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:kCAContextIgnoresHitTest]] retain];
    if (!context) return 2;

    CGFloat black[4] = { 0, 0, 0, 1 };
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGColorRef color = CGColorCreate(rgb, black);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    CALayer *back = [CALayer layer], *place = [CALayer layer], *sign = [CALayer layer];
    back.frame = all;
    back.backgroundColor = color;
    back.opaque = YES;
    place.bounds = sign.bounds = CGRectMake(0, 0, SIZE, SIZE);
    place.position = CGPointMake(all.size.width / 2, all.size.height / 2);
    place.transform = CATransform3DMakeScale(all.size.width / 480, all.size.height / 800, 1);   /* the glass has 480x800 square pixels */
    sign.position = CGPointMake(SIZE / 2, SIZE / 2);
    CGImageRef image = wheel();
    sign.contents = (id)image;
    NSMutableArray *steps = [NSMutableArray array];
    for (int k = 0; k < SPOKES; k++) [steps addObject:[NSNumber numberWithFloat:2 * (float)M_PI * k / SPOKES]];
    CAKeyframeAnimation *turn = [CAKeyframeAnimation animationWithKeyPath:@"transform.rotation.z"];
    turn.values = steps;
    turn.calculationMode = kCAAnimationDiscrete;
    turn.duration = 1;
    turn.repeatCount = 1000;
    [sign addAnimation:turn forKey:@"turn"];
    [place addSublayer:sign];
    [back addSublayer:place];
    [context setLevel:100000];
    [context setLayer:back];
    [CATransaction commit];
    [CATransaction flush];

    usleep(500000);                               /* the kernel's wheel stops the picture: the black has to be on the glass before it (seen 29 Dec: it stood over the page before). A fixed time: it cannot hang */
    if (!kernel_wheel(1)) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        sign.hidden = YES;
        [CATransaction commit];
        [CATransaction flush];
    }

    CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), context, done, DONE, 0, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFRunLoopTimerRef t = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 45, 0, 0, 0, late, 0);
    CFRunLoopAddTimer(CFRunLoopGetMain(), t, kCFRunLoopDefaultMode);
    [pool release];
    CFRunLoopRun();
    return 0;
}
