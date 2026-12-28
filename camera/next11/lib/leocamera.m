/* leo-camera: Apple's own Camera app gets its picture from the HD2's camera.
 *
 * The kernel (leo_camera=1) names this library in DYLD_INSERT_LIBRARIES of /Applications/Camera.app/Camera, nowhere else.
 *
 * In iOS 6.1.6 one class, PLCameraController (PhotoLibrary), is the only one in the camera screen that talks to the capture
 * side, and it makes every object of that side itself, in -_setupCamera: AVCaptureSession, AVCaptureDevice, AVCaptureDeviceInput,
 * AVCaptureStillImageOutput and, in -init, AVCaptureVideoPreviewLayer. Here these five give objects of ours instead. Everything
 * above stays Apple's: screen, shutter, iris, orientation, picture review. Nothing below them is ever started: no recorder in
 * mediaserverd, no capture plug-in.
 *
 * Saving: Apple's way hands an IOSurface to assetsd, which needs the JPEG hardware of an iPhone. The photo goes to the same
 * camera roll by UIImageWriteToSavedPhotosAlbum instead.
 *
 * Zoom is digital, as on every iPhone of that time: Apple's screen enlarges the preview, and the photo is cut (Zoomed).
 * Not there: focus, flash, HDR, panorama, video, front camera. PLCameraController answers "no" to these, so the screen does
 * not offer them. One exception: the button that turns the camera round is Apple's and in its usual place, but it only says that
 * this phone has no front camera (AskedForFront). The flag inside PLCameraController stays "no": nothing ever looks for that camera.
 *
 * No picture for five seconds, or no camera: camera off, a short message, home screen. */
#import "HD2CameraSource.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

extern NSString *const AVMediaTypeVideo, *const AVCaptureSessionDidStartRunningNotification, *const AVCaptureSessionDidStopRunningNotification,
    *const AVCaptureDeviceDidStartRunningNotification, *const AVCaptureVideoPreviewLayerDidStartRunningNotification;
extern const CFStringRef kCGImagePropertyOrientation;
extern void AudioServicesPlaySystemSound(unsigned sound);

static const CFTimeInterval Patience = 5, Reading = 3;      // seconds without a picture; seconds for the message
static UIImage *lastPhoto;                                  // main thread
static int saves;                                           // photos that are not in the camera roll yet; main thread
@class HD2Device, HD2Session, HD2PreviewLayer;
static HD2Device *theDevice;

// ---- what is not implemented here answers 0, NO or nothing; said once in the log
static NSMethodSignature *Signature(const char *apple, SEL what) {
    NSMethodSignature *s = [(Class)objc_getClass(apple) instanceMethodSignatureForSelector:what];
    return s ?: [NSMethodSignature signatureWithObjCTypes:"@@:"];
}
static void Nothing(const char *apple, NSInvocation *call) {
    static NSMutableSet *said;
    @synchronized ([HD2CameraSource class]) {
        if (!said) said = [NSMutableSet set];
        NSString *name = NSStringFromSelector(call.selector);
        if (![said containsObject:name]) { [said addObject:name]; NSLog(@"leo-camera: %s %@ not there, answers 0", apple, name); }
    }
    NSUInteger n = call.methodSignature.methodReturnLength;
    void *zero = n ? calloc(1, n) : NULL;
    if (zero) [call setReturnValue:zero];
    free(zero);
}
#define STANDS_FOR(apple) \
    - (NSMethodSignature *)methodSignatureForSelector:(SEL)what { return [super methodSignatureForSelector:what] ?: Signature(apple, what); } \
    - (void)forwardInvocation:(NSInvocation *)call { Nothing(apple, call); }

// ---- the camera at the back. The getters are watched by key, so they have to be real
@interface HD2Device : NSObject
@end
@implementation HD2Device
STANDS_FOR("AVCaptureDevice")
- (int)position { return 1; }
- (BOOL)hasMediaType:(NSString *)type { return [type isEqualToString:AVMediaTypeVideo]; }
- (BOOL)isConnected { return YES; }
- (NSString *)uniqueID { return @"hd2:back"; }
- (NSString *)localizedName { return @"HTC HD2"; }
- (BOOL)lockForConfiguration:(NSError **)error { return YES; }
- (void)unlockForConfiguration {}
- (BOOL)supportsAVCaptureSessionPreset:(NSString *)preset { return YES; }
- (BOOL)isAdjustingFocus { return NO; }
- (BOOL)isAdjustingExposure { return NO; }
- (BOOL)isAdjustingWhiteBalance { return NO; }
- (BOOL)isFlashActive { return NO; }
- (BOOL)isFlashAvailable { return NO; }
- (BOOL)isTorchAvailable { return NO; }
- (float)torchLevel { return 0; }
- (CGRect)faceRectangle { return CGRectZero; }
@end

