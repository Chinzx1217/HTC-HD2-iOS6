// The film screen: tube.c decodes, an AudioQueue plays the sound and is the clock, a layer shows the pictures.
#import "HD2Player.h"
#import "HD2Lists.h"
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <sys/time.h>

enum { BUFFERS = 6, FRAMES = 4096, OPENING = 0, FILLING, PLAYING, PAUSED, ENDED, BROKEN };
static NSString *const PlacesKey = @"HD2Places", *const VolumeKey = @"HD2Volume";

static double Now(void) { return CACurrentMediaTime(); }

// ---- one picture as a CGImage; it is given back when the system lets go of it ----
typedef struct { tube *t; int slot; } Held;
static void GiveBack(void *info, const void *data, size_t size) {
    Held *h = info;
    tube_give(h->t, h->slot);
    free(h);
}

static CGImageRef Picture(tube *t, const tube_picture *p) {
    static CGColorSpaceRef rgb;
    if (!rgb) rgb = CGColorSpaceCreateDeviceRGB();
    Held *h = malloc(sizeof *h);
    if (!h) { tube_give(t, p->slot); return NULL; }
    h->t = t;
    h->slot = p->slot;
    CGDataProviderRef d = CGDataProviderCreateWithData(h, p->pixels, (size_t)(p->row * p->height), GiveBack);
    if (!d) { tube_give(t, p->slot); free(h); return NULL; }
    CGImageRef i = CGImageCreate((size_t)p->width, (size_t)p->height, 8, 32, (size_t)p->row, rgb,
                                 kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, d, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(d);
    return i;
}

// The display link keeps its target. This one does not keep the player.
@interface HD2Ticker : NSObject
@property (nonatomic, weak) id player;
@end

@interface HD2Player () <UIGestureRecognizerDelegate>
- (void)tick;
@end

@implementation HD2Ticker
- (void)tick:(CADisplayLink *)link { [(HD2Player *)self.player tick]; }
@end

@implementation HD2Player {
    id<HD2Source> _source;
    NSArray *_videos;
    NSInteger _which;
    int _turn;                                      // raised with every film: a late answer for an older one is dropped
    NSString *_name;
    tube *_tube;
    HD2Stream *_stream;
    UIView *_loaded;                                // how much of the film is in hand
    int _state;
    BOOL _closed, _wanted;                          // _wanted: play as soon as there is enough
    CADisplayLink *_link;

    AudioQueueRef _queue;
    int64_t _played;                                // frames heard since the start or the last seek
    double _silent, _last;                          // no sound device: time by the clock
    int64_t _stuckAt;
    double _stuckSince;
    BOOL _noQueue;

    CALayer *_film;
    UIView *_controls, *_panel, *_times;
    UIToolbar *_top;
    UILabel *_time, *_rest, *_message, *_numbers;
    UIButton *_play, *_next;
    UISlider *_slider, *_volume;
    UIActivityIndicatorView *_spinner;
    BOOL _dragging;
    double _hideAt, _place, _logAt, _labelAt;
    int _shownBefore;
    BOOL _wide, _upright;                           // a wide film; the phone is held upright
}

- (instancetype)initWithVideos:(NSArray *)videos at:(NSInteger)which source:(id<HD2Source>)source {
    if ((self = [super init])) {
        _videos = [videos copy];
        _which = which;
        _source = source;
        self.wantsFullScreenLayout = YES;
        self.modalTransitionStyle = UIModalTransitionStyleCrossDissolve;
    }
    return self;
}

- (BOOL)shouldAutorotate { return NO; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }

#pragma mark - Screen

static UILabel *Label(CGRect r, CGFloat size, NSTextAlignment how) {
    UILabel *l = [[UILabel alloc] initWithFrame:r];
    l.backgroundColor = [UIColor clearColor];
    l.textColor = [UIColor whiteColor];
    l.font = [UIFont boldSystemFontOfSize:size];
    l.textAlignment = how;
    return l;
}

// The signs on the buttons, drawn once each.
enum { SignPlay, SignPause, SignBack, SignNext, Signs };

static UIImage *Sign(int kind) {
    static UIImage *made[Signs];
    if (made[kind]) return made[kind];
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(30, 26), NO, 0);
    CGContextRef c = UIGraphicsGetCurrentContext();
    [[UIColor whiteColor] setFill];
    if (kind == SignPause) {
        CGContextFillRect(c, CGRectMake(6, 2, 7, 22));
        CGContextFillRect(c, CGRectMake(17, 2, 7, 22));
    } else {
        if (kind == SignBack) {                     // the same, seen in a mirror
            CGContextTranslateCTM(c, 30, 0);
            CGContextScaleCTM(c, -1, 1);
        }
        int n = kind == SignPlay ? 1 : 2;
        CGFloat x = n == 1 ? 6 : 1, w = n == 1 ? 21 : 12, y = n == 1 ? 2 : 5;
        for (int i = 0; i < n; i++, x += w) {
            CGContextMoveToPoint(c, x, y);
            CGContextAddLineToPoint(c, x + w, 13);
            CGContextAddLineToPoint(c, x, 26 - y);
            CGContextFillPath(c);
        }
        if (n == 2) CGContextFillRect(c, CGRectMake(25, 5, 3, 16));
    }
    made[kind] = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return made[kind];
}

