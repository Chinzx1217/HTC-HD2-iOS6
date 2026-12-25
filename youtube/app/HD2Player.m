// The film screen: tube.c decodes, an AudioQueue plays the sound and is the clock, a layer shows the pictures.
#import "HD2Player.h"
#import "HD2Lists.h"
#import "HD2OnlineSource.h"
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <sys/time.h>
#include "limit.h"

enum { TOP = 64, BUFFERS = 6, FRAMES = 4096, OPENING = 0, FILLING, PLAYING, PAUSED, ENDED, BROKEN };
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

@interface HD2Player () <UIGestureRecognizerDelegate, UINavigationControllerDelegate>
- (void)tick;
- (void)pause;
@end

static void SoundIsFilm(BOOL on);
static void RouteChanged(void *player, AudioSessionPropertyID what, UInt32 size, const void *info);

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
    double _resume;                                 // 1 + the place at which a film that is opened again goes on, 0 = the one kept
    double _waitsSince, _readsSince;                // the wheel turns since then, 0 = it does not; the server has given the film since then
    int _shownBefore;
    int _side, _shownSide;                          // how iOS has turned the screen, as in tube.h; how the picture on it is turned
    UIInterfaceOrientation _byHand;                 // wanted with the button, 0 = as the phone is held
    BOOL _again, _swapping;                         // shown before; only away for a moment to come back turned
    UIStatusBarStyle _barBefore;
    UINavigationController *_page;                  // upright: below the film
    HD2DetailScreen *_details;
    CGFloat _tall, _gap;                            // height of the film upright; what iOS leaves free above the page for a status bar that is not there
    UIView *_frame;                                 // cuts that off
}

- (instancetype)initWithVideos:(NSArray *)videos at:(NSInteger)which source:(id<HD2Source>)source {
    if ((self = [super init])) {
        _videos = [videos copy];
        _which = which;
        _source = source;
        _tall = 164;                                // 16:9
        self.wantsFullScreenLayout = YES;
        self.modalTransitionStyle = UIModalTransitionStyleCrossDissolve;
    }
    return self;
}

// iOS turns this screen itself, and with it the status bar, the volume sign and every message; the lists stay upright.
- (BOOL)shouldAutorotate { return YES; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskAllButUpsideDown; }
- (UIInterfaceOrientation)preferredInterfaceOrientationForPresentation {
    if (_byHand) return _byHand;
    switch ([UIDevice currentDevice].orientation) {
        case UIDeviceOrientationLandscapeLeft: return UIInterfaceOrientationLandscapeRight;
        case UIDeviceOrientationLandscapeRight: return UIInterfaceOrientationLandscapeLeft;
        default: return UIInterfaceOrientationPortrait;                             // upright, flat on the table or not known
    }
}

static int Side(UIInterfaceOrientation o) { return o == UIInterfaceOrientationLandscapeRight ? 1 : o == UIInterfaceOrientationLandscapeLeft ? -1 : 0; }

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
enum { SignPlay, SignPause, SignBack, SignNext, SignTurn, Signs };

