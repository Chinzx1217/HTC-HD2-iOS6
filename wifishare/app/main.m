/* Wi-Fi Share for the HD2: pictures, songs and clipboard text between this phone and any browser on the same Wi-Fi.
 * share.c is the web server; this file is the screen and what only iOS can do: the photo library, the clipboard, small pictures.
 * The server runs from the moment the app is in front until it is left or the screen locks, on the Wi-Fi address only, with a new code each time. */
#import <UIKit/UIKit.h>
#import <AssetsLibrary/AssetsLibrary.h>
#import <AVFoundation/AVFoundation.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <mach/mach.h>
#include <net/if.h>
#include <netinet/in.h>
#include <notify.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#include "share.h"

#define L(key) NSLocalizedString(key, nil)
#define MEDIA "/private/var/mobile/Media"

// ---- room ----
/* Without the permanent storage every change to the disk is kept in a fixed piece of memory (the kernel's IOS7LeoHFSFile, at most an eighth of the
 * memory); deleting a file gives its part back. The free space that iOS reports has nothing to do with it. A kernel with wifishare/kernel/apply.py
 * says how full it is (kern.leodisk). With an older one there is only what the disk driver has written since the start: it can never hold more. */
typedef mach_port_t io_object_t;
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern kern_return_t IOServiceGetMatchingServices(mach_port_t master, CFDictionaryRef matching, io_object_t *found);
extern io_object_t IOIteratorNext(io_object_t iterator);
extern CFTypeRef IORegistryEntryCreateCFProperty(io_object_t entry, CFStringRef key, CFAllocatorRef allocator, uint32_t options);
extern kern_return_t IOObjectRelease(io_object_t object);

enum { SAFE = 5 << 20 };                // stays for iOS itself

static int Stays(void) {
    struct statfs s;
    return !statfs("/", &s) && (s.f_flags & MNT_JOURNALED);
}
static int64_t Written(BOOL *fault) {   // bytes since the start of the phone
    io_object_t all = 0, one;
    int64_t sum = 0;
    if (IOServiceGetMatchingServices(0, IOServiceMatching("IOBlockStorageDriver"), &all)) return -1;
    while ((one = IOIteratorNext(all))) {
        NSDictionary *d = CFBridgingRelease(IORegistryEntryCreateCFProperty(one, CFSTR("Statistics"), kCFAllocatorDefault, 0));
        if ([d isKindOfClass:[NSDictionary class]]) {
            sum += [d[@"Bytes (Write)"] longLongValue];
            if ([d[@"Errors (Write)"] longLongValue]) *fault = YES;
        }
        IOObjectRelease(one);
    }
    IOObjectRelease(all);
    return sum;
}
static int64_t Space(void) {
    @autoreleasepool {
        struct statfs s;
        if (statfs(MEDIA, &s)) return 0;
        int64_t disk = (int64_t)s.f_bavail * s.f_bsize - (16 << 20);
        if (Stays()) return disk;
        char line[200] = "";
        unsigned used, all;
        size_t n = sizeof(line) - 1;
        if (!sysctlbyname("kern.leodisk", line, &n, NULL, 0) && sscanf(line, "write buffer: %u of %u pages", &used, &all) == 2 && used <= all)
            return MIN(disk, ((int64_t)all - used) * 4096 - SAFE);
        uint64_t memory = 0;
        n = sizeof(memory);
        if (sysctlbyname("hw.memsize", &memory, &n, NULL, 0)) return 0;
        BOOL fault = NO;
        int64_t written = Written(&fault);
        if (written < 0 || fault) return 0;
        return MIN(disk, (int64_t)(memory / 8) - written - SAFE);
    }
}

// ---- what the server asks for ----
static ALAssetsLibrary *library;
static dispatch_queue_t slow;           // one thing after the other: each may need some megabytes

static int PhotosAllowed(void) { return [ALAssetsLibrary authorizationStatus] == ALAuthorizationStatusAuthorized; }

