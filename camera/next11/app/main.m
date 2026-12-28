// Camera for the HD2, in the manner of iOS 6: closed shutter, picture, one button, photos go to the Camera Roll.
// If no picture comes for five seconds, or the camera cannot be opened, it says so and goes back to the home screen by itself.
#import "HD2CameraSource.h"
#import <QuartzCore/QuartzCore.h>
#include <pthread.h>
#include <unistd.h>

#ifndef L
#define L(text) NSLocalizedString(text, nil)
#endif
extern void AudioServicesPlaySystemSound(unsigned sound);

static const CFTimeInterval Patience = 5, Reading = 3;      // seconds without a picture; seconds for the message
static const CGFloat BarHigh = 54;
static volatile unsigned mainBeats;                         // counted by the main thread, read by the watcher

// ---- watcher: if the main thread itself stands still for 20 s, the app ends. Counts its own turns, so a suspended app is never ended for it.
static void *Watch(void *unused) {
    unsigned seen = mainBeats, still = 0;
    for (;;) {
        usleep(500000);
        if (mainBeats != seen) { seen = mainBeats; still = 0; }
        else if (++still >= 40) _exit(1);                   // the kernel switches the camera off when the program is gone
    }
    return unused;
}

// ---- Apple's own pictures of the camera screen, read out of PhotoLibrary on the phone
static UIImage *Apple(NSString *name) {
    return [UIImage imageWithContentsOfFile:[NSString stringWithFormat:@"/System/Library/PrivateFrameworks/PhotoLibrary.framework/%@.png", name]];
}
static UIImage *Wide(NSString *name) {
    UIImage *i = Apple(name);
    return [i stretchableImageWithLeftCapWidth:(NSInteger)i.size.width / 2 topCapHeight:0];
}

// ---- the shutter: Apple's closed iris, cut along its eight edges; the blades turn out of the picture
@interface HD2Shutter : UIView
- (void)setOpen:(BOOL)open done:(void (^)(void))done;
@end
@implementation HD2Shutter {
    NSMutableArray *_blades;
}
static const CGPoint Middle = {160, 219};
static const CGPoint Edges[8][2] = {                        // of the picture 320x480: a point that bends the edge, its end at the border
    {{102, 110}, {100, 0}}, {{198, 80}, {305, 0}}, {{240, 166}, {320, 162}}, {{260, 238}, {320, 298}},
    {{221, 290}, {218, 480}}, {{140, 365}, {0, 450}}, {{90, 264}, {0, 278}}, {{70, 204}, {0, 140}}};
static CGPoint Out(CGPoint p) { return CGPointMake(Middle.x + (p.x - Middle.x) * 3, Middle.y + (p.y - Middle.y) * 3); }
- (id)initWithFrame:(CGRect)frame {
    if (!(self = [super initWithFrame:frame])) return nil;
    self.clipsToBounds = YES;
    self.userInteractionEnabled = NO;
    _blades = [NSMutableArray array];
    UIImage *closed = Apple(@"PLCameraClosedIrisSmall-Portrait");
    for (int i = 0; i < 8; i++) @autoreleasepool {
        const CGPoint *a = Edges[i], *b = Edges[(i + 1) % 8];
        UIBezierPath *p = [UIBezierPath bezierPath];
        [p moveToPoint:Middle];
        [p addQuadCurveToPoint:a[1] controlPoint:a[0]];
        [p addLineToPoint:Out(a[1])];
        [p addLineToPoint:Out(b[1])];
        [p addLineToPoint:b[1]];
        [p addQuadCurveToPoint:Middle controlPoint:b[0]];
        UIGraphicsBeginImageContextWithOptions(self.bounds.size, NO, 1);
        [[UIColor colorWithWhite:.15f alpha:1] set];
        p.lineWidth = 1;                                    // a little over the edge, so that no light comes through when closed
        [p stroke];
        [p fill];
        [p addClip];
        [closed drawAtPoint:CGPointZero];
        CALayer *blade = [CALayer layer];
        blade.contents = (__bridge id)UIGraphicsGetImageFromCurrentImageContext().CGImage;
        UIGraphicsEndImageContext();
        blade.frame = self.bounds;
        [self.layer addSublayer:blade];
        [_blades addObject:blade];
    }
    return self;
}
- (void)setOpen:(BOOL)open done:(void (^)(void))done {
    [CATransaction begin];
    [CATransaction setAnimationDuration:.35];
    [CATransaction setAnimationTimingFunction:[CAMediaTimingFunction functionWithName:open ? kCAMediaTimingFunctionEaseIn : kCAMediaTimingFunctionEaseOut]];
    if (done) [CATransaction setCompletionBlock:done];
    for (int i = 0; i < 8; i++) {
        CGPoint a = Edges[i][1], b = Edges[(i + 1) % 8][1];
        CGFloat w = atan2f((a.y + b.y) / 2 - Middle.y, (a.x + b.x) / 2 - Middle.x) + .5f, way = 330;     // not straight outwards: that looks like turning
        CATransform3D t = CATransform3DMakeTranslation(cosf(w) * way, sinf(w) * way, 0);
        ((CALayer *)_blades[i]).transform = open ? t : CATransform3DIdentity;
    }
    [CATransaction commit];
}
@end