static UIImage *Sign(int kind) {
    static UIImage *made[Signs];
    if (made[kind]) return made[kind];
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(30, 26), NO, 0);
    CGContextRef c = UIGraphicsGetCurrentContext();
    [[UIColor whiteColor] setFill];
    if (kind == SignPause) {
        CGContextFillRect(c, CGRectMake(6, 2, 7, 22));
        CGContextFillRect(c, CGRectMake(17, 2, 7, 22));
    } else if (kind == SignTurn) {                  // a standing screen, a lying one and the way from one to the other
        [[UIColor whiteColor] setStroke];
        CGContextSetLineWidth(c, 2);
        CGContextStrokeRect(c, CGRectMake(3, 4, 9, 15));
        CGContextStrokeRect(c, CGRectMake(12, 15, 15, 9));
        CGContextAddArc(c, 15, 11, 7, (CGFloat)-M_PI_2, 0, 0);
        CGContextStrokePath(c);
        CGContextMoveToPoint(c, 18, 9);
        CGContextAddLineToPoint(c, 26, 9);
        CGContextAddLineToPoint(c, 22, 14);
        CGContextFillPath(c);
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

    _controls = [[UIView alloc] initWithFrame:self.view.bounds];
    _controls.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    [self.view addSubview:_controls];
    CGFloat w = _controls.bounds.size.width, h = _controls.bounds.size.height;

    // above: Done, the time line, and the numbers for the speed test
    _top = [[UIToolbar alloc] initWithFrame:CGRectMake(0, 20, w, 44)];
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
    _panel.backgroundColor = [UIColor colorWithWhite:0.05 alpha:0.68];
    _panel.layer.cornerRadius = 12;
    _panel.layer.borderWidth = 1;
    _panel.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.3].CGColor;
    [_controls addSubview:_panel];
    [self sign:SignBack frame:CGRectMake(20, 4, 70, 50) action:@selector(backwards)];
    _play = [self sign:SignPause frame:CGRectMake(110, 4, 70, 50) action:@selector(playOrPause)];
    _next = [self sign:SignNext frame:CGRectMake(200, 4, 70, 50) action:@selector(forwards)];
    _volume = [[UISlider alloc] initWithFrame:CGRectMake(24, 60, 200, 24)];
    NSNumber *kept = [[NSUserDefaults standardUserDefaults] objectForKey:VolumeKey];
    _volume.value = kept ? kept.floatValue : 1;
    [_volume addTarget:self action:@selector(volumeMoved) forControlEvents:UIControlEventValueChanged];
    [_panel addSubview:_volume];
    [self sign:SignTurn frame:CGRectMake(232, 50, 46, 44) action:@selector(turnByHand)];

    _numbers = Label(CGRectZero, 11, NSTextAlignmentLeft);
    _numbers.numberOfLines = 0;
    _numbers.hidden = YES;
    [_controls addSubview:_numbers];

    _spinner = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleWhiteLarge];
    [_spinner startAnimating];
    [_controls addSubview:_spinner];
    _message = Label(CGRectZero, 14, NSTextAlignmentCenter);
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
    if ([self paged] && [touch locationInView:self.view].y >= TOP + _tall) return NO;
    if ((!_top.hidden && CGRectContainsPoint(_top.bounds, [touch locationInView:_top])) || (!_panel.hidden && CGRectContainsPoint(_panel.bounds, [touch locationInView:_panel]))) {
        _hideAt = _state == PLAYING ? Now() + 4 : 0;
        return NO;
    }
    return YES;
}

// Upright the film stands above and its page below it; a film that is itself upright gets the whole screen.
- (BOOL)paged { return self.view.bounds.size.height > self.view.bounds.size.width && _tall <= 240; }

- (void)showPage {
    const BOOL on = [self paged];
    if (on && !_page) {
        _page = [UINavigationController new];
        _page.navigationBarHidden = YES;
        _page.delegate = self;
        [self addChildViewController:_page];
        _frame = [UIView new];
        _frame.clipsToBounds = YES;
        [_frame addSubview:_page.view];
        [self.view addSubview:_frame];
        [_page didMoveToParentViewController:self];
    }
    if (on && !_details) {                          // of this film
        _details = [[HD2DetailScreen alloc] initWithVideo:_videos[(NSUInteger)_which] source:_source];
        _details.waits = _state != PLAYING;
        [_page setViewControllers:@[ _details ] animated:NO];
    }
    _frame.hidden = !on;
    if (!on) return;
    const CGFloat w = self.view.bounds.size.width, h = self.view.bounds.size.height - TOP - _tall;
    _frame.frame = CGRectMake(0, TOP + _tall, w, h);
    for (int i = 0; i < 2; i++) {
        _page.view.frame = CGRectMake(0, -_gap, w, h + _gap);
        [_page.view layoutIfNeeded];
        UIView *v = _page.navigationBarHidden ? _page.topViewController.view : _page.navigationBar;
        const CGFloat gap = v.superview ? [v.superview convertPoint:v.frame.origin toView:_page.view].y : 0;
        if (gap == _gap || gap < 0 || gap > 20) break;
        _gap = gap;
    }
}

// Only what is opened from the page has a bar, to come back.
- (void)navigationController:(UINavigationController *)n willShowViewController:(UIViewController *)v animated:(BOOL)animated {
    [n setNavigationBarHidden:v == n.viewControllers[0] animated:animated];
}