@interface HD2Input : NSObject
@property (strong) HD2Device *device;
@end
@implementation HD2Input
STANDS_FOR("AVCaptureDeviceInput")
@end

@interface HD2Connection : NSObject
@property (assign) int videoOrientation;                    // 1 upright, 2 upside down, 3 home button right, 4 left
@property (assign) float videoScaleAndCropFactor;
@end
@implementation HD2Connection
STANDS_FOR("AVCaptureConnection")
- (id)init { if ((self = [super init])) { _videoOrientation = 1; _videoScaleAndCropFactor = 1; } return self; }
- (BOOL)isEnabled { return YES; }
- (BOOL)isActive { return YES; }
- (BOOL)isVideoOrientationSupported { return YES; }
- (float)videoMaxScaleAndCropFactor { return 5; }          // the most that Apple's screen ever asks for
@end

@interface HD2Session : NSObject <HD2CameraSourceTaker>
@property (copy) NSString *sessionPreset;
@property (strong) HD2PreviewLayer *layer;
@property (assign, getter=isRunning) BOOL running;
- (void)photo:(void (^)(UIImage *photo))taken;              // main thread
@end

// ---- the picture on the screen
@interface HD2PreviewLayer : CALayer
@property (strong, nonatomic) HD2Session *session;
@property (copy, nonatomic) NSString *videoGravity;
@property (assign, nonatomic, getter=isPaused) BOOL paused;
@property (assign, nonatomic) CGFloat shape;                // width / height of the picture that is shown
@property (strong, nonatomic) HD2Connection *connection;
@end
@implementation HD2PreviewLayer
@synthesize session = _session, videoGravity = _videoGravity, paused = _paused, shape = _shape, connection = _connection;
STANDS_FOR("AVCaptureVideoPreviewLayer")
- (id)init {
    if ((self = [super init])) {
        self.shape = 480 / 648.f;
        self.connection = [HD2Connection new];
        self.contentsGravity = kCAGravityResize;
        self.masksToBounds = YES;
        self.backgroundColor = [UIColor blackColor].CGColor;
    }
    return self;
}
- (id)initWithSession:(HD2Session *)session { if ((self = [self init])) self.session = session; return self; }
- (id<CAAction>)actionForKey:(NSString *)key { return nil; }
- (void)setSession:(HD2Session *)session {
    if (_session.layer == self) _session.layer = nil;
    _session = session;
    session.layer = self;
}
// The panel's points are not square here (480x800 for 320x480). Fill the layer, cut what is too much, keep circles round.
- (void)layoutSublayers {
    [super layoutSublayers];
    CGSize own = self.bounds.size, points = [UIScreen mainScreen].bounds.size, real = [UIScreen mainScreen].currentMode.size;
    if (own.width < 1 || own.height < 1) return;
    CGFloat stretch = real.width > 0 && real.height > 0 ? (real.width / points.width) / (real.height / points.height) : 1;
    CGFloat ratio = own.width * stretch / own.height, ours = self.shape;
    self.contentsRect = ratio < ours ? CGRectMake((1 - ratio / ours) / 2, 0, ratio / ours, 1) : CGRectMake(0, (1 - ours / ratio) / 2, 1, ours / ratio);
}
@end