// ---- the one screen
@interface HD2Screen : UIViewController <HD2CameraSourceTaker>
- (void)run;
- (void)pause;
@end
@implementation HD2Screen {
    HD2CameraSource *_source;
    UIView *_picture;
    HD2Shutter *_shutter;
    UIButton *_button;
    UIImageView *_last;
    UILabel *_message;
    NSTimer *_clock;
    CFTimeInterval _saving;                                 // when saving began, 0 = not
    int _quiet;                                             // turns of -look since the last picture
    BOOL _shown, _any, _leaving;
}

- (void)loadView {
    CGRect all = [UIScreen mainScreen].bounds;
    CGFloat high = all.size.height - BarHigh;
    self.view = [[UIView alloc] initWithFrame:all];
    self.view.backgroundColor = [UIColor blackColor];
    _picture = [[UIView alloc] initWithFrame:CGRectMake(0, 0, all.size.width, high)];
    // the panel is not made of square points here (480x800 for 320x480): fill it, cut what is too much, keep circles round
    CGSize real = [UIScreen mainScreen].currentMode.size;
    CGFloat ratio = real.width > 0 && real.height > 0 ? real.width / (real.height * high / all.size.height) : all.size.width / high;
    CGFloat own = 480 / 648.f;
    _picture.layer.contentsRect = ratio < own ? CGRectMake((1 - ratio / own) / 2, 0, ratio / own, 1) : CGRectMake(0, (1 - own / ratio) / 2, 1, own / ratio);
    _picture.layer.contentsGravity = kCAGravityResize;
    [self.view addSubview:_picture];
    _shutter = [[HD2Shutter alloc] initWithFrame:_picture.frame];
    [self.view addSubview:_shutter];
    _message = [[UILabel alloc] initWithFrame:CGRectMake(24, high / 2 - 60, all.size.width - 48, 120)];
    _message.numberOfLines = 0;
    _message.textAlignment = NSTextAlignmentCenter;
    _message.font = [UIFont boldSystemFontOfSize:17];
    _message.textColor = [UIColor whiteColor];
    _message.shadowColor = [UIColor blackColor];
    _message.shadowOffset = CGSizeMake(0, -1);
    _message.backgroundColor = [UIColor clearColor];
    [self.view addSubview:_message];
    UIImageView *bar = [[UIImageView alloc] initWithImage:Wide(@"PLCameraButtonBarBlack")];
    bar.backgroundColor = [UIColor blackColor];
    bar.frame = CGRectMake(0, high, all.size.width, BarHigh);
    [self.view addSubview:bar];
    CGSize size = CGSizeMake(98, 41);
    _button = [UIButton buttonWithType:UIButtonTypeCustom];
    _button.frame = CGRectMake((all.size.width - size.width) / 2, high + 8, size.width, size.height);
    [_button setBackgroundImage:Wide(@"PLCameraButtonSilver") forState:UIControlStateNormal];
    [_button setBackgroundImage:Wide(@"PLCameraButtonSilverPressed") forState:UIControlStateHighlighted];
    [_button setImage:Apple(@"PLCameraButtonIcon") forState:UIControlStateNormal];
    [_button addTarget:self action:@selector(press) forControlEvents:UIControlEventTouchUpInside];
    _button.enabled = NO;
    [self.view addSubview:_button];
    UIImageView *none = [[UIImageView alloc] initWithImage:Apple(@"PLCameraPreviewPlaceholder")];
    none.frame = CGRectMake(10, high + 8, 37, 37);
    [self.view addSubview:none];
    _last = [[UIImageView alloc] initWithFrame:none.frame];
    _last.contentMode = UIViewContentModeScaleAspectFill;
    _last.clipsToBounds = YES;
    _last.layer.borderWidth = 1;
    _last.layer.borderColor = [UIColor colorWithWhite:.2f alpha:1].CGColor;
    _last.hidden = YES;
    [self.view addSubview:_last];
}