- (void)playVideos:(NSArray *)videos at:(NSInteger)which {
    if (_state != ENDED && _state != BROKEN && [((HD2Video *)videos[(NSUInteger)which]).ident isEqualToString:_name]) return;       // it is on already
    [self unloadFilm];                              // keeps the place of the old one
    _videos = [videos copy];
    _which = which;
    [self loadFilm];
}

- (void)viewWillLayoutSubviews {
    [super viewWillLayoutSubviews];
    const CGFloat w = self.view.bounds.size.width, h = self.view.bounds.size.height;
    CGRect t = _times.frame;
    t.size.width = w - 134;                         // a toolbar leaves the width of its views alone
    if (t.size.width != _times.frame.size.width) _times.frame = t;
    const BOOL upright = h > w, paged = [self paged];
    _panel.frame = CGRectMake((w - 290) / 2, paged ? TOP + _tall - 98 : h - 112, 290, 96);
    _spinner.center = CGPointMake(w / 2, paged ? TOP + 52 : h / 2);
    _numbers.frame = CGRectMake(8, 66, w - 16, upright ? 90 : 43);
    // between the numbers and the wheel, off the plate
    _message.hidden = paged && !_numbers.hidden;    // no room for both
    if (paged) _message.frame = CGRectMake(20, TOP + 2, w - 40, 34);
    else _message.frame = CGRectMake(20, h / 2 - (_numbers.hidden || upright ? 72 : 52), w - 40, _numbers.hidden || upright ? 52 : 34);
    [self showPage];
    [self turnedTo:Side(self.interfaceOrientation)];
    if (_top.hidden != (_panel.hidden && !paged)) [self showControls:!_panel.hidden];
}

- (void)willAnimateRotationToInterfaceOrientation:(UIInterfaceOrientation)to duration:(NSTimeInterval)time {
    [super willAnimateRotationToInterfaceOrientation:to duration:time];
    [self turnedTo:Side(to)];
}

// The new pictures come laid out for the panel again; until then the ones that are ready are turned by the layer.
- (void)turnedTo:(int)side {
    if (side != _side) {
        _side = side;
        if (_tube) tube_turn(_tube, side);
    }
    [self placeFilm];
}

- (void)didRotateFromInterfaceOrientation:(UIInterfaceOrientation)from {
    [super didRotateFromInterfaceOrientation:from];
    [self freshPicture];
}

- (void)freshPicture { if (_tube && _state == PAUSED && _shownSide != _side) [self go:_place]; }

// _film has the size of the picture as it is stored. iOS turns the view, the layer turns back: together nothing is turned, so it costs no more than upright.
- (void)placeFilm {
    static const CGAffineTransform back[3] = { { 0, 1, -1, 0, 0, 0 }, { 1, 0, 0, 1, 0, 0 }, { 0, -1, 1, 0, 0, 0 } };       // for a picture of side -1, 0, 1
    const CGSize s = _film.bounds.size, v = self.view.bounds.size;
    if (s.width <= 0) return;
    CGAffineTransform a = back[_shownSide + 1];
    if (_shownSide != _side) {                      // a picture from before the turn
        CGFloat pw = _shownSide ? s.height : s.width, ph = _shownSide ? s.width : s.height, k = MIN(v.width / pw, v.height / ph);
        a = CGAffineTransformScale(a, k, k);
    }
    const CGPoint middle = CGPointMake(v.width / 2, [self paged] ? TOP + _tall / 2 : v.height / 2);
    if (CGPointEqualToPoint(_film.position, middle) && CGAffineTransformEqualToTransform(_film.affineTransform, a)) return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _film.position = middle;
    _film.affineTransform = a;
    [CATransaction commit];
}

// The only open way to ask iOS for another side: go and come back with the wish. The film goes on; a turn of the phone counts again afterwards.
- (void)turnByHand {
    UIViewController *from = self.presentingViewController;
    if (_swapping || !from) return;
    _byHand = _side ? UIInterfaceOrientationPortrait : [UIDevice currentDevice].orientation == UIDeviceOrientationLandscapeRight ? UIInterfaceOrientationLandscapeLeft : UIInterfaceOrientationLandscapeRight;
    _swapping = YES;
    [from dismissViewControllerAnimated:NO completion:^{
        [from presentViewController:self animated:NO completion:^{
            self->_swapping = NO;
            self->_byHand = 0;
            [self freshPicture];
        }];
    }];
}