// ---- photos
static UIImage *Zoomed(UIImage *photo, float zoom) {        // the middle, as the screen shows it; not made larger again
    if (!photo || !(zoom > 1.01f)) return photo;
    if (zoom > 5) zoom = 5;
    CGFloat w = floorf(photo.size.width / zoom), h = floorf(photo.size.height / zoom);
    CGImageRef part = CGImageCreateWithImageInRect(photo.CGImage, CGRectMake(floorf((photo.size.width - w) / 2), floorf((photo.size.height - h) / 2), w, h));
    if (!part) return photo;
    photo = [UIImage imageWithCGImage:part];
    CGImageRelease(part);
    return photo;
}
typedef void (^Taken)(id surface, size_t size, id preview, size_t previewSize, NSDictionary *properties, NSError *error);
@interface HD2StillOutput : NSObject
@property (weak) HD2Session *session;
@property (strong) HD2Connection *connection;
@property (assign, nonatomic, getter=isCapturingStillImage) BOOL capturingStillImage;       // watched: closes and opens the iris
@end
@implementation HD2StillOutput
STANDS_FOR("AVCaptureStillImageOutput")
- (id)init { if ((self = [super init])) self.connection = [HD2Connection new]; return self; }
- (NSArray *)connections { return @[self.connection]; }
- (HD2Connection *)connectionWithMediaType:(NSString *)type { return [type isEqualToString:AVMediaTypeVideo] ? self.connection : nil; }
- (void)captureStillImageSurfaceAsynchronouslyFromConnection:(HD2Connection *)connection completionHandler:(Taken)handler {
    static const int exif[5] = {1, 1, 3, 8, 6};             // which side of our upright picture is up
    int way = connection.videoOrientation;
    float zoom = connection.videoScaleAndCropFactor;
    CFTimeInterval tapped = CACurrentMediaTime();
    handler = [handler copy];
    dispatch_async(dispatch_get_main_queue(), ^{
        self.capturingStillImage = YES;
        AudioServicesPlaySystemSound(1108);
        void (^finish)(UIImage *) = ^(UIImage *photo) {
            self.capturingStillImage = NO;
            photo = Zoomed(photo, zoom);
            lastPhoto = photo;
            HD2Note([NSString stringWithFormat:@"photo %.0f x %.0f, %.2f s after the tap", photo.size.width, photo.size.height, CACurrentMediaTime() - tapped]);
            // Our UIImage travels in the place of the surface; NewFromSurface and SaveCameraImage below are the only ones that open it
            if (photo) handler(photo, 1, nil, 0, @{(__bridge NSString *)kCGImagePropertyOrientation: @(exif[way > 0 && way < 5 ? way : 0])}, nil);
            else handler(nil, 0, nil, 0, nil, [NSError errorWithDomain:@"HD2Camera" code:1 userInfo:nil]);
        };
        HD2Session *session = self.session;
        if (session) [session photo:finish]; else finish(nil);
    });
}
@end

// ---- texts
static int Language(void) {
    NSArray *languages = [NSLocale preferredLanguages];
    NSString *l = languages.count ? languages[0] : @"en";
    return [l hasPrefix:@"zh-Hant"] ? 2 : [l hasPrefix:@"zh"] ? 1 : [l hasPrefix:@"ja"] ? 3 : 0;
}
static NSString *Text(int which) {
    static NSString *const all[4][4] = {
        {@"The camera is not ready.", @"The camera is not sending a picture.", @"The picture has stopped.", @"Camera will now close."},
        {@"相机还没有准备好。", @"相机没有传来画面。", @"画面停住了。", @"相机即将自动关闭。"},
        {@"相機還沒有準備好。", @"相機沒有傳來畫面。", @"畫面停住了。", @"相機即將自動關閉。"},
        {@"カメラの準備ができていません。", @"カメラから映像が届きません。", @"映像が止まりました。", @"カメラを自動的に終了します。"}};
    return all[Language()][which];
}

// ---- the button that turns the camera round
@interface NSObject (HD2CameraView)
- (BOOL)optionsAreVisible;
- (void)hideSettings;
@end
static BOOL HasFront(id self, SEL s) { return YES; }         // asked in 6.1.6 only by PLCameraView: is the button made, is it shown
static void AskedForFront(UIView *self, SEL s, id button) {  // instead of _toggleCameraButtonWasPressed:
    static NSString *const words[4][2] = {
        {@"This phone has no front camera. Please turn the phone around to take the picture.", @"OK"},
        {@"这台手机没有前置镜头哦请翻转手机拍摄吧~", @"好"},
        {@"這台手機沒有前置鏡頭喔請翻轉手機拍攝吧~", @"好"},
        {@"この電話には前面カメラがありません。電話を裏返して撮影してくださいね~", @"OK"}};
    static __weak UIAlertView *shown;
    if (shown.visible) return;
    if ([self optionsAreVisible]) [self hideSettings];      // as Apple's does first
    int l = Language();
    UIAlertView *a = [[UIAlertView alloc] initWithTitle:words[l][0] message:nil delegate:nil cancelButtonTitle:words[l][1] otherButtonTitles:nil];
    shown = a;
    [a show];
}