- (UIButton *)sign:(int)kind frame:(CGRect)r action:(SEL)what {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
    b.frame = r;
    b.showsTouchWhenHighlighted = YES;
    [b setImage:Sign(kind) forState:UIControlStateNormal];
    [b addTarget:self action:what forControlEvents:UIControlEventTouchUpInside];
    [_panel addSubview:b];
    return b;
}

- (void)loadView {
    self.view = [[UIView alloc] initWithFrame:CGRectMake(0, 0, TUBE_CANVAS_W, TUBE_CANVAS_H)];
    self.view.backgroundColor = [UIColor blackColor];
    _film = [CALayer layer];
    _film.opaque = YES;
    _film.magnificationFilter = _film.minificationFilter = kCAFilterNearest;       // it is drawn in its true size
    [self.view.layer addSublayer:_film];

    _controls = [[UIView alloc] initWithFrame:CGRectMake(0, 0, TUBE_CANVAS_H, TUBE_CANVAS_W)];
    [self.view addSubview:_controls];
    CGFloat w = _controls.bounds.size.width, h = _controls.bounds.size.height;

    // above: Done, the time line, and the numbers for the speed test
    _top = [[UIToolbar alloc] initWithFrame:CGRectMake(0, 0, w, 44)];
    _top.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    _top.barStyle = UIBarStyleBlackTranslucent;
    _times = [[UIView alloc] initWithFrame:CGRectMake(0, 0, w - 134, 44)];
    CGFloat t = _times.bounds.size.width;
    _time = Label(CGRectMake(0, 0, 50, 44), 12, NSTextAlignmentRight);
    [_times addSubview:_time];
    _slider = [[UISlider alloc] initWithFrame:CGRectMake(56, 10, t - 112, 24)];
    _slider.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    [_slider addTarget:self action:@selector(slide) forControlEvents:UIControlEventValueChanged];
    [_slider addTarget:self action:@selector(slid) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
    [_times addSubview:_slider];
    _loaded = [[UIView alloc] initWithFrame:CGRectMake(58, 29, 0, 2)];
    _loaded.backgroundColor = [UIColor colorWithWhite:0.75 alpha:1];
    [_times addSubview:_loaded];
    _rest = Label(CGRectMake(t - 50, 0, 50, 44), 12, NSTextAlignmentLeft);
    _rest.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin;
    [_times addSubview:_rest];
    _top.items = @[ [[UIBarButtonItem alloc] initWithTitle:L(@"Done") style:UIBarButtonItemStyleDone target:self action:@selector(done)],
                    [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemFlexibleSpace target:nil action:NULL],
                    [[UIBarButtonItem alloc] initWithCustomView:_times],
                    [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemFlexibleSpace target:nil action:NULL],
                    [[UIBarButtonItem alloc] initWithTitle:@"i" style:UIBarButtonItemStylePlain target:self action:@selector(numbers)] ];
    [_controls addSubview:_top];

    // below: a dark glass plate with the three buttons and the film's volume (Apple's slider for the phone's stays empty here)
    _panel = [[UIView alloc] initWithFrame:CGRectMake((w - 290) / 2, h - 112, 290, 96)];
    _panel.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleRightMargin | UIViewAutoresizingFlexibleTopMargin;
    _panel.backgroundColor = [UIColor colorWithWhite:0.05 alpha:0.68];
    _panel.layer.cornerRadius = 12;
    _panel.layer.borderWidth = 1;
    _panel.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.3].CGColor;
    [_controls addSubview:_panel];
    [self sign:SignBack frame:CGRectMake(20, 4, 70, 50) action:@selector(backwards)];
    _play = [self sign:SignPause frame:CGRectMake(110, 4, 70, 50) action:@selector(playOrPause)];
    _next = [self sign:SignNext frame:CGRectMake(200, 4, 70, 50) action:@selector(forwards)];
    _volume = [[UISlider alloc] initWithFrame:CGRectMake(24, 60, 242, 24)];
    NSNumber *kept = [[NSUserDefaults standardUserDefaults] objectForKey:VolumeKey];
    _volume.value = kept ? kept.floatValue : 1;
    [_volume addTarget:self action:@selector(volumeMoved) forControlEvents:UIControlEventValueChanged];
    [_panel addSubview:_volume];
    [self layout:YES];

    _numbers = Label(CGRectMake(8, 45, w - 16, 43), 11, NSTextAlignmentLeft);
    _numbers.numberOfLines = 0;
    _numbers.hidden = YES;
    [_controls addSubview:_numbers];

    _spinner = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleWhiteLarge];
    _spinner.center = CGPointMake(w / 2, h / 2);
    _spinner.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleRightMargin |
                                UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleBottomMargin;
    [_spinner startAnimating];
    [_controls addSubview:_spinner];
    _message = Label(CGRectMake(20, h / 2 - 72, w - 40, 52), 14, NSTextAlignmentCenter);    // between the numbers and the wheel, off the plate
    _message.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleBottomMargin;
    _message.numberOfLines = 0;
    [_controls addSubview:_message];

    UITapGestureRecognizer *tap = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapped:)];
    tap.delegate = self;
    tap.cancelsTouchesInView = NO;
    [self.view addGestureRecognizer:tap];
    [self buttonFace];
}