static void Give(uint32_t ticket, NSData *d, const char *type) {
    void *copy = d ? malloc(d.length + 1) : NULL;
    if (copy) memcpy(copy, d.bytes, d.length);
    ws_answer(ticket, copy ? 200 : 404, type, copy, d.length);
}
static void SavePhoto(uint32_t ticket, NSString *path) {
    NSData *d = [NSData dataWithContentsOfFile:path options:NSDataReadingMappedAlways error:NULL];     // not read into memory
    if (!d) { ws_answer(ticket, 500, NULL, NULL, 0); return; }
    [library writeImageDataToSavedPhotosAlbum:d metadata:nil completionBlock:^(NSURL *url, NSError *error) {
        (void)d;                        // until here
        ws_answer(ticket, !error ? 200 : PhotosAllowed() ? 500 : 403, NULL, NULL, 0);
    }];
}
static void Small(uint32_t ticket, NSString *path) {
    CGImageSourceRef s = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path], (__bridge CFDictionaryRef)@{(__bridge id)kCGImageSourceShouldCache: @NO});
    NSDictionary *p = s ? CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(s, 0, NULL)) : nil;
    int64_t pixels = [p[(__bridge id)kCGImagePropertyPixelWidth] longLongValue] * [p[(__bridge id)kCGImagePropertyPixelHeight] longLongValue];
    BOOL jpeg = s && [(__bridge NSString *)CGImageSourceGetType(s) isEqualToString:@"public.jpeg"];
    CGImageRef i = pixels > 0 && pixels <= (jpeg ? 25000000 : 3 << 20) ? CGImageSourceCreateThumbnailAtIndex(s, 0, (__bridge CFDictionaryRef)@{
        (__bridge id)kCGImageSourceCreateThumbnailFromImageAlways: @YES, (__bridge id)kCGImageSourceCreateThumbnailWithTransform: @YES,
        (__bridge id)kCGImageSourceThumbnailMaxPixelSize: @160, (__bridge id)kCGImageSourceShouldCache: @NO}) : NULL;
    if (s) CFRelease(s);
    if (!i) { ws_answer(ticket, 413, NULL, NULL, 0); return; }
    Give(ticket, UIImageJPEGRepresentation([UIImage imageWithCGImage:i], 0.6f), "image/jpeg");
    CGImageRelease(i);
}
static void ClipText(uint32_t ticket) {
    UIPasteboard *p = [UIPasteboard generalPasteboard];
    NSString *t = p.string ?: p.URL.absoluteString ?: @"";
    if (t.length > 100000) t = [t substringToIndex:100000];
    NSData *d = [NSJSONSerialization dataWithJSONObject:@{@"text": t, @"picture": @([p containsPasteboardTypes:UIPasteboardTypeListImage] ? 1 : 0)} options:0 error:NULL];
    Give(ticket, d, "application/json; charset=utf-8");
}
static void ClipPicture(uint32_t ticket) {
    UIPasteboard *p = [UIPasteboard generalPasteboard];
    NSData *d = [p dataForPasteboardType:@"public.jpeg"];
    if (d.length) { Give(ticket, d, "image/jpeg"); return; }
    d = [p dataForPasteboardType:@"public.png"];
    if (d.length) { Give(ticket, d, "image/png"); return; }
    UIImage *i = p.image;
    Give(ticket, i ? UIImageJPEGRepresentation(i, 0.9f) : nil, "image/jpeg");
}
/* Music (org.htcleo.music) reads its list of songs only when it starts. When nothing sounds it is ended, so the deleted song is not in the list
 * the next time; its place in the last song it has kept already. While something sounds only the song that Music has open is refused. */