// ---- the end by itself
static void Quit(int waited) {                              // a photo on its way into the camera roll is waited for, 20 s at most
    if (!saves || waited >= 40) exit(0);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ Quit(waited + 1); });
}
static void Leave(HD2End why) {
    static BOOL leaving;
    if (leaving) return;
    leaving = YES;
    HD2Note([NSString stringWithFormat:@"closing the app, reason %d", why]);
    [[[UIAlertView alloc] initWithTitle:Text(why - 1) message:Text(3) delegate:nil cancelButtonTitle:nil otherButtonTitles:nil] show];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(Reading * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        UIApplication *app = [UIApplication sharedApplication];
        if ([app respondsToSelector:@selector(suspend)]) [app performSelector:@selector(suspend)];      // as the Home button, with its animation
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ Quit(0); });
    });
}

// If the main thread itself stands still for 20 s while the camera is on, the app ends and the kernel switches the camera off.
// It counts its own turns, not the clock: a suspended app is never ended for that.
// While it stands still for more than a second this writes down where (return addresses, twice a second): tools\\where.py gives them names.
static volatile unsigned beats;
static volatile int watching;
static thread_t mainThread;
enum { DEEP = 48, SEEN = 40 };
static uint32_t places[SEEN][DEEP];
static void Place(uint32_t *to) {                           // no memory may be asked for in here: the thread that stands may hold its lock
    arm_thread_state_t r;
    mach_msg_type_number_t n = ARM_THREAD_STATE_COUNT;
    if (thread_suspend(mainThread)) return;
    if (!thread_get_state(mainThread, ARM_THREAD_STATE, (thread_state_t)&r, &n)) {
        to[0] = r.__pc;
        to[1] = r.__lr;
        uint32_t at = r.__r[7], two[2];
        for (int i = 2; i < DEEP && at && !(at & 3); i++) {
            vm_size_t got = 0;
            if (vm_read_overwrite(mach_task_self(), at, sizeof two, (vm_address_t)two, &got) || got != sizeof two) break;
            to[i] = two[1];
            if (two[0] <= at) break;
            at = two[0];
        }
    }
    thread_resume(mainThread);
}
static void Note(NSString *line) {                          // the system's log and a small file of our own, begun again above 64 KB
    NSLog(@"leo-camera: %@", line);
    const char *name = "/var/mobile/Media/leo-camera.txt";
    struct stat s;
    int f = open(name, O_WRONLY | O_CREAT | O_APPEND | (stat(name, &s) || s.st_size < 65536 ? 0 : O_TRUNC), 0644);
    if (f < 0) return;
    const char *c = [[NSString stringWithFormat:@"%.1f %@\n", CFAbsoluteTimeGetCurrent(), line] UTF8String];
    write(f, c, strlen(c));
    close(f);
}
void HD2Note(NSString *line) {                              // the same from any thread, without waiting for the card
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{ Note(line); });
}
static void Told(unsigned still, unsigned kept) {
    @autoreleasepool {
        NSMutableString *t = [NSMutableString stringWithFormat:@"the screen stood still for about %.1f s; CFRunLoopRunInMode=%x\n", still * .5, (unsigned)(uintptr_t)dlsym(RTLD_DEFAULT, "CFRunLoopRunInMode")];
        for (unsigned i = 0; i < kept; i++) {
            [t appendFormat:@"  %.1f s:", (i + 2) * .5];
            for (int k = 0; k < DEEP && places[i][k]; k++) [t appendFormat:@" %x", places[i][k]];
            [t appendString:@"\n"];
        }
        Note(t);
    }
}
static void *Watch(void *unused) {
    unsigned seen = 0, still = 0, kept = 0;
    for (;;) {
        usleep(500000);
        if (!watching || beats != seen) {
            if (kept) Told(still, kept);
            seen = beats;
            still = kept = 0;
            continue;
        }
        if (++still >= 2 && kept < SEEN) { memset(places[kept], 0, sizeof places[0]); Place(places[kept++]); }
        if (still >= 40) { Told(still, kept); _exit(1); }
    }
    return unused;
}

// The photo library is opened by the first thing that asks for it, and then the screen stood still for 2 s (seen on the phone). Here it is opened
// while the camera is still starting. Apple's saving asks for it from any thread as well, and it is made once, behind dispatch_once.
static void OpenLibrary(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{ dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{ @autoreleasepool {
        CFAbsoluteTime from = CFAbsoluteTimeGetCurrent();
        Class c = (Class)objc_getClass("PLPhotoLibrary");
        SEL ask = sel_registerName("sharedPhotoLibrary");
        @try { if ([c respondsToSelector:ask]) ((id (*)(id, SEL))objc_msgSend)(c, ask); }
        @catch (id e) { Note([NSString stringWithFormat:@"photo library: %@", e]); }
        Note([NSString stringWithFormat:@"photo library open after %.1f s", CFAbsoluteTimeGetCurrent() - from]);
    } }); });
}

