#import "HD2CameraSource.h"
#include <mach/mach.h>
#include <unistd.h>
#import <QuartzCore/QuartzCore.h>
#include "picture.h"

// IOKit, only what is used (the SDK has no headers for it)
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern unsigned int IOServiceGetMatchingService(unsigned int, CFDictionaryRef);
extern kern_return_t IOServiceOpen(unsigned int, mach_port_t, uint32_t, unsigned int *);
extern kern_return_t IOServiceClose(unsigned int);
extern kern_return_t IOObjectRelease(unsigned int);
extern kern_return_t IOConnectCallScalarMethod(unsigned int, uint32_t, const uint64_t *, uint32_t, uint64_t *, uint32_t *);
#define BUSY ((kern_return_t)0xe00002d5)          // kIOReturnBusy: the last use is just being switched off

#ifndef HD2_TEST_PATTERN
#define HD2_TEST_PATTERN 0                        // 1 drawn picture, 2 never one, 3 stops after 5 s, 4 hd2Pattern says which. Only for the emulator, see build_app.py
#endif
#if HD2_TEST_PATTERN == 4
extern int hd2Pattern;
#define PATTERN hd2Pattern
#else
#define PATTERN HD2_TEST_PATTERN
#endif

@interface HD2CameraSource ()
@property (weak) id<HD2CameraSourceTaker> taker;
@property (assign) BOOL over, photo, waiting;     // over: no more messages, end the thread; waiting: a picture is on its way to the screen
@end

@implementation HD2CameraSource {
    unsigned int _open;
    const uint8_t *_raw;
#if HD2_TEST_PATTERN
    uint8_t *_drawn;
    int _count;
#endif
}

- (id)initWithTaker:(id<HD2CameraSourceTaker>)taker {
    if ((self = [super init])) self.taker = taker;
    return self;
}
- (void)start { [NSThread detachNewThreadSelector:@selector(work) toTarget:self withObject:nil]; }
- (void)stop { self.over = YES; }
- (void)takePhoto { self.photo = YES; }

- (void)tell:(void (^)(id<HD2CameraSourceTaker> taker))what {
    dispatch_async(dispatch_get_main_queue(), ^{ if (!self.over && self.taker) what(self.taker); });
}