extern int proc_listpids(uint32_t type, uint32_t info, void *buffer, int size);
extern int proc_name(int pid, void *buffer, uint32_t size);
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int size);
extern int proc_pidfdinfo(int pid, int fd, int flavor, void *buffer, int size);
static int MusicPid(void) {
    int pids[400], n = proc_listpids(1, 0, pids, sizeof(pids)) / (int)sizeof(int);
    for (int i = 0; i < n; i++) {
        char name[64] = "";
        if (pids[i] > 0 && proc_name(pids[i], name, sizeof(name)) > 0 && !strcmp(name, "Music~iphone")) return pids[i];
    }
    return 0;
}
static BOOL HasOpen(int pid, const char *path) {        // YES also when it cannot be found out
    struct stat s;
    struct { int32_t fd; uint32_t type; } f[256];
    int n = proc_pidinfo(pid, 1, 0, f, sizeof(f)) / (int)sizeof(f[0]);      // PROC_PIDLISTFDS
    if (n <= 0 || lstat(path, &s)) return YES;
    for (int i = 0; i < n; i++) {
        union { uint64_t align; char b[1300]; uint32_t w[300]; } v;         // vnode_fdinfo: 24 bytes about the opening, then dev, mode, links, inode
        if (f[i].type != 1) continue;                   // PROX_FDTYPE_VNODE
        if (proc_pidfdinfo(pid, f[i].fd, 1, &v, sizeof(v)) < 40) return YES;            // PROC_PIDFDVNODEINFO
        if (v.w[6] == (uint32_t)s.st_dev && v.w[8] == (uint32_t)s.st_ino) return YES;
    }
    return NO;
}
static void Release(uint32_t ticket, NSString *path) {
    int pid = MusicPid(), status = 200;
    if (pid && [[AVAudioSession sharedInstance] isOtherAudioPlaying]) status = HasOpen(pid, path.fileSystemRepresentation) ? 423 : 200;
    else if (pid) {
        kill(pid, SIGKILL);
        for (int i = 0; i < 40 && MusicPid() == pid; i++) usleep(50000);
    }
    ws_answer(ticket, status, NULL, NULL, 0);
}
static void Ask(int what, uint32_t ticket, const char *text, size_t n) {
    NSString *t = [[NSString alloc] initWithBytes:text length:n encoding:NSUTF8StringEncoding];
    dispatch_async(what == WS_SAVE_PHOTO || what == WS_THUMB || what == WS_RELEASE ? slow : dispatch_get_main_queue(), ^{
        @autoreleasepool {
            switch (what) {
                case WS_SAVE_PHOTO: SavePhoto(ticket, t); break;
                case WS_THUMB: Small(ticket, t); break;
                case WS_RELEASE: Release(ticket, t); break;
                case WS_GET_TEXT: ClipText(ticket); break;
                case WS_GET_PICTURE: ClipPicture(ticket); break;
                case WS_SET_TEXT:
                    if (t) [UIPasteboard generalPasteboard].string = t;         // without pasteboardd nothing is kept and nobody says so
                    ws_answer(ticket, !t ? 400 : [[UIPasteboard generalPasteboard].string isEqualToString:t] ? 200 : 500, NULL, NULL, 0);
                    break;
            }
        }
    });
}
static void Random(void *to, size_t n) { arc4random_buf(to, n); }

static NSString *WiFiAddress(void) {
    struct ifaddrs *all = NULL;
    NSString *found = nil;
    if (getifaddrs(&all)) return nil;
    for (struct ifaddrs *i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || strcmp(i->ifa_name, "en0") || !(i->ifa_flags & IFF_UP)) continue;
        struct in_addr a = ((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr;
        uint32_t v = ntohl(a.s_addr);
        char t[INET_ADDRSTRLEN];
        if (v && v >> 16 != 0xa9fe && inet_ntop(AF_INET, &a, t, sizeof(t))) found = @(t);
    }
    freeifaddrs(all);
    return found;
}

// ---- the screen ----
enum { SectionAddress, SectionCode, SectionNow, SectionRoom, Sections };
enum { RowDevices, RowPhotos, RowSongs, RowTexts, RowSent, RowsNow };

@interface WSScreen : UITableViewController
- (void)open;
- (void)close;
@end
@implementation WSScreen {
    NSString *_ip, *_shown, *_code;
    NSTimer *_timer;
    ws_state _s;
    ws_host _host;
    int64_t _space;
    int _beat, _error, _gone;           // _gone: checks without a Wi-Fi address
    BOOL _front;
    CFAbsoluteTime _opened;
    UIProgressView *_bar;
}
- (NSString *)fresh { return [NSString stringWithFormat:@"%06u", (unsigned)arc4random_uniform(1000000)]; }

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = L(@"Wi-Fi Share");
    _bar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    _bar.frame = CGRectMake(10, 40, 280, 9);
    _bar.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    static char page[1024], spool[1024];
    [[[NSBundle mainBundle] pathForResource:@"page" ofType:@"html"] getFileSystemRepresentation:page maxLength:sizeof(page)];
    [[NSTemporaryDirectory() stringByAppendingPathComponent:@"hd2share.spool"] getFileSystemRepresentation:spool maxLength:sizeof(spool)];
    _host = (ws_host){page, MEDIA "/DCIM", MEDIA "/Music", spool, Random, Space, PhotosAllowed, Stays, Ask};
}
- (BOOL)shouldAutorotate { return NO; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }

