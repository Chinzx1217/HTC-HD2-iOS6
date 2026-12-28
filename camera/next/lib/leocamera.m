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
 * Not there: focus, flash, zoom, HDR, panorama, video, front camera. PLCameraController answers "no" to these, so the screen does
 * not offer them. One exception: the button that turns the camera round is Apple's and in its usual place, but it only says that
 * this phone has no front camera (AskedForFront). The flag inside PLCameraController stays "no": nothing ever looks for that camera.
 *
 * No picture for five seconds, or no camera: camera off, a short message, home screen. */
#import "HD2CameraSource.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <pthread.h>
#include <unistd.h>

extern NSString *const AVMediaTypeVideo, *const AVCaptureSessionDidStartRunningNotification, *const AVCaptureSessionDidStopRunningNotification,
    *const AVCaptureDeviceDidStartRunningNotification, *const AVCaptureVideoPreviewLayerDidStartRunningNotification;
extern const CFStringRef kCGImagePropertyOrientation;
extern void AudioServicesPlaySystemSound(unsigned sound);

static const CFTimeInterval Patience = 5, Reading = 3;      // seconds without a picture; seconds for the message
static UIImage *lastPhoto;                                  // main thread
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
- (float)videoMaxScaleAndCropFactor { return 1; }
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
@property (strong, nonatomic) HD2Connection *connection;
@end
@implementation HD2PreviewLayer
@synthesize session = _session, videoGravity = _videoGravity, paused = _paused, connection = _connection;
STANDS_FOR("AVCaptureVideoPreviewLayer")
- (id)init {
    if ((self = [super init])) {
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
    CGFloat ratio = own.width * stretch / own.height, ours = 480 / 648.f;
    self.contentsRect = ratio < ours ? CGRectMake((1 - ratio / ours) / 2, 0, ratio / ours, 1) : CGRectMake(0, (1 - ours / ratio) / 2, 1, ours / ratio);
}
@end

// ---- photos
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
    handler = [handler copy];
    dispatch_async(dispatch_get_main_queue(), ^{
        self.capturingStillImage = YES;
        AudioServicesPlaySystemSound(1108);
        void (^finish)(UIImage *) = ^(UIImage *photo) {
            self.capturingStillImage = NO;
            lastPhoto = photo;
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
static void Leave(HD2End why) {
    static BOOL leaving;
    if (leaving) return;
    leaving = YES;
    NSLog(@"leo-camera: closing the app, reason %d", why);
    [[[UIAlertView alloc] initWithTitle:Text(why - 1) message:Text(3) delegate:nil cancelButtonTitle:nil otherButtonTitles:nil] show];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(Reading * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        UIApplication *app = [UIApplication sharedApplication];
        if ([app respondsToSelector:@selector(suspend)]) [app performSelector:@selector(suspend)];      // as the Home button, with its animation
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ exit(0); });
    });
}

// If the main thread itself stands still for 10 s while the camera is on, the app ends and the kernel switches the camera off.
// It counts its own turns, not the clock: a suspended app is never ended for that.
static volatile unsigned beats;
static volatile int watching;
static void *Watch(void *unused) {
    unsigned seen = 0, still = 0;
    for (;;) {
        usleep(500000);
        if (!watching || beats != seen) { seen = beats; still = 0; }
        else if (++still >= 20) _exit(1);
    }
    return unused;
}

// ---- the session
@implementation HD2Session {
    NSMutableArray *_inputs, *_outputs;
    HD2CameraSource *_source;                               // from here on main thread only
    NSTimer *_clock;
    CFTimeInterval _alive;
    BOOL _any;
    int _pending, _seen;                                    // a reason to close, not said yet; how often the app was seen on the screen since
    void (^_taken)(UIImage *);
}
STANDS_FOR("AVCaptureSession")
- (id)init {
    if ((self = [super init])) { _inputs = [NSMutableArray array]; _outputs = [NSMutableArray array]; self.sessionPreset = @"AVCaptureSessionPresetPhoto"; }
    return self;
}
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
- (void)stopRunning { dispatch_async(dispatch_get_main_queue(), ^{ [self end]; }); }

- (void)begin {
    if (_source) return;
    _pending = 0;
    _any = NO;
    _alive = CACurrentMediaTime();
    _source = [[HD2CameraSource alloc] initWithTaker:self];
    [_source start];
    _clock = [NSTimer timerWithTimeInterval:.5 target:self selector:@selector(look) userInfo:nil repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:_clock forMode:NSRunLoopCommonModes];
    beats++;
    watching = 1;
}
- (void)end {
    if (!_source) return;
    watching = 0;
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
    if (CACurrentMediaTime() - _alive > Patience) [self giveUp:_any ? HD2EndStopped : HD2EndNoPicture];
}
- (void)photo:(void (^)(UIImage *))taken {
    if (!_source || !_any || _taken) { taken(nil); return; }
    _taken = [taken copy];
    [_source takePhoto];
}

- (void)cameraPicture:(CGImageRef)picture {
    _alive = CACurrentMediaTime();
    HD2PreviewLayer *layer = self.layer;
    if (!layer.paused || !_any) layer.contents = (__bridge id)picture;
    if (_any) return;
    _any = YES;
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
- (void)cameraEnded:(HD2End)why { [self giveUp:why]; }
@end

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
        // video 0, focus 1, exposure 2, zoom 3, HDR 4, panorama 5, photo during video 6, flash 7, front 9: no. Back camera 8: yes
        *flags = (*flags & ~0x2ffu) | 0x100u;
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
@implementation HD2Saved
static NSMutableSet *saving;
- (void)save:(UIImage *)photo {
    if (!saving) saving = [NSMutableSet set];
    [saving addObject:self];                                // UIKit does not keep its target
    UIImageWriteToSavedPhotosAlbum(photo, self, @selector(image:didFinishSavingWithError:contextInfo:), NULL);
}
- (void)image:(UIImage *)photo didFinishSavingWithError:(NSError *)error contextInfo:(void *)info {
    NSLog(@"leo-camera: photo %@", error ? (id)error : @"saved");
    dispatch_async(dispatch_get_main_queue(), ^{
        if (error) [[[UIAlertView alloc] initWithTitle:[error localizedDescription] message:nil delegate:nil cancelButtonTitle:@"OK" otherButtonTitles:nil] show];
        if (self.after) self.after();
        [saving removeObject:self];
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
        pthread_t watcher;
        if (!pthread_create(&watcher, NULL, Watch, NULL)) pthread_detach(watcher);
        NSLog(@"leo-camera: %s", good ? "in place" : "INCOMPLETE");
        return good;
    }
}