// Memory for the small pictures, used again when the screen has let go of one: new memory costs a page fault for every 4 KB of every picture
enum { SMALL_BYTES = PIC_SMALL_W * PIC_SMALL_H * 4, SPARES = 4 };
static void *spare[SPARES];
static int spares;
static void *SmallTake(void) {
    void *p = NULL;
    @synchronized ([HD2CameraSource class]) { if (spares) p = spare[--spares]; }
    return p ?: malloc(SMALL_BYTES);
}
static void SmallBack(void *info, const void *p, size_t bytes) {
    @synchronized ([HD2CameraSource class]) { if (spares < SPARES) { spare[spares++] = (void *)p; p = NULL; } }
    free((void *)p);
}
static CGImageRef Small(void *points) CF_RETURNS_RETAINED;
static CGImageRef Small(void *points) {                     // takes the points over, also when it fails
    CGDataProviderRef from = CGDataProviderCreateWithData(NULL, points, SMALL_BYTES, SmallBack);
    if (!from) { free(points); return NULL; }
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(PIC_SMALL_W, PIC_SMALL_H, 8, 32, PIC_SMALL_W * 4, space, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, from, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(from);
    return image;
}

// a picture that owns its points
static CGImageRef Picture(NSMutableData *points, int w, int h) CF_RETURNS_RETAINED;
static CGImageRef Picture(NSMutableData *points, int w, int h) {
    CGDataProviderRef from = CGDataProviderCreateWithCFData((__bridge CFDataRef)points);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, space, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, from, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(from);
    return image;
}

#if HD2_TEST_PATTERN
- (BOOL)connect {
    _raw = _drawn = calloc(1, HD2CAM_BYTES);
    return _drawn != NULL;
}
- (void)disconnect { free(_drawn); _drawn = NULL; }
- (kern_return_t)next:(uint64_t *)out {
    usleep(100000);
    _count++;
    memset(out, 0, 4 * sizeof *out);
    if (PATTERN == 2 || (PATTERN == 3 && _count > 50)) return KERN_SUCCESS;
    static const int bars[8][3] = {{800,800,800},{800,800,80},{80,800,800},{80,800,80},{800,80,800},{800,80,80},{80,80,800},{80,80,80}};
    int bx = _count * 12 % (HD2CAM_WIDTH - 90), gx = 1 ^ (PIC_ORDER == 0 || PIC_ORDER == 2), gy = 1 ^ (PIC_ORDER == 2 || PIC_ORDER == 3);
    for (int y = 0; y < HD2CAM_HEIGHT; y++) for (int x = 0; x < HD2CAM_WIDTH; x += 6) {
        uint64_t six = 0;
        for (int i = 0; i < 6; i++) {
            const int *c = bars[(x + i) * 8 / HD2CAM_WIDTH];
            BOOL redRow = (y & 1) != gy, redColumn = ((x + i) & 1) != gx;
            int v = redRow == redColumn ? c[redRow ? 0 : 2] : c[1];
            if (y > 200 && y < 280 && x + i > bx && x + i < bx + 80) v = 1000;
            six |= (uint64_t)(v * (y + 240) / 720 + 20) << 10 * i;
        }
        memcpy(_drawn + y * HD2CAM_ROW + x / 6 * 8, &six, 8);
    }
    out[0] = HD2CAM_NEW;
    out[2] = _count;
    return KERN_SUCCESS;
}
- (void)light:(struct pic_state *)s {}
#else
- (BOOL)connect {
    kern_return_t r = BUSY;
    for (int i = 0; i < 25 && r == BUSY && !self.over; i++) {       // 2.5 s at most
        if (i) usleep(100000);
        unsigned int service = IOServiceGetMatchingService(0, IOServiceMatching(HD2CAM_SERVICE));
        if (!service) { NSLog(@"HD2Camera: no camera service, the kernel needs leo_camera=1"); return NO; }
        r = IOServiceOpen(service, mach_task_self(), 0, &_open);
        IOObjectRelease(service);
        if (r) { _open = 0; continue; }
        uint64_t out[2] = {0, 0};
        uint32_t n = 2;
        r = IOConnectCallScalarMethod(_open, HD2CAM_START, NULL, 0, out, &n);
        if (!r && n == 2 && out[0] && out[1] >= HD2CAM_BYTES) { _raw = (const uint8_t *)(uintptr_t)out[0]; return YES; }
        [self disconnect];
        if (!r) r = KERN_FAILURE;
    }
    if (!self.over) NSLog(@"HD2Camera: the kernel refuses the camera, %x", r);     // e00002d8 = "camera id" or "camera raw" is missing in this start
    return NO;
}
- (void)disconnect {
    _raw = NULL;
    if (_open) IOServiceClose(_open);             // the memory goes away with it
    _open = 0;
}
- (kern_return_t)next:(uint64_t *)out {
    uint64_t wait = 400;
    uint32_t n = 4;
    return IOConnectCallScalarMethod(_open, HD2CAM_PICTURE, &wait, 1, out, &n);
}
- (void)light:(struct pic_state *)s {
    uint64_t in[2] = {s->lines, s->gain};
    uint32_t n = 0;
    IOConnectCallScalarMethod(_open, HD2CAM_LIGHT, in, 2, NULL, &n);
}
#endif

- (void)work {
    @autoreleasepool {
        if (![self connect]) { [self tell:^(id<HD2CameraSourceTaker> t) { [t cameraEnded:HD2EndNotReady]; }]; return; }
        struct pic_state *s = malloc(sizeof *s);
        unsigned good = 0, mixed = 0, late = 0;
        CFTimeInterval since = CACurrentMediaTime(), spent = 0;
        if (s) pic_begin(s);
        while (s && !self.over) @autoreleasepool {
            uint64_t out[4] = {0, 0, 0, 0};
            kern_return_t r = [self next:out];
            if (r || out[0] == HD2CAM_ENDED) {
                NSLog(@"HD2Camera: ended, call %x reason %llu after %u pictures", r, out[1], good);
                BOOL any = good != 0;
                [self tell:^(id<HD2CameraSourceTaker> t) { [t cameraEnded:any ? HD2EndStopped : HD2EndNoPicture]; }];
                break;
            }
            if (out[0] != HD2CAM_NEW) continue;       // the five seconds are counted by the screen, not here
            void *points = SmallTake();
            if (!points) continue;
            CFTimeInterval from = CACurrentMediaTime();
            pic_small(s, _raw, points);
            spent += CACurrentMediaTime() - from;
            if (good % 150 == 149) {                        // about every 5 to 15 s: what the phone really does
                NSLog(@"HD2Camera: %.1f pictures/s, colours %.1f ms, not shown %u", 150 / (from - since), spent / 150 * 1000, late);
                since = from;
                spent = 0;
                late = 0;
            }
            CGImageRef picture = Small(points);
            if (picture && !self.waiting) {             // never more than one on its way: a slow screen must not fill the memory
                self.waiting = YES;
                [self tell:^(id<HD2CameraSourceTaker> t) { [t cameraPicture:picture]; }];
                dispatch_async(dispatch_get_main_queue(), ^{ CGImageRelease(picture); self.waiting = NO; });    // after the block above
            } else if (picture) { late++; CGImageRelease(picture); }
            // the balance needs some pictures; a mixed one is only taken if nothing better comes
            if (self.photo && good >= 4 && (!out[3] || ++mixed >= 10)) {
                self.photo = NO;
                mixed = 0;
                NSMutableData *all = [NSMutableData dataWithLength:PIC_FULL_W * PIC_FULL_H * 4];
                CGImageRef whole = NULL;
                if (all) { pic_full(s, _raw, all.mutableBytes); whole = Picture(all, PIC_FULL_W, PIC_FULL_H); }
                UIImage *photo = whole ? [UIImage imageWithCGImage:whole] : nil;
                if (whole) CGImageRelease(whole);
                [self tell:^(id<HD2CameraSourceTaker> t) { [t cameraPhoto:photo]; }];
            }
            if (++good % 4 == 0 && pic_exposure(s)) [self light:s];                             // the sensor needs two or three pictures to follow
        }
        free(s);
        [self disconnect];
    }
}

@end
