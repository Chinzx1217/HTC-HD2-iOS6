#import "HD2Tiles.h"
#import "core.h"
#import "http.h"
#import "tls.h"
#include <sys/stat.h>

enum { HAND = 40,                                       // pictures in memory, 256 KB each
       STORE = 6 << 20,                                 // bytes on the "disk", which on this phone is memory as long as there is no permanent storage
       LINES = 2, WEEK = 604800 };

// what is known of a wish
enum { NEW, LOOKING, MISSING, STALE, ASKING, DONE, FAILED };
@interface HD2Wish : NSObject {
@public
    int state, tries;
    double again;
    BOOL shown;
}
@end
@implementation HD2Wish
@end

@implementation HD2Tiles {
    NSString *_form, *_agent, *_folder;
    NSMutableDictionary *_hand;                         // main thread only
    NSMutableArray *_order;
    NSCondition *_lock;                                 // the rest belongs to it
    NSArray *_keys;
    NSMutableDictionary *_wishes;
    double _pause;                                      // the server does not want us: ask nothing until then
    int _refusals, _rests;                              // _rests: how often the app was left
    BOOL _resting;
    long long _stored;
}

- (instancetype)initWithAddress:(NSString *)form agent:(NSString *)agent {
    if ((self = [super init])) {
        _form = [form copy];
        _agent = [agent copy];
        _hand = [NSMutableDictionary dictionary];
        _order = [NSMutableArray array];
        _lock = [NSCondition new];
        _wishes = [NSMutableDictionary dictionary];
        _folder = [NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES)[0] stringByAppendingPathComponent:@"org.htcleo.maps/tiles"];
        [[NSFileManager defaultManager] createDirectoryAtPath:_folder withIntermediateDirectories:YES attributes:nil error:NULL];
        [NSThread detachNewThreadSelector:@selector(readStore) toTarget:self withObject:nil];
        for (int i = 0; i < LINES; i++) [NSThread detachNewThreadSelector:@selector(askServer) toTarget:self withObject:nil];
    }
    return self;
}

#pragma mark Main thread

- (UIImage *)inHand:(uint64_t)key {
    NSNumber *k = @(key);
    UIImage *i = _hand[k];
    if (i) { [_order removeObject:k]; [_order addObject:k]; }
    return i;
}

- (void)want:(NSArray *)keys {
    [_lock lock];
    _keys = [keys copy];
    NSMutableDictionary *now = [NSMutableDictionary dictionary];
    for (NSNumber *k in keys) {
        HD2Wish *w = _wishes[k];
        if (!w) { w = [HD2Wish new]; w->state = _hand[k] ? DONE : NEW; w->shown = _hand[k] != nil; }
        now[k] = w;
    }
    _wishes = now;
    [_lock broadcast];
    [_lock unlock];
}

- (void)give:(UIImage *)image key:(NSNumber *)k {
    dispatch_async(dispatch_get_main_queue(), ^{
        self->_hand[k] = image;
        [self->_order removeObject:k];
        [self->_order addObject:k];
        while (self->_order.count > HAND) { [self->_hand removeObjectForKey:self->_order[0]]; [self->_order removeObjectAtIndex:0]; }
        [self.user tile:k.unsignedLongLongValue came:image];
    });
}

- (void)say:(int)status { dispatch_async(dispatch_get_main_queue(), ^{ [self.user tilesStatus:status]; }); }

- (void)rest:(BOOL)yes {
    [_lock lock];
    _resting = yes;
    if (yes) _rests++;
    else for (HD2Wish *w in _wishes.allValues) { w->tries = 0; w->again = 0; }
    [_lock broadcast];
    [_lock unlock];
}

- (void)freeMemory {                                    // the layers keep what is on the screen
    [_hand removeAllObjects];
    [_order removeAllObjects];
}

- (void)forgetStored {
    NSFileManager *m = [NSFileManager defaultManager];
    for (NSString *n in [m contentsOfDirectoryAtPath:_folder error:NULL]) [m removeItemAtPath:[_folder stringByAppendingPathComponent:n] error:NULL];
    [_lock lock];
    _stored = 0;
    [_lock unlock];
}

#pragma mark Store

- (NSString *)fileOf:(NSNumber *)k {
    int z, x, y;
    tile_of_key(k.unsignedLongLongValue, &z, &x, &y);
    return [_folder stringByAppendingPathComponent:[NSString stringWithFormat:@"%d-%d-%d", z, x, y]];
}

// Decoded here, so that the main thread has nothing left to do with it
static UIImage *Picture(NSData *png) {
    CGImageRef raw = [UIImage imageWithData:png].CGImage;
    if (!raw || CGImageGetWidth(raw) != TILE || CGImageGetHeight(raw) != TILE) return nil;
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(NULL, TILE, TILE, 8, TILE * 4, rgb, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(rgb);
    if (!c) return nil;
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, TILE, TILE));
    CGContextDrawImage(c, CGRectMake(0, 0, TILE, TILE), raw);
    CGImageRef made = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    UIImage *i = made ? [UIImage imageWithCGImage:made] : nil;
    CGImageRelease(made);
    return i;
}

static NSData *Stored(NSString *file, keep_head *h) {
    NSData *d = [NSData dataWithContentsOfFile:file];
    if (d.length <= sizeof *h) return nil;
    memcpy(h, d.bytes, sizeof *h);
    h->etag[sizeof h->etag - 1] = 0;
    return h->magic == KEEP_MAGIC && h->bytes == d.length - sizeof *h ? [d subdataWithRange:NSMakeRange(sizeof *h, h->bytes)] : nil;
}

static long long Room(long long bytes) { return (bytes + 4095) / 4096 * 4096; }