// ---- the session
@implementation HD2Session {
    NSMutableArray *_inputs, *_outputs;
    HD2CameraSource *_source;                               // from here on main thread only
    NSTimer *_clock;
    int _quiet, _again;                                     // turns of -look since the last picture; new starts after an end that nobody wanted
    BOOL _any, _away;                                       // _away: switched off by us because something else is in front
    CFTimeInterval _began;
    int _pending, _seen;                                    // a reason to close, not said yet; how often the app was seen on the screen since
    void (^_taken)(UIImage *);
}
STANDS_FOR("AVCaptureSession")
- (id)init {
    if ((self = [super init])) { _inputs = [NSMutableArray array]; _outputs = [NSMutableArray array]; self.sessionPreset = @"AVCaptureSessionPresetPhoto"; }
    NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
    [c addObserver:self selector:@selector(aside) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [c addObserver:self selector:@selector(covered) name:UIApplicationWillResignActiveNotification object:nil];
    [c addObserver:self selector:@selector(inFront) name:UIApplicationDidBecomeActiveNotification object:nil];
    return self;
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; }
// Behind the home screen or a locked screen the camera is off at once, behind a call or a question after a second.
// A photo being taken is waited for (-look ends that too, if nothing comes).
- (void)covered { [self performSelector:@selector(aside) withObject:nil afterDelay:1]; }
- (void)aside {
    if (!_source || [UIApplication sharedApplication].applicationState == UIApplicationStateActive) return;
    if (_taken) { [self performSelector:@selector(aside) withObject:nil afterDelay:.5]; return; }
    [self end];
    _away = YES;
}
- (void)inFront { if (_away) [self begin]; }
- (NSArray *)inputs { @synchronized (self) { return [_inputs copy]; } }
- (NSArray *)outputs { @synchronized (self) { return [_outputs copy]; } }
- (BOOL)canAddInput:(id)input { return input != nil; }
- (BOOL)canAddOutput:(id)output { return output != nil; }
- (BOOL)canSetSessionPreset:(NSString *)preset { return YES; }
- (void)addInput:(id)input { @synchronized (self) { if (input && ![_inputs containsObject:input]) [_inputs addObject:input]; } }
- (void)removeInput:(id)input { @synchronized (self) { if (input) [_inputs removeObject:input]; } }
- (void)addOutput:(id)output {
    @synchronized (self) { if (output && ![_outputs containsObject:output]) [_outputs addObject:output]; }
    if ([output isKindOfClass:[HD2StillOutput class]]) ((HD2StillOutput *)output).session = self;
}
- (void)removeOutput:(id)output { @synchronized (self) { if (output) [_outputs removeObject:output]; } }
- (void)beginConfiguration {}
- (void)commitConfiguration {}

// Apple's waits until it runs. Ours returns at once, so that leaving the app never waits behind a slow start; "running" is said with the first picture.
- (void)startRunning { dispatch_async(dispatch_get_main_queue(), ^{ [self begin]; }); }
- (void)stopRunning { dispatch_async(dispatch_get_main_queue(), ^{ self->_away = NO; [self end]; }); }

- (void)begin {
    _away = NO;
    if (_source) return;
    _pending = _quiet = _again = 0;
    _began = CACurrentMediaTime();
    _any = NO;
    if (!mainThread) mainThread = mach_thread_self();
    _source = [[HD2CameraSource alloc] initWithTaker:self];
    [_source start];
    OpenLibrary();
    _clock = [NSTimer timerWithTimeInterval:.5 target:self selector:@selector(look) userInfo:nil repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:_clock forMode:NSRunLoopCommonModes];
    beats++;
    watching = 1;
}
- (void)end {
    if (!_source) return;
    watching = 0;
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(restart) object:nil];
    [_clock invalidate];
    _clock = nil;
    [_source stop];
    _source = nil;
    BOOL was = self.running;
    self.running = NO;
    void (^taken)(UIImage *) = _taken;
    _taken = nil;
    if (taken) taken(nil);
    if (was) [[NSNotificationCenter defaultCenter] postNotificationName:AVCaptureSessionDidStopRunningNotification object:self];
}
- (void)giveUp:(HD2End)why {
    [self end];
    _pending = why;
    _seen = 1;
    [self late];
}
// Only an app on the screen says something and closes. While it is still being launched this waits; with the screen off or the app
// behind the home screen the camera simply stays off, and when Apple's code starts it again on the way back (-begin) this is forgotten.
- (void)late {
    if (_source || !_pending) return;
    if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) _seen = 0;
    else if (_seen++) { HD2End why = _pending; _pending = 0; Leave(why); return; }
    [self performSelector:@selector(late) withObject:nil afterDelay:1];
}
- (void)look {
    beats++;
    // Turns are counted, not the clock: after the main thread stood still this is called once, before the picture that already waits for it.
    if (++_quiet > 2 * Patience) [self giveUp:_any ? HD2EndStopped : HD2EndNoPicture];
}
- (void)photo:(void (^)(UIImage *))taken {
    if (!_source || !_any || _taken) { taken(nil); return; }
    _taken = [taken copy];
    [self takeWhenRoom];
}
- (void)takeWhenRoom {                                      // several small photos may wait for the card, but only one with 20 MB
    if (!_source || !_taken) return;
    if (saves >= (lastPhoto.size.width > 1000 ? 1 : 3)) { [self performSelector:_cmd withObject:nil afterDelay:.1]; return; }
    [_source takePhoto];
}