- (void)buttonFace {
    [_play setImage:Sign(_wanted && _state != ENDED ? SignPause : SignPlay) forState:UIControlStateNormal];
    _next.enabled = _which + 1 < (NSInteger)_videos.count;
}

- (void)showControls:(BOOL)on {
    _panel.hidden = !on;
    _top.hidden = !on && ![self paged];             // above the page they stay
    if (!_closed) [[UIApplication sharedApplication] setStatusBarHidden:_top.hidden withAnimation:UIStatusBarAnimationNone];
    _hideAt = on && _state == PLAYING ? Now() + 4 : 0;
}

- (void)tapped:(UITapGestureRecognizer *)tap { [self showControls:_panel.hidden]; }

- (void)numbers {
    _numbers.hidden = !_numbers.hidden;
    [self.view setNeedsLayout];
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (_link || _closed) return;
    [UIApplication sharedApplication].idleTimerDisabled = YES;
    NSNotificationCenter *n = [NSNotificationCenter defaultCenter];
    [n addObserver:self selector:@selector(pause) name:UIApplicationWillResignActiveNotification object:nil];
    HD2Ticker *ticker = [HD2Ticker new];
    ticker.player = self;
    _link = [CADisplayLink displayLinkWithTarget:ticker selector:@selector(tick:)];
    [_link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];

    SoundIsFilm(YES);                               // now already, so that the volume keys mean the film while it loads
    AudioSessionAddPropertyListener(kAudioSessionProperty_AudioRouteChange, RouteChanged, (__bridge void *)self);
    [_source filmIsPlaying:YES];
    [self loadFilm];
}

// Opens the film number _which.
- (void)loadFilm {
    int turn = ++_turn;
    HD2Video *v = _videos[(NSUInteger)_which];
    _name = v.ident;
    _state = OPENING;
    _waitsSince = Now();
    _readsSince = 0;
    _wanted = YES;
    _place = _resume = 0;
    _message.text = [self paged] ? nil : v.title;      // the page has it
    [self.view setNeedsLayout];                     // the page of this film
    [_spinner startAnimating];
    [self buttonFace];
    [self showControls:YES];
    [_source openVideo:v tell:^(NSString *what) {
        if (turn == self->_turn) self->_message.text = [self paged] ? what : [NSString stringWithFormat:@"%@\n%@", v.title, what];
    } done:^(HD2Stream *stream, NSString *why) {
        if (turn != self->_turn) return;
        self->_stream = stream;
        if (stream) [self read:stream turn:turn];
        else [self broken:why ?: @"?"];
    }];
}