// The buttons and sliders get their touches alone: a recognizer that sees them too takes a short tap away from them.
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)tap shouldReceiveTouch:(UITouch *)touch {
    if (!_top.hidden && (CGRectContainsPoint(_top.bounds, [touch locationInView:_top]) || CGRectContainsPoint(_panel.bounds, [touch locationInView:_panel]))) {
        _hideAt = _state == PLAYING ? Now() + 4 : 0;
        return NO;
    }
    return YES;
}

- (void)layout:(BOOL)turned {
    _controls.transform = CGAffineTransformIdentity;
    _controls.bounds = turned ? CGRectMake(0, 0, TUBE_CANVAS_H, TUBE_CANVAS_W) : CGRectMake(0, 0, TUBE_CANVAS_W, TUBE_CANVAS_H);
    _controls.center = CGPointMake(TUBE_CANVAS_W / 2, TUBE_CANVAS_H / 2);
    CGRect t = _times.frame;
    t.size.width = _controls.bounds.size.width - 134;     // a toolbar leaves the width of its views alone
    _times.frame = t;
    if (turned) _controls.transform = CGAffineTransformMakeRotation((CGFloat)M_PI_2);
}

// Wide films lie down as in Apple's app; a phone that is stood up again gets them small and upright.
- (void)phoneTurned {
    UIDeviceOrientation o = [UIDevice currentDevice].orientation;
    if (_state != PLAYING && _state != PAUSED) return;
    if (o == UIDeviceOrientationPortrait) _upright = YES;
    else if (UIDeviceOrientationIsLandscape(o)) _upright = NO;
    else return;
    if (!_tube || !_wide) return;
    tube_upright(_tube, _upright);
    [self layout:!_upright];
}

- (void)buttonFace {
    [_play setImage:Sign(_wanted && _state != ENDED ? SignPause : SignPlay) forState:UIControlStateNormal];
    _next.enabled = _which + 1 < (NSInteger)_videos.count;
}

- (void)showControls:(BOOL)on {
    _top.hidden = _panel.hidden = !on;
    _hideAt = on && _state == PLAYING ? Now() + 4 : 0;
}

- (void)tapped:(UITapGestureRecognizer *)tap { [self showControls:_top.hidden]; }

- (void)numbers { _numbers.hidden = !_numbers.hidden; }

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (_link || _closed) return;
    [UIApplication sharedApplication].idleTimerDisabled = YES;
    NSNotificationCenter *n = [NSNotificationCenter defaultCenter];
    [n addObserver:self selector:@selector(pause) name:UIApplicationWillResignActiveNotification object:nil];
    [[UIDevice currentDevice] beginGeneratingDeviceOrientationNotifications];
    [n addObserver:self selector:@selector(phoneTurned) name:UIDeviceOrientationDidChangeNotification object:nil];
    HD2Ticker *ticker = [HD2Ticker new];
    ticker.player = self;
    _link = [CADisplayLink displayLinkWithTarget:ticker selector:@selector(tick:)];
    [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    [_source filmIsPlaying:YES];
    [self loadFilm];
}