- (void)cameraPicture:(CGImageRef)picture {
    _quiet = 0;
    HD2PreviewLayer *layer = self.layer;
    if (!layer.paused || !_any) {
        CGFloat shape = (CGFloat)CGImageGetWidth(picture) / CGImageGetHeight(picture);
        if (fabsf(shape - layer.shape) > .001f) { layer.shape = shape; [layer setNeedsLayout]; }
        layer.contents = (__bridge id)picture;
    }
    if (_any) return;
    _any = YES;
    HD2Note([NSString stringWithFormat:@"first picture after %.1f s", CACurrentMediaTime() - _began]);
    self.running = YES;
    NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
    [c postNotificationName:AVCaptureDeviceDidStartRunningNotification object:theDevice];
    [c postNotificationName:AVCaptureSessionDidStartRunningNotification object:self];
    if (layer) [c postNotificationName:AVCaptureVideoPreviewLayerDidStartRunningNotification object:layer];     // opens the iris
}
- (void)cameraPhoto:(UIImage *)photo {
    void (^taken)(UIImage *) = _taken;
    _taken = nil;
    if (taken) taken(photo);
}
- (void)cameraEnded:(HD2End)why {
    if (why != HD2EndStopped || _again >= 3) { [self giveUp:why]; return; }
    _again++;
    _quiet = 0;
    [_source stop];
    void (^taken)(UIImage *) = _taken;
    _taken = nil;
    if (taken) taken(nil);
    [self performSelector:@selector(restart) withObject:nil afterDelay:1];      // by then it is known whether the app is being left
}
- (void)restart {                                           // three times in one use at most, then the message
    if (!_source) return;
    if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) { [self end]; _away = YES; return; }
    HD2Note([NSString stringWithFormat:@"the kernel ended the camera, new start %d", _again]);
    _quiet = 0;
    _source = [[HD2CameraSource alloc] initWithTaker:self];
    [_source start];
}
@end

// ---- the place of the photo
// Apple asks for it on the main thread in the moment of the first picture, and the first question to locationd waits for the answer.
// Here that question is asked in the background; Apple's own code runs two seconds after it and finds the way open.
static void (*appleLocationRun)(id, SEL);
static void LocationRun(id self, SEL s) {                   // main thread only
    static int ready;
    if (ready == 2) appleLocationRun(self, s);
    if (ready) return;                                      // 1: comes later and looks then at what is wanted
    ready = 1;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{
        CFAbsoluteTime from = CFAbsoluteTimeGetCurrent();
        Class c = (Class)objc_getClass("CLLocationManager");
        SEL ask = sel_registerName("authorizationStatusForBundleIdentifier:");
        if ([c respondsToSelector:ask]) ((int (*)(id, SEL, id))objc_msgSend)(c, ask, @"com.apple.camera");
        Note([NSString stringWithFormat:@"locationd answered after %.1f s", CFAbsoluteTimeGetCurrent() - from]);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * (int64_t)NSEC_PER_SEC), dispatch_get_main_queue(), ^{ ready = 2; appleLocationRun(self, s); });
    });
}

