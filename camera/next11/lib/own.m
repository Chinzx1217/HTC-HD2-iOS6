/* Which screen? Apple's camera screen ends itself with an exception when the program may not use the photo library, and it cannot ask.
 * So: allowed -> Apple's screen (leocamera.m); not yet -> our own (app/main.m, with Apple's pictures), where the first photo brings
 * iOS's question. With the answer yes the next start is Apple's.
 * dyld puts OwnMain in the place of UIApplicationMain for the program that this library is inserted into.
 * HD2_TEST_PATTERN 4 (emulator only): by turns bars, no picture, one that stops, then always bars; what is thrown and why the program ends
 * goes to the console and on the screen. */
#import <Foundation/Foundation.h>
#include <dlfcn.h>

static NSString *Word(NSString *text) {
    NSArray *all = @[
        @[@"The camera is not ready.", @"相机还没有准备好。", @"相機還沒有準備好。", @"カメラの準備ができていません。"],
        @[@"The camera is not sending a picture.", @"相机没有传来画面。", @"相機沒有傳來畫面。", @"カメラから映像が届きません。"],
        @[@"The picture has stopped.", @"画面停住了。", @"畫面停住了。", @"映像が止まりました。"],
        @[@"Camera will now close.", @"相机即将自动关闭。", @"相機即將自動關閉。", @"カメラを自動的に終了します。"],
        @[@"The photo could not be saved.", @"无法存储照片。", @"無法儲存照片。", @"写真を保存できませんでした。"]];
    NSArray *languages = [NSLocale preferredLanguages];
    NSString *l = languages.count ? languages[0] : @"en";
    int n = [l hasPrefix:@"zh-Hant"] ? 2 : [l hasPrefix:@"zh"] ? 1 : [l hasPrefix:@"ja"] ? 3 : 0;
    for (NSArray *a in all) if ([a[0] isEqualToString:text]) return a[n];
    return text;
}
#define L(text) Word(text)
#define HD2_INSIDE_APPLES_APP
#include "../app/main.m"

#if HD2_REPORT
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
extern id (*objc_setExceptionPreprocessor(id (*fn)(id)))(id);
extern int UIApplicationMain(int, char **, NSString *, NSString *);
static id (*before)(id);
static NSString *said = @"";
static int Console(void) {
    static int f = -1;
    if (f < 0) f = open("/dev/console", O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (f < 0) f = open("/var/mobile/Media/leo-camera.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    return f;
}
void HD2Say(NSString *what) {
    said = [said stringByAppendingFormat:@"%@\n", what];
    const char *c = [[NSString stringWithFormat:@"\nleo-camera: %@\n", what] UTF8String];
    write(Console(), c, strlen(c));
}
static NSString *Where(NSArray *addresses) {
    NSMutableString *s = [NSMutableString string];
    int n = 0;
    for (NSNumber *a in addresses) {
        Dl_info i;
        void *p = (void *)(uintptr_t)a.unsignedIntegerValue;
        if (dladdr(p, &i) && i.dli_fname) [s appendFormat:@"%s %s+%lu\n", strrchr(i.dli_fname, '/') + 1, i.dli_sname ?: "?", (unsigned long)((char *)p - (char *)(i.dli_saddr ?: i.dli_fbase))];
        if (++n == 16) break;
    }
    return s;
}
static id Thrown(id e) {
    if ([e isKindOfClass:[NSException class]]) HD2Say([NSString stringWithFormat:@"thrown %@: %@\n%@", [e name], [e reason], Where([NSThread callStackReturnAddresses])]);
    return before ? before(e) : e;
}
@interface HD2Tell : UIResponder <UIApplicationDelegate>
@end
@implementation HD2Tell
static UIWindow *told;
+ (void)show {
    told = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    told.windowLevel = 5000;
    UITextView *t = [[UITextView alloc] initWithFrame:told.bounds];
    t.font = [UIFont systemFontOfSize:9];
    t.text = said;
    t.editable = NO;
    [told addSubview:t];
    [told makeKeyAndVisible];
}
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options { [HD2Tell show]; return YES; }
@end
static void Ended(int number) {
    signal(number, SIG_DFL);
    @autoreleasepool { HD2Say([NSString stringWithFormat:@"signal %d\n%@", number, Where([NSThread callStackReturnAddresses])]); }
    if (![NSThread isMainThread]) { sleep(60); return; }
    if ([UIApplication sharedApplication]) { [HD2Tell show]; for (;;) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 10, false); }
    UIApplicationMain(0, NULL, @"UIApplication", @"HD2Tell");
}
static void Report(void) {
    before = objc_setExceptionPreprocessor(Thrown);
    signal(SIGABRT, Ended);
    HD2Say(@"library is running");
}
#endif

#if HD2_TEST_PATTERN == 4
int hd2Pattern = 1;
static void Turn(void) {
    FILE *f = fopen("/var/mobile/Media/leo-camera-starts", "a+");       // one letter per start
    int starts = 1;
    if (f) { fputc('x', f); fseek(f, 0, SEEK_END); starts = (int)ftell(f); fclose(f); }
    hd2Pattern = starts == 2 || starts == 3 ? starts : 1;
}
#endif

@interface PLPrivacy : NSObject
+ (id)sharedInstance;
- (BOOL)isPhotosAccessAllowed;                              // asks tccd, never the owner
@end
extern BOOL HD2PutUnderApplesScreen(void);                  // leocamera.m
typedef int (*Main)(int, char **, NSString *, NSString *);
static int OwnMain(int argc, char **argv, NSString *program, NSString *delegate) {
    Main apple = (Main)dlsym(RTLD_DEFAULT, "UIApplicationMain");
    if (apple == OwnMain || !apple) apple = UIApplicationMain;
    BOOL theirs = NO;
    @autoreleasepool {
#if HD2_REPORT
        Report();
#endif
#if HD2_TEST_PATTERN == 4
        Turn();
#endif
        Class privacy = NSClassFromString(@"PLPrivacy");
        theirs = [privacy respondsToSelector:@selector(sharedInstance)] && [[privacy sharedInstance] isPhotosAccessAllowed] && HD2PutUnderApplesScreen();
        NSLog(@"leo-camera: %@ screen", theirs ? @"Apple's" : @"own");
#if HD2_REPORT
        HD2Say([NSString stringWithFormat:@"%@ screen", theirs ? @"Apple's" : @"own"]);
#endif
    }
    return theirs ? apple(argc, argv, program, delegate) : apple(argc, argv, @"UIApplication", @"HD2CameraApp");
}
__attribute__((used, section("__DATA,__interpose"))) static const struct { const void *ours, *apples; } instead[] = {{(const void *)OwnMain, (const void *)UIApplicationMain}};