- (void)keep:(NSData *)png head:(keep_head)h file:(NSString *)file {
    NSMutableData *d = [NSMutableData dataWithBytes:&h length:sizeof h];
    [d appendData:png];
    struct stat old;
    long long was = stat(file.fileSystemRepresentation, &old) ? 0 : Room(old.st_size);
    if (![d writeToFile:file atomically:YES]) return;
    [_lock lock];
    _stored += Room((long long)d.length) - was;
    BOOL full = _stored > STORE;
    if (full) _stored = STORE * 3 / 4;                  // only one of the threads clears up
    [_lock unlock];
    if (full) [self trimTo:STORE * 3 / 4];
}

// The oldest go first
- (void)trimTo:(long long)limit {
    NSMutableArray *all = [NSMutableArray array];
    long long sum = 0;
    for (NSString *n in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:_folder error:NULL]) {
        NSString *f = [_folder stringByAppendingPathComponent:n];
        struct stat s;
        if (stat(f.fileSystemRepresentation, &s)) continue;
        sum += Room(s.st_size);
        [all addObject:@[ @(s.st_mtime), f, @(Room(s.st_size)) ]];
    }
    [all sortUsingComparator:^NSComparisonResult(NSArray *a, NSArray *b) { return [a[0] compare:b[0]]; }];
    for (NSArray *a in all) {
        if (sum <= limit) break;
        if (!unlink([a[1] fileSystemRepresentation])) sum -= [a[2] longLongValue];
    }
    [_lock lock];
    _stored = sum;
    [_lock unlock];
}

// LOCKED: the first wish in one of two states; what failed counts as missing again when its time has come
- (HD2Wish *)next:(int)a or:(int)b key:(NSNumber **)k {
    double now = wall();
    for (NSNumber *n in _keys) {
        HD2Wish *w = _wishes[n];
        if (w->state == FAILED && now > w->again) w->state = w->shown ? STALE : MISSING;
        if (w->state == a || w->state == b) { *k = n; return w; }
    }
    return nil;
}

- (void)readStore {
    [NSThread currentThread].name = @"tiles store";
    @autoreleasepool { [self trimTo:STORE]; }
    for (;;) @autoreleasepool {
        NSNumber *k = nil;
        HD2Wish *w;
        [_lock lock];
        while (!(w = [self next:NEW or:NEW key:&k])) [_lock wait];
        w->state = LOOKING;
        [_lock unlock];
        keep_head h;
        NSData *png = Stored([self fileOf:k], &h);
        UIImage *i = png ? Picture(png) : nil;
        [_lock lock];
        w->shown = i != nil;
        w->state = !i ? MISSING : h.until > (int64_t)wall() && h.until < (int64_t)wall() + 60 * 86400 ? DONE : STALE;       // a clock that was wrong does not keep it for years
        [_lock broadcast];
        [_lock unlock];
        if (i) [self give:i key:k];
    }
}

#pragma mark Server

- (void)askServer {
    [NSThread currentThread].name = @"tiles server";
    http_line *line = http_new(_agent.UTF8String);
    for (;;) @autoreleasepool {
        NSNumber *k = nil;
        HD2Wish *w = nil;
        [_lock lock];
        for (;;) {
            if (!_resting && wall() >= _pause && ((w = [self next:MISSING or:MISSING key:&k]) || (w = [self next:STALE or:STALE key:&k]))) break;
            [_lock waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:_keys.count && !_resting ? 2 : 3600]];
        }
        w->state = ASKING;
        BOOL shown = w->shown;
        int rests = _rests;
        [_lock unlock];

        NSString *file = [self fileOf:k];
        keep_head h;
        memset(&h, 0, sizeof h);
        NSData *old = shown ? Stored(file, &h) : nil;
        int z, x, y;
        char url[600];
        http_answer a = { .status = -3 };
        tile_of_key(k.unsignedLongLongValue, &z, &x, &y);
        if (url_tile(_form.UTF8String, z, x, y, url, sizeof url)) http_get(line, url, old ? h.etag : NULL, WEEK, 25, 1 << 20, NULL, &a);
        UIImage *i = nil;
        if (a.status == 200 && a.data) {
            NSData *png = [NSData dataWithBytesNoCopy:a.data length:(NSUInteger)a.bytes freeWhenDone:YES];
            if ((i = Picture(png))) {
                h.magic = KEEP_MAGIC;
                h.bytes = (uint32_t)a.bytes;
                h.until = (int64_t)wall() + a.fresh;
                memcpy(h.etag, a.etag, sizeof h.etag);
                [self keep:png head:h file:file];
                [self give:i key:k];
            } else a.status = -3;
        } else free(a.data);
        if (a.status == 304 && old) {
            h.until = (int64_t)wall() + a.fresh;
            [self keep:old head:h file:file];
        }
        BOOL good = a.status == 200 || a.status == 304 || a.status == 404;
        BOOL refused = a.status == 403 || a.status == 418 || a.status == 429 || a.status == 503;
        [_lock lock];
        BOOL cut = !good && !refused && rests != _rests;    // the app was stopped in the middle of it: no fault of the network
        if (good) { w->state = DONE; _refusals = 0; }
        else if (cut) w->state = shown ? STALE : MISSING;
        else {
            static const int rest[] = { 4, 10, 30, 90, 300 };
            w->state = FAILED;
            w->again = wall() + rest[MIN(4, w->tries++)];
            if (refused) _pause = wall() + 60 * (1 << MIN(5, _refusals++));      // one minute, two, ... half an hour
        }
        [_lock unlock];
        if (!cut) [self say:good ? 200 : a.status];
    }
}

@end