// ---- into Apple's classes
static id NewSession(id c, SEL s) NS_RETURNS_RETAINED;
static id NewSession(id c, SEL s) { return [HD2Session alloc]; }
static id NewOutput(id c, SEL s) NS_RETURNS_RETAINED;
static id NewOutput(id c, SEL s) { return [HD2StillOutput alloc]; }
static id NewLayer(id c, SEL s) NS_RETURNS_RETAINED;
static id NewLayer(id c, SEL s) { return [HD2PreviewLayer alloc]; }
static id Devices(id c, SEL s, NSString *type) { return [type isEqualToString:AVMediaTypeVideo] ? @[theDevice] : @[]; }
static id DefaultDevice(id c, SEL s, NSString *type) { return [type isEqualToString:AVMediaTypeVideo] ? theDevice : nil; }
static id InputFor(id c, SEL s, HD2Device *device, NSError **error) {
    if (!device) return nil;
    HD2Input *i = [HD2Input new];
    i.device = device;
    return i;
}

typedef id (*Init)(__attribute__((ns_consumed)) id, SEL) NS_RETURNS_RETAINED;
static Init appleInit;
static ptrdiff_t flagsAt;
static id ControllerInit(__attribute__((ns_consumed)) id old, SEL s) NS_RETURNS_RETAINED;
static id ControllerInit(__attribute__((ns_consumed)) id old, SEL s) {
    id me = appleInit(old, s);
    if (me) {
        uint32_t *flags = (uint32_t *)((uint8_t *)(__bridge void *)me + flagsAt);
        // video 0, focus 1, exposure 2, HDR 4, panorama 5, photo during video 6, flash 7, front 9: no. Back camera 8 and zoom 3: yes
        *flags = (*flags & ~0x2ffu) | 0x108u;
    }
    return me;
}

typedef id (*InitSurface)(__attribute__((ns_consumed)) id, SEL, void *, int) NS_RETURNS_RETAINED;
static InitSurface appleInitSurface;
static id NewFromSurface(__attribute__((ns_consumed)) id old, SEL s, void *surface, int way) NS_RETURNS_RETAINED;
static id NewFromSurface(__attribute__((ns_consumed)) id old, SEL s, void *surface, int way) {
    if (lastPhoto && (!surface || surface == (__bridge void *)lastPhoto))   // none: the small picture that flies into the corner
        return [[UIImage alloc] initWithCGImage:lastPhoto.CGImage scale:1 orientation:(UIImageOrientation)way];
    return surface ? appleInitSurface(old, s, surface, way) : nil;
}

@interface HD2Saved : NSObject
@property (copy) void (^after)(void);
@end
@implementation HD2Saved {
    CFTimeInterval _from;
    UIBackgroundTaskIdentifier _task;
}
static NSMutableSet *saving;
// JPEG and the way to assetsd take long here: on a thread of its own, so that screen and shutter go on. The app may finish it behind the home screen
- (void)save:(UIImage *)photo {
    static dispatch_queue_t line;
    if (!saving) { saving = [NSMutableSet set]; line = dispatch_queue_create("org.htcleo.camera.save", NULL); }
    [saving addObject:self];                                // UIKit does not keep its target
    saves = (int)saving.count;
    _from = CACurrentMediaTime();
    _task = [[UIApplication sharedApplication] beginBackgroundTaskWithExpirationHandler:^{ [self over]; }];
    dispatch_async(line, ^{ @autoreleasepool { UIImageWriteToSavedPhotosAlbum(photo, self, @selector(image:didFinishSavingWithError:contextInfo:), NULL); } });
}
- (void)over {
    UIBackgroundTaskIdentifier t = _task;
    _task = UIBackgroundTaskInvalid;
    if (t != UIBackgroundTaskInvalid) [[UIApplication sharedApplication] endBackgroundTask:t];
}
- (void)image:(UIImage *)photo didFinishSavingWithError:(NSError *)error contextInfo:(void *)info {
    NSLog(@"leo-camera: photo %@", error ? (id)error : @"saved");
    dispatch_async(dispatch_get_main_queue(), ^{
        if (error) [[[UIAlertView alloc] initWithTitle:[error localizedDescription] message:nil delegate:nil cancelButtonTitle:@"OK" otherButtonTitles:nil] show];
        if (self.after) self.after();
        HD2Note([NSString stringWithFormat:@"photo %@ after %.1f s", error ? @"NOT saved" : @"saved", CACurrentMediaTime() - self->_from]);
        [self over];
        [saving removeObject:self];
        saves = (int)saving.count;
    });
}
@end
static void SaveCameraImage(id self, SEL s, NSDictionary *payload, NSDictionary *metadata, NSDictionary *more, void (^enqueued)(void)) {
    UIImage *photo = payload[@"kPLCameraPhotoImageKey"];
    HD2Saved *job = [HD2Saved new];
    job.after = enqueued;                                   // lets go of the keep-alive that the camera screen holds
    if (photo) [job save:photo]; else if (enqueued) enqueued();
}