- (void)read:(HD2Stream *)stream turn:(int)turn {
    double from = _resume ? _resume - 1 : [[[NSUserDefaults standardUserDefaults] dictionaryForKey:PlacesKey][_name] doubleValue];
    _resume = 0;
    tube_source p = [stream picture], s = [stream sound];
    double began = _readsSince = Now();
    int side = _side;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        const char *why = NULL;
        tube *t = tube_open(p, s, from, side, &why);
        dispatch_async(dispatch_get_main_queue(), ^{
            tube_stats s = { 0 };
            if (t) tube_look(t, &s);
            NSLog(@"HD2Tube: open %@ after %.1f s, from %.0f s, index in parts %d", t ? @"ok" : @(why ?: "?"), Now() - began, from, s.part);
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
    [_stream stop];                                 // it may still be opening: then it need not get to the end
    _stream = nil;
    _details = nil;
    _loaded.hidden = YES;
    _state = OPENING;
    if (t) dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{ tube_close(t); });
}

- (void)change:(NSInteger)to {
    [self unloadFilm];
    _which = to;
    [self loadFilm];
}

// The table of contents, read in parts, is not what it seemed: the same film once more from the same place, now as a whole (so this cannot come twice).
- (BOOL)oddIndex {
    tube_stats s;
    tube_look(_tube, &s);
    if (!s.odd || !s.part || _dragging) return NO;
    const double at = _place;
    const BOOL wanted = _wanted;
    tube_whole = 1;
    [self change:_which];
    _resume = at + 1;
    _wanted = wanted;                               // a film that stood still goes on standing
    [self buttonFace];
    return YES;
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
    tube_turn(_tube, _side);                        // it may have been turned meanwhile
    _slider.maximumValue = (float)MAX(1, tube_length(_tube));
    _message.text = nil;
    _shownBefore = 0;
    _logAt = 0;
    _state = FILLING;
    _waitsSince = Now();
    [HD2Store watched:_videos[(NSUInteger)_which]];
}

// No wheel turns for ever: this long for the server to make the film ready, for its table of contents, for a jump or a hole. The place is kept.
- (BOOL)tooLong {
    if (_state == BROKEN || _state == ENDED || !too_long(_state == OPENING, _waitsSince, _readsSince, Now(), [HD2OnlineSource limits])) return NO;
    NSLog(@"HD2Tube: %@ does not come, state %d, given up at %.0f s", _name, _state, _place);
    _turn++;                                        // a late answer does not count any more
    if (_tube) [self keepPlace:_place];
    [self soundOff];
    [_stream stop];
    [self broken:L(@"The video does not load. Tap play to try again.")];
    return YES;
}

- (void)broken:(NSString *)why {
    _state = BROKEN;
    _wanted = NO;
    _waitsSince = 0;
    [self buttonFace];                              // play: once more
    _numbers.hidden = YES;
    _details.waits = NO;
    [self.view setNeedsLayout];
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

// The sound of a film: the volume keys mean it (not the ringer), and the ringer switch does not silence it.
static void SoundIsFilm(BOOL on) {
    static BOOL known;
    if (!known) AudioSessionInitialize(NULL, NULL, NULL, NULL);
    known = YES;
    UInt32 film = kAudioSessionCategory_MediaPlayback;
    OSStatus e = on ? AudioSessionSetProperty(kAudioSessionProperty_AudioCategory, sizeof film, &film) : 0;
    OSStatus a = AudioSessionSetActive(on);
    if (e || a) NSLog(@"HD2Tube: sound session %d: %ld %ld", on, (long)e, (long)a);
}

// Headphones pulled out: the film stops, as everywhere in iOS, instead of going on aloud.
static void RouteChanged(void *player, AudioSessionPropertyID what, UInt32 size, const void *info) {
    NSNumber *why = info ? ((__bridge NSDictionary *)info)[@kAudioSession_AudioRouteChangeKey_Reason] : nil;
    if (why.intValue == kAudioSessionRouteChangeReason_OldDeviceUnavailable) [(__bridge HD2Player *)player pause];
}

// Begins at played = 0.
- (void)begin {
    [self soundOff];
    SoundIsFilm(YES);
    _played = 0;
    _silent = 0;
    _last = _stuckSince = Now();
    _stuckAt = -1;
    _state = PLAYING;
    [_spinner stopAnimating];
    [self showControls:!_panel.hidden];
    _details.waits = NO;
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
    CGRect r = CGRectMake(0, 0, p.width, p.height);
    if (!CGRectEqualToRect(_film.bounds, r)) _film.bounds = r;
    _shownSide = p.side;
    if (!p.side && _tall != p.height) { _tall = p.height; [self.view setNeedsLayout]; }
    [self placeFilm];
    _film.contents = (__bridge id)i;
    [CATransaction commit];
    CGImageRelease(i);
}

- (void)tick {
    if ([self tooLong] || !_tube || _state == BROKEN || [self oddIndex]) return;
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
        const net_state net = tube_ended(_tube) ? [_stream state] : (net_state){ 0 };
        if (net.broken && net.to < net.size) {      // not the end of the film: nothing comes any more. Its place is kept for the next time
            [self keepPlace:_place];
            [self soundOff];
            [self broken:L(@"The connection was lost.")];
            return;
        }
        if (tube_ended(_tube)) {
            _state = ENDED;
            _wanted = NO;
            [self soundOff];
            [self keepPlace:0];
            [self buttonFace];
            [self showControls:YES];
            tube_stats s;
            tube_look(_tube, &s);
            NSLog(@"HD2Tube: end of %@, %dx%d %@: decode %.1f ms, draw %.1f ms, shown %d, dropped %d, skipped %d, level %d", _name,
                  s.source_w, s.source_h, Decoder(&s), s.decode_ms, s.draw_ms, s.shown, s.late, s.skipped, s.level);
        }
    }
    double now = Now();
    if (_hideAt && now > _hideAt && !_dragging) [self showControls:NO];
    if (now > _labelAt) {
        _labelAt = now + 0.5;
        [self labels];
    }
}

// Who decodes: the phone's video decoder, FFmpeg, or FFmpeg after the other one failed, with its reason.
static NSString *Decoder(const tube_stats *s) { return s->dsp > 0 ? @"DSP" : s->dsp ? [NSString stringWithFormat:@"DSP failed %d", s->dsp_error] : @"FFmpeg"; }

- (void)labels {
    tube_stats s;
    tube_look(_tube, &s);
    BOOL waits = _state == FILLING || (_state == PLAYING && s.holding);
    if (!waits) _waitsSince = 0; else if (!_waitsSince) _waitsSince = Now();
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
        text = [NSString stringWithFormat:@"%dx%d %@  decode %.1f ms  draw %.1f ms  shown %d  dropped %d  skipped %d\nqueue %d  level %d  behind %.2f s  %@%@\nserver %.0f KB/s  film %.0f KB/s  loaded ahead %.0f s  stops %d  lost %d",
                s.source_w, s.source_h, Decoder(&s), s.decode_ms, s.draw_ms, s.shown, s.late, s.skipped, s.queue, s.level, s.behind,
                s.sound_error ? [NSString stringWithFormat:@"sound error %d", s.sound_error] : @"", _noQueue ? @" no sound device" : @"",
                net.rate / 1000, each / 1000, hand, s.stops, net.drops];
    if (!_numbers.hidden) _numbers.text = text;
    if (now > _logAt) {
        double t = now - (_logAt - 10);
        if (_logAt && _state == PLAYING) NSLog(@"HD2Tube: %@ at %.1f s, %.1f pictures/s", [text stringByReplacingOccurrencesOfString:@"\n" withString:@"  "], _place, (s.shown - _shownBefore) / t);
        if (s.source_w >= 640 && s.decoded > 600)   // Automatic takes the smaller size from the next film on when a quarter of the pictures had to be left out
            [[NSUserDefaults standardUserDefaults] setBool:(s.skipped + s.late) * 4 > s.decoded + s.skipped forKey:HD2TooMuchKey];
        _shownBefore = s.shown;
        _logAt = now + 10;
        if (_state == PLAYING) [self keepPlace:_place];
    }
}

#pragma mark - Buttons

- (void)playOrPause {
    if (_state == BROKEN) { [self change:_which]; return; }
    if (!_tube) return;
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
    if (_state == BROKEN) { [self change:_which]; _resume = to + 1; return; }       // nothing comes any more: open it again, there
    [self soundOff];
    _noQueue = NO;
    _played = 0;
    tube_seek(_tube, to);
    _place = tube_clock(_tube, 0);
    _state = FILLING;
    _waitsSince = Now();                            // every jump has its own time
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
    UIApplication *app = [UIApplication sharedApplication];
    if (!_again) _barBefore = app.statusBarStyle;
    _again = YES;
    [app setStatusBarStyle:UIStatusBarStyleBlackTranslucent animated:NO];
    [app setStatusBarHidden:_top.hidden withAnimation:UIStatusBarAnimationNone];
}

- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];
    if (_swapping || _closed) return;
    [[UIApplication sharedApplication] setStatusBarHidden:NO withAnimation:UIStatusBarAnimationNone];
    [[UIApplication sharedApplication] setStatusBarStyle:_barBefore animated:NO];
    _closed = YES;
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [UIApplication sharedApplication].idleTimerDisabled = NO;
    [_link invalidate];
    _link = nil;
    [self unloadFilm];
    AudioSessionRemovePropertyListenerWithUserData(kAudioSessionProperty_AudioRouteChange, RouteChanged, (__bridge void *)self);
    SoundIsFilm(NO);
    [_source filmIsPlaying:NO];
}

@end