// Opens the film number _which.
- (void)loadFilm {
    int turn = ++_turn;
    HD2Video *v = _videos[(NSUInteger)_which];
    _name = v.ident;
    _state = OPENING;
    _wanted = YES;
    _place = 0;
    _message.text = v.title;
    [_spinner startAnimating];
    [self buttonFace];
    [self showControls:YES];
    [_source openVideo:v tell:^(NSString *what) {
        if (turn == self->_turn) self->_message.text = [NSString stringWithFormat:@"%@\n%@", v.title, what];
    } done:^(HD2Stream *stream, NSString *why) {
        if (turn != self->_turn) return;
        self->_stream = stream;
        if (stream) [self read:stream turn:turn];
        else [self broken:why ?: @"?"];
    }];
}

- (void)read:(HD2Stream *)stream turn:(int)turn {
    double from = [[[NSUserDefaults standardUserDefaults] dictionaryForKey:PlacesKey][_name] doubleValue];
    tube_source p = [stream picture], s = [stream sound];
    double began = Now();
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        const char *why = NULL;
        tube *t = tube_open(p, s, from, &why);
        dispatch_async(dispatch_get_main_queue(), ^{
            NSLog(@"HD2Tube: open %@ after %.1f s, from %.0f s", t ? @"ok" : @(why ?: "?"), Now() - began, from);
            if (turn != self->_turn) { if (t) dispatch_async(dispatch_get_global_queue(0, 0), ^{ tube_close(t); }); return; }
            if (!t) { [self broken:[[NSBundle mainBundle] localizedStringForKey:@(why ?: "?") value:nil table:nil]]; return; }
            self->_tube = t;
            [self opened];
        });
    });
}

// Lets go of the film that is open.
- (void)unloadFilm {
    _turn++;
    if (_state == PLAYING || _state == PAUSED) [self keepPlace:_place];
    [self soundOff];
    _film.contents = nil;
    _noQueue = _dragging = NO;
    _played = 0;
    tube *t = _tube;
    _tube = NULL;
    _stream = nil;
    _loaded.hidden = YES;
    _state = OPENING;
    if (t) dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{ tube_close(t); });
}

- (void)change:(NSInteger)to {
    [self unloadFilm];
    _which = to;
    [self loadFilm];
}

- (void)backwards {
    if (_place <= 3 && _which > 0) { [self change:_which - 1]; return; }
    if (!_tube) return;
    _wanted = YES;
    [self go:0];
}

- (void)forwards {
    if (_which + 1 < (NSInteger)_videos.count) [self change:_which + 1];
}

- (void)opened {
    tube_stats s;
    tube_look(_tube, &s);
    tube_shape shape = tube_fit(s.source_w, s.source_h, 1);
    _wide = shape.turned != 0;
    if (_wide && _upright) tube_upright(_tube, 1);
    [self layout:_wide && !_upright];
    _slider.maximumValue = (float)MAX(1, tube_length(_tube));
    _message.text = nil;
    _shownBefore = 0;
    _logAt = 0;
    _state = FILLING;
    [HD2Store watched:_videos[(NSUInteger)_which]];
}

- (void)broken:(NSString *)why {
    _state = BROKEN;
    [_spinner stopAnimating];
    _message.text = why;
    [self showControls:YES];
}

#pragma mark - Sound