static BOOL Replace(Class c, const char *name, IMP with, IMP *old) {
    SEL s = sel_registerName(name);
    Method m = c ? class_getInstanceMethod(c, s) : NULL;
    if (!m) { NSLog(@"leo-camera: %s has no %s", c ? class_getName(c) : "?", name); return NO; }
    if (old) *old = method_getImplementation(m);
    class_replaceMethod(c, s, with, method_getTypeEncoding(m));     // adds it where it was only inherited, as +alloc
    return YES;
}
static Class Meta(const char *name) { Class c = (Class)objc_getClass(name); return c ? object_getClass(c) : Nil; }

// NO: something is not as in 6.1.6; then Apple's screen must not be started (own.m)
BOOL HD2PutUnderApplesScreen(void) {
    @autoreleasepool {
        Class controller = (Class)objc_getClass("PLCameraController");
        Ivar flags = controller ? class_getInstanceVariable(controller, "_cameraFlags") : NULL;
        // the bits are only touched if they are exactly the ones that were read out of 6.1.6
        static const char known[] = "{?=\"supportsVideo\"b1\"supportsFocus\"b1\"supportsExposure\"b1\"supportsZoom\"b1\"supportsHDR\"b1\"supportsPanorama\"b1"
            "\"supportsVideoStillCapture\"b1\"hasFlash\"b1\"hasBackCamera\"b1\"hasFrontCamera\"b1";
        if (!flags || strncmp(ivar_getTypeEncoding(flags), known, sizeof known - 1)) { NSLog(@"leo-camera: not the camera screen of 6.1.6, nothing changed"); return NO; }
        flagsAt = ivar_getOffset(flags);
        theDevice = [HD2Device new];
        BOOL good = Replace(controller, "init", (IMP)ControllerInit, (IMP *)&appleInit);
        good &= Replace([UIImage class], "_initWithIOSurface:imageOrientation:", (IMP)NewFromSurface, (IMP *)&appleInitSurface);
        good &= Replace((Class)objc_getClass("PLAssetsSaver"), "saveCameraImage:metadata:additionalProperties:requestEnqueuedBlock:", (IMP)SaveCameraImage, NULL);
        good &= Replace(Meta("AVCaptureSession"), "alloc", (IMP)NewSession, NULL);
        good &= Replace(Meta("AVCaptureStillImageOutput"), "alloc", (IMP)NewOutput, NULL);
        good &= Replace(Meta("AVCaptureVideoPreviewLayer"), "alloc", (IMP)NewLayer, NULL);
        good &= Replace(Meta("AVCaptureDevice"), "devicesWithMediaType:", (IMP)Devices, NULL);
        good &= Replace(Meta("AVCaptureDevice"), "defaultDeviceWithMediaType:", (IMP)DefaultDevice, NULL);
        good &= Replace(Meta("AVCaptureDeviceInput"), "deviceInputWithDevice:error:", (IMP)InputFor, NULL);
        // the button: both or neither. Not part of "good": without it the screen is the one of before
        Class view = (Class)objc_getClass("PLCameraView");
        if (view && class_getInstanceMethod(view, @selector(optionsAreVisible)) && class_getInstanceMethod(view, @selector(hideSettings)) &&
            Replace(view, "_toggleCameraButtonWasPressed:", (IMP)AskedForFront, NULL))
            Replace(controller, "hasFrontCamera", (IMP)HasFront, NULL);
        Replace((Class)objc_getClass("PLLocationController"), "_updateLocationRunState", (IMP)LocationRun, (IMP *)&appleLocationRun);     // without it: as before
        pthread_t watcher;
        if (!pthread_create(&watcher, NULL, Watch, NULL)) pthread_detach(watcher);
        NSLog(@"leo-camera: %s", good ? "in place" : "INCOMPLETE");
        return good;
    }
}