// ---- on and off ----
- (void)open {
    if (_front) return;
    _front = YES;
    _opened = CFAbsoluteTimeGetCurrent();
    if ([ALAssetsLibrary authorizationStatus] == ALAuthorizationStatusNotDetermined)        // iOS asks the owner now, not in the middle of the first picture
        [library enumerateGroupsWithTypes:ALAssetsGroupSavedPhotos usingBlock:^(ALAssetsGroup *g, BOOL *stop) {} failureBlock:^(NSError *e) {}];
    _timer = [NSTimer scheduledTimerWithTimeInterval:0.5 target:self selector:@selector(look) userInfo:nil repeats:YES];
    _beat = 0;
    [self look];
}
- (void)close {
    _front = NO;
    [_timer invalidate];
    _timer = nil;
    [self stop];
    [UIApplication sharedApplication].idleTimerDisabled = NO;
}
- (void)stop {
    ws_stop();
    _ip = _code = nil;
    if (Stays()) truncate(_host.spool, 0);      // on the permanent storage it would keep its place for nothing
}
- (void)start:(NSString *)ip {
    [[NSFileManager defaultManager] createDirectoryAtPath:@MEDIA "/Music" withIntermediateDirectories:YES attributes:nil error:NULL];
    _code = [self fresh];
    _error = EADDRINUSE;
    for (int port = 8080; port < 8090 && _error == EADDRINUSE; port++) _error = ws_start(&_host, ip.UTF8String, port, _code.UTF8String);
    if (_error) _code = nil; else _ip = ip;
}
- (void)look {
    if (!_front) return;
    if (_beat++ % 4 == 0) {                     // every two seconds: another address, or no Wi-Fi for more than 90 seconds. A short gap keeps the code and a half song.
        NSString *ip = WiFiAddress();
        _gone = ip ? 0 : _gone + 1;
        if (_ip && (ip ? ![ip isEqualToString:_ip] : _gone > 45)) [self stop];
        if (ip && !_ip) [self start:ip];
        _space = MAX(0, Space());
    }
    ws_look(&_s);
    [UIApplication sharedApplication].idleTimerDisabled = _ip && (_s.devices || _s.name[0] || CFAbsoluteTimeGetCurrent() - _opened < 180);
    if (_s.name[0]) [_bar setProgress:_s.total ? (float)_s.done / _s.total : 0 animated:NO];
    NSString *all = [NSString stringWithFormat:@"%@|%@|%d|%d|%d|%d|%d|%d|%d|%d|%d|%s|%s|%d", _ip, _code, _s.port, _s.devices, _s.photos, _s.songs, _s.texts, _s.sent, _s.locked, _gone > 0,
                     (int)(_space >> 20), _s.name, _s.trouble, PhotosAllowed()];
    if ([all isEqualToString:_shown]) return;
    _shown = all;
    [self.tableView reloadData];
}