// ---- running
- (void)run {
    if (_source || _leaving) return;
    _any = _shown = NO;
    _quiet = 0;
    [UIApplication sharedApplication].idleTimerDisabled = YES;
    _source = [[HD2CameraSource alloc] initWithTaker:self];
    [_source start];
    [_clock invalidate];
    _clock = [NSTimer scheduledTimerWithTimeInterval:.5 target:self selector:@selector(look) userInfo:nil repeats:YES];
}
- (void)pause {
    [UIApplication sharedApplication].idleTimerDisabled = NO;
    [_source stop];
    _source = nil;
    [_clock invalidate];
    _clock = nil;
    _button.enabled = NO;
    [_shutter setOpen:NO done:nil];
}
- (void)look {
    CFTimeInterval now = CACurrentMediaTime();
    if (_saving && now - _saving > 15) [self saved:NO];
    if (_source && ++_quiet > 2 * Patience) [self leave:_any ? L(@"The picture has stopped.") : L(@"The camera is not sending a picture.")];
}

// ---- from the camera
- (void)cameraPicture:(CGImageRef)picture {
    if (_leaving) return;
    _quiet = 0;
    _any = YES;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _picture.layer.contents = (__bridge id)picture;
    [CATransaction commit];
    if (_shown) return;
    _shown = YES;
    _message.text = nil;
    [_shutter setOpen:YES done:nil];
    _button.enabled = !_saving;
}
- (void)cameraEnded:(HD2End)why {
    [self leave:why == HD2EndNotReady ? L(@"The camera is not ready.") : why == HD2EndNoPicture ? L(@"The camera is not sending a picture.") : L(@"The picture has stopped.")];
}
- (void)cameraPhoto:(UIImage *)photo {
    if (!photo) { [self saved:NO]; return; }
    _last.image = photo;
    UIImageWriteToSavedPhotosAlbum(photo, self, @selector(image:didFinishSavingWithError:contextInfo:), NULL);
}

// ---- the button
- (void)press {
    if (!_source || _saving || _leaving) return;
    _saving = CACurrentMediaTime();
    _button.enabled = NO;
    _message.text = nil;
    AudioServicesPlaySystemSound(1108);                     // the system's own shutter sound
    [_source takePhoto];
    HD2Shutter *shutter = _shutter;
    [shutter setOpen:NO done:^{ if (self->_source) [shutter setOpen:YES done:nil]; }];
}
- (void)image:(UIImage *)image didFinishSavingWithError:(NSError *)error contextInfo:(void *)info {
    if (error) NSLog(@"HD2Camera: photo not saved: %@", error);
    [self saved:!error];
}
- (void)saved:(BOOL)good {
    if (!_saving) return;                                   // too late, already told
    _saving = 0;
    _last.hidden = !good;
    _button.enabled = _source != nil && _shown;
    if (_leaving) return;
    _message.text = good ? nil : L(@"The photo could not be saved.");
    if (good) return;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(4 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (!self->_leaving) self->_message.text = nil; });
}

// ---- the end by itself
- (void)leave:(NSString *)why {
    if (_leaving) return;
    _leaving = YES;
    [self pause];
    _message.text = [NSString stringWithFormat:@"%@\n\n%@", why, L(@"Camera will now close.")];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(Reading * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        UIApplication *app = [UIApplication sharedApplication];
        if ([app respondsToSelector:@selector(suspend)]) [app performSelector:@selector(suspend)];      // as the Home button, with its animation
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ exit(0); });
    });
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end

@interface HD2CameraApp : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@end
@implementation HD2CameraApp {
    HD2Screen *_screen;
}
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    [NSTimer scheduledTimerWithTimeInterval:.5 target:self selector:@selector(beat) userInfo:nil repeats:YES];
    pthread_t watcher;
    if (!pthread_create(&watcher, NULL, Watch, NULL)) pthread_detach(watcher);
    _screen = [HD2Screen new];
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.window.rootViewController = _screen;
    [self.window makeKeyAndVisible];
    return YES;
}
- (void)beat { mainBeats++; }
- (void)applicationDidBecomeActive:(UIApplication *)app { [_screen run]; }
- (void)applicationWillResignActive:(UIApplication *)app { [_screen pause]; }       // home, lock, a call, a question on the screen
@end

#ifndef HD2_INSIDE_APPLES_APP
int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"HD2CameraApp"); }
}
#endif