static void Fill(void *info, AudioQueueRef q, AudioQueueBufferRef b) {
    tube_sound(info, b->mAudioData, FRAMES);
    b->mAudioDataByteSize = FRAMES * 4;
    AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

- (void)soundOff {
    if (!_queue) return;
    AudioQueueDispose(_queue, true);                // waits until no Fill is running
    _queue = NULL;
}

// Begins at played = 0.
- (void)begin {
    [self soundOff];
    _played = 0;
    _silent = 0;
    _last = _stuckSince = Now();
    _stuckAt = -1;
    _state = PLAYING;
    [_spinner stopAnimating];
    [self showControls:!_top.hidden];
    if (_noQueue) return;
    AudioStreamBasicDescription f = { tube_rate(_tube), kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0 };
    OSStatus e = AudioQueueNewOutput(&f, Fill, _tube, NULL, NULL, 0, &_queue);
    for (int i = 0; !e && i < BUFFERS; i++) {
        AudioQueueBufferRef b;
        e = AudioQueueAllocateBuffer(_queue, FRAMES * 4, &b);
        if (!e) Fill(_tube, _queue, b);
    }
    if (!e) AudioQueueSetParameter(_queue, kAudioQueueParam_Volume, _volume.value);
    if (!e) e = AudioQueueStart(_queue, NULL);
    if (e) {
        NSLog(@"HD2Tube: no sound device, %ld", (long)e);
        [self soundOff];
        [self withoutQueue];
    }
}

// Goes on by the clock from what tube.c has given out so far.
- (void)withoutQueue {
    _noQueue = YES;
    _silent = _played;
    _last = Now();
}

- (void)timeGoesOn {
    if (_queue) {
        AudioTimeStamp at;
        Boolean gap;
        if (!AudioQueueGetCurrentTime(_queue, NULL, &at, &gap) && (at.mFlags & kAudioTimeStampSampleTimeValid) && at.mSampleTime > _played)
            _played = (int64_t)at.mSampleTime;
        if (_played != _stuckAt) { _stuckAt = _played; _stuckSince = Now(); }
        else if (Now() - _stuckSince > 3) {
            NSLog(@"HD2Tube: the sound stands still at %lld, the film goes on without it", _played);
            [self soundOff];
            [self withoutQueue];
        }
        return;
    }
    static int16_t nothing[1024 * 2];
    double now = Now();
    double before = _silent;
    _silent += MIN(0.2, now - _last) * tube_rate(_tube);
    _last = now;
    for (int64_t n = (int64_t)before / 1024; n < (int64_t)_silent / 1024; n++) tube_sound(_tube, nothing, 1024);
    _played = (int64_t)_silent;
}

#pragma mark - Every picture

- (void)show {
    tube_picture p;
    if (!tube_take(_tube, _place, &p)) return;
    CGImageRef i = Picture(_tube, &p);
    if (!i) return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    CGRect r = CGRectMake((TUBE_CANVAS_W - p.width) / 2, (TUBE_CANVAS_H - p.height) / 2, p.width, p.height);
    if (!CGRectEqualToRect(_film.frame, r)) _film.frame = r;
    _film.contents = (__bridge id)i;
    [CATransaction commit];
    CGImageRelease(i);
}

- (void)tick {
    if (!_tube || _state == BROKEN) return;
    if (_state == FILLING) {
        _place = tube_clock(_tube, 0);
        [self show];
        if (tube_ready(_tube)) {
            if (_wanted) [self begin];
            else { _state = PAUSED; [_spinner stopAnimating]; }
        }
    } else if (_state == PLAYING) {
        [self timeGoesOn];
        _place = tube_clock(_tube, _played);
        [self show];
        if (tube_ended(_tube)) {
            _state = ENDED;
            _wanted = NO;
            [self soundOff];
            [self keepPlace:0];
            [self buttonFace];
            [self showControls:YES];
            tube_stats s;
            tube_look(_tube, &s);
            NSLog(@"HD2Tube: end of %@, %dx%d: decode %.1f ms, draw %.1f ms, shown %d, dropped %d, skipped %d, level %d", _name,
                  s.source_w, s.source_h, s.decode_ms, s.draw_ms, s.shown, s.late, s.skipped, s.level);
        }
    }
    double now = Now();
    if (_hideAt && now > _hideAt && !_dragging) [self showControls:NO];
    if (now > _labelAt) {
        _labelAt = now + 0.5;
        [self labels];
    }
}

- (void)labels {
    tube_stats s;
    tube_look(_tube, &s);
    BOOL waits = _state == FILLING || (_state == PLAYING && s.holding);
    if (waits) [_spinner startAnimating]; else [_spinner stopAnimating];
    if (!_top.hidden && !_dragging) {
        _slider.value = (float)_place;
        _time.text = HD2Clock(_place);
        _rest.text = [@"-" stringByAppendingString:HD2Clock(tube_length(_tube) - _place)];
    }
    net_state net = [_stream state];
    double length = tube_length(_tube), each = length > 1 ? net.size / length : 1;
    CGFloat room = _slider.frame.size.width - 4;
    _loaded.hidden = !net.size;
    if (net.size) _loaded.frame = CGRectMake(58 + room * net.from / net.size, 29, room * (net.to - net.from) / net.size, 2);
    double hand = MAX(0, net.to / each - _place);   // about
    if (_state == FILLING && !net.broken) _message.text = [NSString stringWithFormat:@"%@ %.0f s", L(@"Loading\u2026"), hand];
    else if (_state != BROKEN) _message.text = waits && net.broken ? L(@"The connection was lost.") : nil;
    double now = Now();
    NSString *text = nil;
    if (!_numbers.hidden || now > _logAt)
        text = [NSString stringWithFormat:@"%dx%d  decode %.1f ms  draw %.1f ms  shown %d  dropped %d  skipped %d\nqueue %d  level %d  behind %.2f s  %@%@\nserver %.0f KB/s  film %.0f KB/s  loaded ahead %.0f s  stops %d  lost %d",
                s.source_w, s.source_h, s.decode_ms, s.draw_ms, s.shown, s.late, s.skipped, s.queue, s.level, s.behind,
                s.sound_error ? [NSString stringWithFormat:@"sound error %d", s.sound_error] : @"", _noQueue ? @" no sound device" : @"",
                net.rate / 1000, each / 1000, hand, s.stops, net.drops];
    if (!_numbers.hidden) _numbers.text = text;
    if (now > _logAt) {
        double t = now - (_logAt - 10);
        if (_logAt && _state == PLAYING) NSLog(@"HD2Tube: %@ at %.1f s, %.1f pictures/s", [text stringByReplacingOccurrencesOfString:@"\n" withString:@"  "], _place, (s.shown - _shownBefore) / t);
        _shownBefore = s.shown;
        _logAt = now + 10;
        if (_state == PLAYING) [self keepPlace:_place];
    }
}

#pragma mark - Buttons

- (void)playOrPause {
    if (_state == BROKEN || !_tube) return;
    if (_wanted) { [self pause]; return; }
    _wanted = YES;
    if (_state == ENDED) [self go:0];
    else if (_state == PAUSED) {
        if (_queue || (_noQueue && _played)) {
            if (_queue) AudioQueueStart(_queue, NULL);
            _last = _stuckSince = Now();
            _state = PLAYING;
        } else {
            _state = FILLING;
        }
    }
    [self buttonFace];
    [self showControls:YES];
}

- (void)pause {
    if (!_wanted || _state == BROKEN) return;
    _wanted = NO;
    if (_state == PLAYING) {
        if (_queue) AudioQueuePause(_queue);
        _state = PAUSED;
        [self keepPlace:_place];
    }
    [self buttonFace];
    [self showControls:YES];
}

- (void)go:(double)to {
    if (!_tube) return;
    [self soundOff];
    _noQueue = NO;
    _played = 0;
    tube_seek(_tube, to);
    _place = tube_clock(_tube, 0);
    _state = FILLING;
    [self buttonFace];
}

- (void)volumeMoved {
    if (_queue) AudioQueueSetParameter(_queue, kAudioQueueParam_Volume, _volume.value);
    [[NSUserDefaults standardUserDefaults] setFloat:_volume.value forKey:VolumeKey];
    if (_state == PLAYING) _hideAt = Now() + 4;
}

- (void)slide {
    _dragging = YES;
    _time.text = HD2Clock(_slider.value);
    _rest.text = [@"-" stringByAppendingString:HD2Clock(_slider.maximumValue - _slider.value)];
}

- (void)slid {
    if (!_dragging) return;
    _dragging = NO;
    [self go:_slider.value];
    [self showControls:YES];
}

// The place in the last 50 films, for the next time.
- (void)keepPlace:(double)at {
    if (!_name.length || !_tube) return;
    double length = tube_length(_tube);
    NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
    NSMutableDictionary *all = [([d dictionaryForKey:PlacesKey] ?: @{}) mutableCopy];
    if (at > 30 && at < length - 30) {
        if (all.count >= 50 && !all[_name]) [all removeObjectForKey:all.allKeys[0]];
        all[_name] = @((int)at - 3);
    } else {
        [all removeObjectForKey:_name];
    }
    [d setObject:all forKey:PlacesKey];
}

- (void)done {
    [self.presentingViewController dismissViewControllerAnimated:NO completion:nil];
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [[UIApplication sharedApplication] setStatusBarHidden:YES withAnimation:UIStatusBarAnimationNone];
}

- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];
    [[UIApplication sharedApplication] setStatusBarHidden:NO withAnimation:UIStatusBarAnimationNone];
    if (_closed) return;
    _closed = YES;
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [UIApplication sharedApplication].idleTimerDisabled = NO;
    [[UIDevice currentDevice] endGeneratingDeviceOrientationNotifications];
    [_link invalidate];
    _link = nil;
    [self unloadFilm];
    [_source filmIsPlaying:NO];
}

@end