// ---- the table ----
- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { return Sections; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return s == SectionCode ? 2 : s == SectionNow ? RowsNow : 1; }
- (NSString *)tableView:(UITableView *)t titleForHeaderInSection:(NSInteger)s { return s == SectionAddress ? L(@"Address") : s == SectionCode ? L(@"Code") : nil; }
- (NSString *)trouble {
    static NSDictionary *words;
    if (!words) words = @{@"space": L(@"A file was refused: not enough space. Restarting the phone frees it."), @"size": L(@"A file was refused: too large."),
        @"type": L(@"A file was refused: this kind does not work."), @"pixels": L(@"A picture was refused: too many pixels."), @"broken": L(@"A transfer broke off. Nothing of it was kept."),
        @"save": L(@"The photo library could not save a picture."), @"photos": L(@"Wi-Fi Share may not use Photos. Allow it in Settings > Privacy > Photos.")};
    return words[@(_s.trouble)];
}
- (NSString *)tableView:(UITableView *)t titleForFooterInSection:(NSInteger)s {
    switch (s) {
        case SectionAddress: return _ip && _gone ? L(@"Wi-Fi is interrupted. Sharing goes on when it is back.") : _ip ? L(@"Open this address in the browser of a phone or computer on the same Wi-Fi, then type the code.") : _error ? L(@"Sharing could not start.") : L(@"Connect to a Wi-Fi network in Settings.");
        case SectionCode: return _s.locked ? L(@"Too many wrong codes. Tap New Code.") : L(@"Works only while this screen is open. The connection is not encrypted: use it only on a Wi-Fi network you trust.");
        case SectionNow: return [ALAssetsLibrary authorizationStatus] == ALAuthorizationStatusDenied ? L(@"Wi-Fi Share may not use Photos. Allow it in Settings > Privacy > Photos.") :
            [self trouble] ?: _s.songs ? L(@"If Music is already open, close it in the app switcher to see the new songs.") : nil;
        default: return Stays() ? nil : L(@"Received pictures and songs are gone after the phone restarts. To keep songs, copy them with the HD2 songs tool on the PC.");
    }
}
- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)at {
    return at.section == SectionCode && at.row == 0 ? 58 : at.section == SectionNow && at.row == RowDevices && _s.name[0] ? 58 : 44;
}
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)at {
    BOOL middle = at.section == SectionAddress || at.section == SectionCode;
    NSString *kind = middle ? @"middle" : @"value";
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:kind];
    if (!c) c = [[UITableViewCell alloc] initWithStyle:middle ? UITableViewCellStyleDefault : UITableViewCellStyleValue1 reuseIdentifier:kind];
    UILabel *l = c.textLabel;
    BOOL button = at.section == SectionCode && at.row == 1;
    c.selectionStyle = button && _ip ? UITableViewCellSelectionStyleBlue : UITableViewCellSelectionStyleNone;
    l.textColor = [UIColor blackColor];
    l.font = [UIFont boldSystemFontOfSize:17];
    l.adjustsFontSizeToFitWidth = YES;
    if (_bar.superview == c.contentView) [_bar removeFromSuperview];
    if (middle) {
        UIColor *blue = [UIColor colorWithRed:0.22f green:0.33f blue:0.53f alpha:1];
        l.textAlignment = NSTextAlignmentCenter;
        if (at.section == SectionAddress) {
            l.font = [UIFont boldSystemFontOfSize:_ip ? 21 : 17];
            l.textColor = _ip ? blue : [UIColor grayColor];
            l.text = _ip ? [NSString stringWithFormat:@"http://%@:%d", _ip, _s.port] : L(@"No Wi-Fi");
        } else if (button) {
            l.text = L(@"New Code");
            l.textColor = _ip ? blue : [UIColor grayColor];
        } else {
            l.font = [UIFont boldSystemFontOfSize:36];
            l.textColor = _s.locked ? [UIColor grayColor] : blue;
            l.text = !_code ? @"\u2013" : _s.locked ? @"\u2013 \u2013 \u2013" : [NSString stringWithFormat:@"%@ %@", [_code substringToIndex:3], [_code substringFromIndex:3]];
        }
        return c;
    }
    c.detailTextLabel.text = nil;
    if (at.section == SectionRoom) {
        l.text = L(@"Free Space");
        c.detailTextLabel.text = [NSString stringWithFormat:L(@"about %d MB"), (int)(_space >> 20)];
    } else if (at.row == RowDevices) {
        if (_s.name[0]) {
            l.text = @(_s.name);
            _bar.frame = CGRectMake(10, 40, c.contentView.bounds.size.width - 20, 9);
            [c.contentView addSubview:_bar];
        } else l.text = _s.devices ? L(@"Connected Devices") : L(@"Waiting for a Connection");
        if (_s.devices && !_s.name[0]) c.detailTextLabel.text = [NSString stringWithFormat:@"%d", _s.devices];
    } else {
        l.text = at.row == RowPhotos ? L(@"Pictures Received") : at.row == RowSongs ? L(@"Songs Received") : at.row == RowTexts ? L(@"Texts Received") : L(@"Pictures Sent");
        c.detailTextLabel.text = [NSString stringWithFormat:@"%d", at.row == RowPhotos ? _s.photos : at.row == RowSongs ? _s.songs : at.row == RowTexts ? _s.texts : _s.sent];
    }
    return c;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)at {
    [t deselectRowAtIndexPath:at animated:YES];
    if (at.section != SectionCode || at.row != 1 || !_ip) return;
    _code = [self fresh];
    ws_new_code(_code.UTF8String);
    [self look];
}
@end

@interface WSApp : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@property (strong, nonatomic) WSScreen *screen;
@end
@implementation WSApp {
    int _locked, _dark;
}
/* The lock does not always put an app into the background: SpringBoard's own word for it */
- (void)lock {
    uint64_t locked = 0, dark = 0;
    notify_get_state(_locked, &locked);
    notify_get_state(_dark, &dark);
    if (locked || dark) [self.screen close];
    else if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive) [self.screen open];
}
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    library = [ALAssetsLibrary new];
    slow = dispatch_queue_create("org.htcleo.share", DISPATCH_QUEUE_SERIAL);
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.screen = [[WSScreen alloc] initWithStyle:UITableViewStyleGrouped];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:self.screen];
    [self.window makeKeyAndVisible];
    void (^look)(int) = ^(int token) { [self lock]; };
    notify_register_dispatch("com.apple.springboard.lockstate", &_locked, dispatch_get_main_queue(), look);
    notify_register_dispatch("com.apple.springboard.hasBlankedScreen", &_dark, dispatch_get_main_queue(), look);
    return YES;
}
/* "Resign active" also comes for a question of iOS or the notification centre: sharing goes on under those. Home and the lock end in the background. */
- (void)applicationDidBecomeActive:(UIApplication *)app { [self.screen open]; }
- (void)applicationDidEnterBackground:(UIApplication *)app { [self.screen close]; }
- (void)applicationWillTerminate:(UIApplication *)app { [self.screen close]; }
@end

int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"WSApp"); }
}
