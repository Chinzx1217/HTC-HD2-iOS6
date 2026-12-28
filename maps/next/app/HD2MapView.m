#import "HD2MapView.h"
#import <QuartzCore/QuartzCore.h>

#pragma mark - Pictures

UIImage *Art(NSString *name, NSString *ours) {
    static NSMutableDictionary *had;
    if (!had) had = [NSMutableDictionary dictionary];
    id i = had[name];
    if (!i) {
        for (NSString *form in @[ @"/Applications/Maps.app/%@.png", @"/Applications/Maps.app/%@~iphone.png", @"/System/Library/Frameworks/MapKit.framework/%@.png" ])
            if ((i = [UIImage imageWithContentsOfFile:[NSString stringWithFormat:form, name]])) break;
        had[name] = i ?: (i = [NSNull null]);
    }
    return i != [NSNull null] ? i : ours ? [UIImage imageNamed:ours] : nil;
}

#pragma mark - Callout

// The black bubble over a pin
@interface HD2Callout : UIView
@property (strong, nonatomic) UIButton *more, *way;       // way: the car on the left, straight to the directions
@property (nonatomic) CGFloat tip;                      // where the point is, from the left
- (void)title:(NSString *)title subtitle:(NSString *)subtitle room:(CGFloat)room;
@end

@implementation HD2Callout {
    UILabel *_title, *_sub;
}

enum { BUBBLE = 47, POINT = 13 };

- (instancetype)initWithFrame:(CGRect)r {
    if ((self = [super initWithFrame:r])) {
        self.opaque = NO;
        self.contentMode = UIViewContentModeRedraw;
        _title = [UILabel new];
        _title.font = [UIFont boldSystemFontOfSize:17];
        _sub = [UILabel new];
        _sub.font = [UIFont systemFontOfSize:12];
        for (UILabel *l in @[ _title, _sub ]) {
            l.textColor = [UIColor whiteColor];
            l.backgroundColor = [UIColor clearColor];
            l.shadowColor = [UIColor colorWithWhite:0 alpha:0.6];
            l.shadowOffset = CGSizeMake(0, -1);
            [self addSubview:l];
        }
        _more = [UIButton buttonWithType:UIButtonTypeDetailDisclosure];
        [self addSubview:_more];
        _way = [UIButton buttonWithType:UIButtonTypeCustom];
        [_way setImage:Art(@"DirectionCar", @"By-car.png") forState:UIControlStateNormal];
        [_way setImage:Art(@"DirectionCarPressed", nil) forState:UIControlStateHighlighted];
        [self addSubview:_way];
    }
    return self;
}

- (void)title:(NSString *)title subtitle:(NSString *)subtitle room:(CGFloat)room {
    _title.text = title;
    _sub.text = subtitle;
    _sub.hidden = !subtitle.length;
    CGFloat w = MAX([title sizeWithFont:_title.font].width, subtitle.length ? [subtitle sizeWithFont:_sub.font].width : 0);
    w = ceilf(MIN(MAX(w, 60), room - 92));
    CGRect r = self.bounds;
    r.size = CGSizeMake(w + 92, BUBBLE + POINT);
    self.bounds = r;
    _title.frame = subtitle.length ? CGRectMake(45, 4, w, 21) : CGRectMake(45, 12, w, 21);
    _sub.frame = CGRectMake(45, 25, w, 15);
    _way.frame = CGRectMake(2, 2, 40, 42);
    _more.center = CGPointMake(w + 69, 23);
    [self setNeedsDisplay];
}

- (void)setTip:(CGFloat)x { if (x != _tip) { _tip = x; [self setNeedsDisplay]; } }

- (void)drawRect:(CGRect)r {
    CGContextRef c = UIGraphicsGetCurrentContext();
    CGFloat w = self.bounds.size.width, h = BUBBLE, x = MIN(MAX(_tip, 24), w - 24), a = 8;
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 1 + a, 1);
    CGPathAddArcToPoint(p, NULL, w - 1, 1, w - 1, h - 3, a);
    CGPathAddArcToPoint(p, NULL, w - 1, h - 3, x, h - 3, a);
    CGPathAddLineToPoint(p, NULL, x + POINT, h - 3);
    CGPathAddLineToPoint(p, NULL, x, h - 3 + POINT);
    CGPathAddLineToPoint(p, NULL, x - POINT, h - 3);
    CGPathAddArcToPoint(p, NULL, 1, h - 3, 1, 1, a);
    CGPathAddArcToPoint(p, NULL, 1, 1, w - 1, 1, a);
    CGPathCloseSubpath(p);
    CGContextSaveGState(c);
    CGContextSetShadowWithColor(c, CGSizeMake(0, 2), 3, [UIColor colorWithWhite:0 alpha:0.5].CGColor);
    CGContextAddPath(c, p);
    CGContextSetRGBFillColor(c, 0.06, 0.07, 0.10, 0.88);
    CGContextFillPath(c);
    CGContextRestoreGState(c);
    CGContextSaveGState(c);
    CGContextAddPath(c, p);
    CGContextClip(c);
    CGFloat shine[] = { 1, 1, 1, 0.38, 1, 1, 1, 0.13 }, ends[] = { 0, 1 };
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, shine, ends, 2);
    CGContextClipToRect(c, CGRectMake(0, 0, w, h / 2));
    CGContextDrawLinearGradient(c, g, CGPointMake(0, 1), CGPointMake(0, h / 2), 0);
    CGGradientRelease(g);
    CGColorSpaceRelease(rgb);
    CGContextRestoreGState(c);
    CGContextAddPath(c, p);
    CGContextSetRGBStrokeColor(c, 0, 0, 0, 0.75);
    CGContextStrokePath(c);
    CGPathRelease(p);
}

@end

#pragma mark - One zoom level

@interface HD2Level : NSObject {
@public
    int z, ox, oy;                                      // the tile whose corner is the layer's own 0, 0
    CALayer *box;
    NSMutableDictionary *tiles;                         // @(tile_key(z, x - ox + 4096, y)) -> CALayer: x counted without going round
    NSMutableDictionary *waiting;                       // the real key of a tile without a picture -> its layers
}
@end
@implementation HD2Level
@end

#pragma mark - Map

@interface HD2MapView () <UIGestureRecognizerDelegate>
@end

@implementation HD2MapView {
    view _look;
    HD2Level *_now, *_old;
    CALayer *_ground, *_line;
    view _drawn;                                        // the look the way was drawn for
    UIImage *_grid;
    NSMutableArray *_pins;                              // UIImageView, as _places
    UIImageView *_dot, *_circle;
    degrees _position;
    double _metres;
    BOOL _known;
    HD2Callout *_callout;
    CADisplayLink *_clock;
    double _before;
    CGPoint _speed;                                     // points per second, while it rolls on
    view _start, _goal;                                 // while it flies
    double _began, _lasts;
    BOOL _held;                                         // two fingers are on it
    spot _under;                                        // the place between them
    double _startZoom;
    CGPoint _slides;
    BOOL _slid;
}

enum { PIN_X = 8, PIN_Y = 35, PIN_W = 32, PIN_H = 39 };

- (instancetype)initWithFrame:(CGRect)r {
    if ((self = [super initWithFrame:r])) {
        self.clipsToBounds = YES;
        self.backgroundColor = [UIColor colorWithRed:0.93 green:0.92 blue:0.89 alpha:1];
        self.multipleTouchEnabled = YES;
        _look.c.x = _look.c.y = 0.5;
        _look.zoom = ZOOM_MIN;
        _ground = [CALayer layer];
        _line = [CALayer layer];
        [self.layer addSublayer:_ground];
        [self.layer addSublayer:_line];
        _line.hidden = YES;
        _line.anchorPoint = CGPointZero;
        _pins = [NSMutableArray array];
        _circle = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Accuracy.png"]];
        _dot = [[UIImageView alloc] initWithImage:Art(@"TrackingDot", @"Dot.png")];
        _circle.hidden = _dot.hidden = YES;
        [self addSubview:_circle];
        [self addSubview:_dot];
        _callout = [[HD2Callout alloc] initWithFrame:CGRectMake(0, 0, 200, 60)];
        _callout.hidden = YES;
        [_callout.more addTarget:self action:@selector(more) forControlEvents:UIControlEventTouchUpInside];
        [_callout.way addTarget:self action:@selector(wayTo) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:_callout];

        UIPanGestureRecognizer *pan = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(pan:)];
        pan.maximumNumberOfTouches = 1;
        UIPinchGestureRecognizer *pinch = [[UIPinchGestureRecognizer alloc] initWithTarget:self action:@selector(pinch:)];
        UITapGestureRecognizer *twice = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tappedTwice:)];
        twice.numberOfTapsRequired = 2;
        UITapGestureRecognizer *two = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tappedWithTwo:)];
        two.numberOfTouchesRequired = 2;
        UITapGestureRecognizer *once = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapped:)];
        [once requireGestureRecognizerToFail:twice];
        UILongPressGestureRecognizer *hold = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(held:)];
        // tap, then touch again and slide: zooms with one finger
        UILongPressGestureRecognizer *slide = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(slid:)];
        slide.numberOfTapsRequired = 1;
        slide.minimumPressDuration = 0.15;
        for (UIGestureRecognizer *g in @[ pan, pinch, twice, two, once, hold, slide ]) { g.delegate = self; [self addGestureRecognizer:g]; }
    }
    return self;
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldReceiveTouch:(UITouch *)t { return _callout.hidden || ![t.view isDescendantOfView:_callout]; }

- (view)look { return _look; }

- (void)layoutSubviews {
    [super layoutSubviews];
    CGSize s = self.bounds.size;
    if (_look.w == s.width && _look.h == s.height) return;
    _look.w = s.width;
    _look.h = s.height;
    view_tidy(&_look);
    [self show];
    [self rest];
}

#pragma mark Showing

static UIImage *Grid(void) {
    UIImage *own = Art(@"LoadingTile", nil);
    if (own && own.size.width == TILE) return own;
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(TILE, TILE), YES, 1);
    [[UIColor colorWithRed:0.93 green:0.92 blue:0.89 alpha:1] setFill];
    UIRectFill(CGRectMake(0, 0, TILE, TILE));
    [[UIColor colorWithRed:0.86 green:0.85 blue:0.81 alpha:1] setFill];
    for (int i = 0; i < TILE; i += 32) { UIRectFill(CGRectMake(i, 0, 1, TILE)); UIRectFill(CGRectMake(0, i, TILE, 1)); }
    UIImage *g = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return g;
}

- (HD2Level *)levelAt:(int)z {
    HD2Level *l = [HD2Level new];
    double n = pow(2, z);
    l->z = z;
    l->ox = (int)floor(_look.c.x * n);
    l->oy = (int)floor(_look.c.y * n);
    l->tiles = [NSMutableDictionary dictionary];
    l->waiting = [NSMutableDictionary dictionary];
    l->box = [CALayer layer];
    l->box.anchorPoint = CGPointZero;
    [_ground addSublayer:l->box];
    return l;
}

- (void)put:(CALayer *)box x:(double)x y:(double)y scale:(double)s {
    if (fabs(s - 1) < 1e-6) { x = round(x); y = round(y); s = 1; }
    box.position = CGPointMake((CGFloat)x, (CGFloat)y);
    box.transform = CATransform3DMakeScale((CGFloat)s, (CGFloat)s, 1);
}

- (BOOL)place:(HD2Level *)l {                           // NO: the world has turned too far under it
    double n = pow(2, l->z), size = world_size(_look.zoom), dx = l->ox / n - _look.c.x;
    if (fabs(dx) * n > 500 || (l->z > 2 && fabs(dx) > 0.6)) return NO;
    [self put:l->box x:_look.w / 2 + dx * size y:_look.h / 2 + (l->oy / n - _look.c.y) * size scale:pow(2, _look.zoom - l->z)];
    return YES;
}

- (void)drop:(HD2Level *)l { [l->box removeFromSuperlayer]; }

- (void)show {
    if (_look.w <= 0) return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    if (_now && ![self place:_now]) { [self drop:_now]; _now = nil; }
    if (_old && ![self place:_old]) { [self drop:_old]; _old = nil; }
    // while it moves, the pictures of the level before are stretched up to twice; at rest the best level counts
    BOOL moves = _held || _lasts > 0;
    if (!_now || (moves ? fabs(_look.zoom - _now->z) > 1.05 : _now->z != level_of(_look.zoom))) {
        BOOL some = _now && _now->tiles.count > _now->waiting.count;
        if (_now && (some || !_old)) { if (_old) [self drop:_old]; _old = _now; }
        else if (_now) [self drop:_now];
        _now = [self levelAt:level_of(_look.zoom)];
        [self place:_now];
    }
    [self fill];
    [self placeMarks];
    if (_route && !_line.hidden) {
        double k = pow(2, _look.zoom - _drawn.zoom), x, y;
        view_point(&_look, _drawn.c, &x, &y);
        [self put:_line x:x - _drawn.w / 2 * k y:y - _drawn.h / 2 * k scale:k];
        if (!moves && (fabs(x - _look.w / 2) > 100 || fabs(y - _look.h / 2) > 100)) [self drawRoute];
    }
    [CATransaction commit];
}

- (void)fill {
    HD2Level *l = _now;
    cover c = view_cover(&_look, l->z, 0);
    if ((c.x1 - c.x0 + 1) * (c.y1 - c.y0 + 1) > 60) return;
    NSMutableDictionary *gone = [l->tiles mutableCopy];
    BOOL asks = NO;
    for (int y = c.y0; y <= c.y1; y++) for (int x = c.x0; x <= c.x1; x++) {
        NSNumber *k = @(tile_key(l->z, x - l->ox + 4096, y));
        [gone removeObjectForKey:k];
        if (l->tiles[k]) continue;
        uint64_t real = tile_key(l->z, tile_wrap(x, l->z), y);
        CALayer *t = [CALayer layer];
        t.frame = CGRectMake((x - l->ox) * TILE, (y - l->oy) * TILE, TILE, TILE);
        t.edgeAntialiasingMask = 0;
        t.opaque = YES;
        UIImage *i = [_tiles inHand:real];
        if (i) t.contents = (__bridge id)i.CGImage;
        else {
            if (!_old) t.contents = (__bridge id)(_grid ?: (_grid = Grid())).CGImage;
            else t.opaque = NO;
            NSMutableArray *w = l->waiting[@(real)] ?: [NSMutableArray array];
            [w addObject:t];
            l->waiting[@(real)] = w;
        }
        l->tiles[k] = t;
        [l->box addSublayer:t];
        asks = YES;
    }
    // one tile around the screen may stay, it is there already
    for (NSNumber *k in gone) {
        int z, x, y;
        tile_of_key(k.unsignedLongLongValue, &z, &x, &y);
        int far = x + l->ox - 4096;
        if (far >= c.x0 - 1 && far <= c.x1 + 1 && y >= c.y0 - 1 && y <= c.y1 + 1) continue;
        CALayer *t = l->tiles[k];
        [t removeFromSuperlayer];
        [l->tiles removeObjectForKey:k];
        NSNumber *real = @(tile_key(z, tile_wrap(far, z), y));
        NSMutableArray *w = l->waiting[real];
        [w removeObject:t];
        if (w && !w.count) [l->waiting removeObjectForKey:real];
        asks = YES;
    }
    if (!asks) return;
    NSMutableArray *want = [NSMutableArray array];
    double n = pow(2, l->z), mx = _look.c.x * n - 0.5, my = _look.c.y * n - 0.5;
    for (int y = c.y0; y <= c.y1; y++) for (int x = c.x0; x <= c.x1; x++) {
        NSNumber *k = @(tile_key(l->z, tile_wrap(x, l->z), y));
        [want addObject:@[ @((x - mx) * (x - mx) + (y - my) * (y - my)), k ]];
    }
    [want sortUsingComparator:^NSComparisonResult(NSArray *a, NSArray *b) { return [a[0] compare:b[0]]; }];
    NSMutableArray *keys = [NSMutableArray array];
    for (NSArray *a in want) if (![keys containsObject:a[1]]) [keys addObject:a[1]];
    [_tiles want:keys];
    [self clearOld];
}

- (void)clearOld {
    if (_old && !_now->waiting.count) { [self drop:_old]; _old = nil; }
}

- (void)tile:(uint64_t)key came:(UIImage *)image {
    int z, x, y;
    tile_of_key(key, &z, &x, &y);
    if (!_now || _now->z != z) return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    NSArray *w = _now->waiting[@(key)];
    if (w) {
        for (CALayer *t in w) { t.contents = (__bridge id)image.CGImage; t.opaque = YES; }
        [_now->waiting removeObjectForKey:@(key)];
        [self clearOld];
    } else for (NSNumber *k in _now->tiles) {           // a newer picture for one that was shown from the store
        int kz, kx, ky;
        tile_of_key(k.unsignedLongLongValue, &kz, &kx, &ky);
        if (ky == y && tile_wrap(kx + _now->ox - 4096, z) == x) ((CALayer *)_now->tiles[k]).contents = (__bridge id)image.CGImage;
    }
    [CATransaction commit];
}

- (void)tilesStatus:(int)status { [self.user map:self trouble:status]; }

#pragma mark The way

- (void)drawRoute {
    if (!_route) return;
    enum { EDGE = 128 };
    _drawn = _look;
    _drawn.w = _look.w + 2 * EDGE;
    _drawn.h = _look.h + 2 * EDGE;
    CGSize s = CGSizeMake((CGFloat)_drawn.w, (CGFloat)_drawn.h);
    UIGraphicsBeginImageContextWithOptions(s, NO, 1);
    CGContextRef c = UIGraphicsGetCurrentContext();
    const spot *p = _route.points;
    double lx = -1e9, ly = -1e9;
    BOOL pen = NO, out = YES;
    for (int i = 0, n = _route.count; i < n; i++) {
        double x, y;
        view_point(&_drawn, p[i], &x, &y);
        if (i != n - 1 && fabs(x - lx) < 2 && fabs(y - ly) < 2) continue;
        // a piece that lies wholly on one side of the picture is not drawn; one that comes round the world neither
        BOOL far = i && ((x < -20 && lx < -20) || (y < -20 && ly < -20) || (x > s.width + 20 && lx > s.width + 20) || (y > s.height + 20 && ly > s.height + 20) || fabs(x - lx) > world_size(_drawn.zoom) / 2);
        if (i && !far) {
            if (!pen) CGContextMoveToPoint(c, (CGFloat)lx, (CGFloat)ly);
            CGContextAddLineToPoint(c, (CGFloat)x, (CGFloat)y);
            pen = YES;
            out = NO;
        } else pen = NO;
        lx = x;
        ly = y;
    }
    if (!out) {
        CGPathRef path = CGContextCopyPath(c);
        CGContextSetLineCap(c, kCGLineCapRound);
        CGContextSetLineJoin(c, kCGLineJoinRound);
        CGContextSetRGBStrokeColor(c, 0.05, 0.25, 0.75, 0.85);
        CGContextSetLineWidth(c, 8);
        CGContextStrokePath(c);
        CGContextAddPath(c, path);
        CGContextSetRGBStrokeColor(c, 0.25, 0.55, 1, 0.95);
        CGContextSetLineWidth(c, 5);
        CGContextStrokePath(c);
        CGPathRelease(path);
    }
    UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _line.hidden = NO;
    _line.bounds = CGRectMake(0, 0, s.width, s.height);
    _line.contents = (__bridge id)i.CGImage;
    [self put:_line x:-EDGE y:-EDGE scale:1];
    [CATransaction commit];
}

- (void)setRoute:(HD2Route *)route {
    _route = route;
    if (route) { [self drawRoute]; return; }
    _line.hidden = YES;
    _line.contents = nil;
}

#pragma mark Pins, the position, the callout

- (CGPoint)pointOf:(degrees)d {
    double x, y;
    view_point(&_look, spot_of(d), &x, &y);
    return CGPointMake((CGFloat)MAX(-9000, MIN(9000, x)), (CGFloat)MAX(-9000, MIN(9000, y)));
}

static CGPoint Whole(CGPoint p) { return CGPointMake(roundf(p.x), roundf(p.y)); }

- (void)placeMarks {
    for (NSUInteger i = 0; i < _pins.count; i++) {
        CGPoint p = Whole([self pointOf:((HD2Place *)_places[i]).at]);
        ((UIView *)_pins[i]).center = CGPointMake(p.x - PIN_X + PIN_W / 2, p.y - PIN_Y + PIN_H / 2 + 0.5f);
    }
    if (_known) {
        CGPoint p = [self pointOf:_position];
        double r = _metres / metres_per_point(_position.lat, _look.zoom);
        _dot.hidden = NO;
        _dot.center = p;
        _circle.hidden = r < 14 || r > 1500;
        if (!_circle.hidden) { _circle.bounds = CGRectMake(0, 0, (CGFloat)(2 * r), (CGFloat)(2 * r)); _circle.center = p; }
    }
    if (_chosen) {
        CGPoint p = Whole([self pointOf:_chosen.at]);
        CGFloat w = _callout.bounds.size.width, h = _callout.bounds.size.height, left = roundf(p.x - w / 2);
        // inside of the screen as long as the point can still reach the pin
        left = MIN(MAX(left, 4), _look.w - 4 - w);
        left = MIN(MAX(left, p.x - w + 26), p.x - 26);
        _callout.center = CGPointMake(left + w / 2, p.y - PIN_Y - h / 2 + 6);
        _callout.tip = p.x - left;
    }
}

- (void)setPlaces:(NSArray *)places {
    NSArray *was = _places;
    NSMutableArray *pins = [NSMutableArray array];
    int n = 0;
    for (HD2Place *p in places) {
        NSUInteger at = was ? [was indexOfObjectIdenticalTo:p] : NSNotFound;
        if (at != NSNotFound) { [pins addObject:_pins[at]]; continue; }
        UIImageView *v = [[UIImageView alloc] initWithImage:p.dropped ? Art(@"PinPurple", @"Pin-purple.png") : p.green ? Art(@"PinGreen", @"Pin-green.png") : Art(@"Pin", @"Pin-red.png")];
        [self insertSubview:v belowSubview:_callout];
        [pins addObject:v];
        CGPoint q = [self pointOf:p.at];
        if (q.y > 0 && q.y < _look.h && q.x > 0 && q.x < _look.w) {
            v.transform = CGAffineTransformMakeTranslation(0, -q.y - 20);
            [UIView animateWithDuration:0.3 delay:0.04 * n++ options:UIViewAnimationOptionCurveEaseIn | UIViewAnimationOptionAllowUserInteraction animations:^{ v.transform = CGAffineTransformIdentity; } completion:nil];
        }
    }
    for (UIView *v in _pins) if (![pins containsObject:v]) [v removeFromSuperview];
    _pins = pins;
    _places = [places copy];
    if (_chosen && [_places indexOfObjectIdenticalTo:_chosen] == NSNotFound) self.chosen = nil;
    [self placeMarks];
}

- (void)renamed:(HD2Place *)place { if (place == _chosen) { [_callout title:place.title subtitle:place.subtitle room:_look.w - 8]; [self placeMarks]; } }

- (void)setChosen:(HD2Place *)place {
    BOOL new = place && place != _chosen;
    _chosen = place;
    _callout.hidden = !place;
    if (!place) return;
    [_callout title:place.title subtitle:place.subtitle room:_look.w - 8];
    CGPoint p = [self pointOf:place.at];
    // a pin at the edge comes far enough into the picture for the whole callout
    double dx = p.x < 40 ? 40 - p.x : p.x > _look.w - 40 ? _look.w - 40 - p.x : 0, dy = p.y < 112 ? 112 - p.y : p.y > _look.h - 8 ? _look.h - 8 - p.y : 0;
    if (dx || dy) {
        view v = _look;
        view_hold(&v, spot_of(place.at), p.x + dx, p.y + dy);
        [self flyTo:v seconds:0.3];
    }
    [self placeMarks];
    if (!new) return;
    _callout.transform = CGAffineTransformMakeScale(0.6f, 0.6f);
    _callout.alpha = 0;
    [UIView animateWithDuration:0.15 delay:0 options:UIViewAnimationOptionAllowUserInteraction animations:^{ self->_callout.transform = CGAffineTransformMakeScale(1.08f, 1.08f); self->_callout.alpha = 1; }
                     completion:^(BOOL ok) { [UIView animateWithDuration:0.1 delay:0 options:UIViewAnimationOptionAllowUserInteraction animations:^{ self->_callout.transform = CGAffineTransformIdentity; } completion:nil]; }];
}

- (void)wayTo { if (_chosen) [self.user map:self wantsWayTo:_chosen]; }
- (void)more { if (_chosen) [self.user map:self wantsMoreOf:_chosen]; }

- (void)showPosition:(degrees)at metres:(double)metres {
    _position = at;
    _metres = metres;
    _known = YES;
    [self placeMarks];
}

- (void)hidePosition { _known = NO; _dot.hidden = _circle.hidden = YES; }

#pragma mark Moving by itself

- (void)run {
    if (_clock) return;
    _clock = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
    [_clock addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    _before = CACurrentMediaTime();
}

- (void)halt {
    [_clock invalidate];
    _clock = nil;
    _speed = CGPointZero;
    _lasts = 0;
}

- (void)rest {                                          // it stands still: the best level, the way drawn sharp
    [self halt];
    [self show];
    if (_route) [self drawRoute];
    [self.user mapRests:self];
}

- (void)tick {
    double now = CACurrentMediaTime(), dt = MIN(0.1, now - _before);
    _before = now;
    if (_lasts > 0) {
        double t = (now - _began) / _lasts;
        if (t >= 1) { _look.c = _goal.c; _look.zoom = _goal.zoom; [self rest]; return; }
        double e = t * t * (3 - 2 * t), dx = _goal.c.x - _start.c.x, k = e;
        dx -= floor(dx + 0.5);
        double dz = _goal.zoom - _start.zoom;
        if (fabs(dz) > 0.01) k = (1 - pow(2, -dz * e)) / (1 - pow(2, -dz));      // so that one point on the screen stands still while it zooms
        _look.zoom = _start.zoom + dz * e;
        _look.c.x = _start.c.x + dx * k;
        _look.c.y = _start.c.y + (_goal.c.y - _start.c.y) * k;
        view_tidy(&_look);
        [self show];
        return;
    }
    double size = world_size(_look.zoom), slow = pow(0.998, dt * 1000);
    _look.c.x -= _speed.x * dt / size;
    _look.c.y -= _speed.y * dt / size;
    view_tidy(&_look);
    _speed.x = (CGFloat)(_speed.x * slow);
    _speed.y = (CGFloat)(_speed.y * slow);
    if (hypot(_speed.x, _speed.y) < 12) [self rest]; else [self show];
}

- (void)flyTo:(view)v seconds:(double)s {
    [self halt];
    v.w = _look.w;
    v.h = _look.h;
    view_tidy(&v);
    double dx = v.c.x - _look.c.x, dy = v.c.y - _look.c.y, size = world_size(MIN(v.zoom, _look.zoom));
    dx -= floor(dx + 0.5);
    if (hypot(dx, dy) * size > 1500 || fabs(v.zoom - _look.zoom) > 6 || _look.w <= 0) {       // too far to fly: all the tiles on the way would be loaded for nothing
        _look = v;
        [self rest];
        return;
    }
    _start = _look;
    _goal = v;
    _began = CACurrentMediaTime();
    _lasts = s;
    [self run];
}

- (void)goTo:(degrees)at zoom:(double)zoom animated:(BOOL)animated {
    view v = _look;
    v.c = spot_of(at);
    v.zoom = zoom;
    view_tidy(&v);
    if (animated) { [self flyTo:v seconds:0.45]; return; }
    _look = v;
    [self rest];
}

- (void)showSpotLow:(spot)lo high:(spot)hi border:(double)b most:(double)most animated:(BOOL)animated {
    view v = _look;
    view_fit(&v, lo, hi, b, most);
    v.zoom = MAX(ZOOM_MIN, floor(v.zoom));              // whole levels are the sharp ones
    if (animated) [self flyTo:v seconds:0.45]; else { _look = v; [self rest]; }
}

- (void)showLow:(degrees)low high:(degrees)high most:(double)most animated:(BOOL)animated {
    spot a = spot_of(low), b = spot_of(high), lo = { a.x, b.y }, hi = { b.x, a.y };
    [self showSpotLow:lo high:hi border:44 most:most animated:animated];
}

- (void)showRouteAnimated:(BOOL)animated { if (_route) [self showSpotLow:_route.low high:_route.high border:46 most:17 animated:animated]; }

#pragma mark Fingers

- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event {       // a finger stops what rolls
    if (_clock && !_held) { BOOL rolled = _lasts == 0; [self halt]; if (rolled) [self.user mapGrabbed:self]; }
}

- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event { if (!_clock && !_held) [self show]; }

- (void)pan:(UIPanGestureRecognizer *)g {
    if (_held) return;
    CGPoint d = [g translationInView:self];
    [g setTranslation:CGPointZero inView:self];
    if (g.state == UIGestureRecognizerStateBegan) { [self halt]; [self.user mapGrabbed:self]; }
    double size = world_size(_look.zoom);
    _look.c.x -= d.x / size;
    _look.c.y -= d.y / size;
    view_tidy(&_look);
    [self show];
    if (g.state == UIGestureRecognizerStateEnded || g.state == UIGestureRecognizerStateCancelled) {
        CGPoint v = [g velocityInView:self];
        double s = hypot(v.x, v.y);
        if (g.state == UIGestureRecognizerStateCancelled || s < 60) { [self rest]; return; }
        double k = MIN(1, 4000 / s);
        _speed = CGPointMake((CGFloat)(v.x * k), (CGFloat)(v.y * k));
        [self run];
    }
}

- (void)pinch:(UIPinchGestureRecognizer *)g {
    if (g.state == UIGestureRecognizerStateBegan) {
        [self halt];
        CGPoint p = [g locationInView:self];
        _held = YES;
        _under = view_spot(&_look, p.x, p.y);
        _startZoom = _look.zoom;
        [self.user mapGrabbed:self];
    }
    if (g.state == UIGestureRecognizerStateBegan || g.state == UIGestureRecognizerStateChanged) {
        if (g.numberOfTouches < 2) return;              // the point between the fingers jumps when one is lifted
        CGPoint p = [g locationInView:self];
        _look.zoom = _startZoom + log2(MAX(0.01, g.scale));
        view_tidy(&_look);
        view_hold(&_look, _under, p.x, p.y);
        [self show];
        return;
    }
    if (!_held) return;
    _held = NO;
    [self rest];
}

- (void)slid:(UILongPressGestureRecognizer *)g {
    CGPoint p = [g locationInView:self];
    if (g.state == UIGestureRecognizerStateBegan) {
        if (_held) return;
        [self halt];
        _held = YES;
        _slides = p;
        _slid = NO;
        _under = view_spot(&_look, p.x, p.y);
        _startZoom = _look.zoom;
        [self.user mapGrabbed:self];
    } else if (g.state == UIGestureRecognizerStateChanged && _held) {
        if (fabsf(p.y - _slides.y) > 6) _slid = YES;
        if (!_slid) return;
        _look.zoom = _startZoom + (p.y - _slides.y) / 90;
        view_tidy(&_look);
        view_hold(&_look, _under, _slides.x, _slides.y);
        [self show];
    } else if (_held) {
        _held = NO;
        if (_slid || g.state != UIGestureRecognizerStateEnded) [self rest]; else [self zoomBy:1 at:_slides];     // it was a slow double tap
    }
}

- (void)zoomIn { [self zoomBy:1 at:CGPointMake((CGFloat)_look.w / 2, (CGFloat)_look.h / 2)]; }
- (void)zoomOut { [self zoomBy:-1 at:CGPointMake((CGFloat)_look.w / 2, (CGFloat)_look.h / 2)]; }

- (void)zoomBy:(double)d at:(CGPoint)p {
    view v = _lasts > 0 ? _goal : _look;
    spot s = view_spot(&v, p.x, p.y);
    v.zoom = round(v.zoom + d);
    view_tidy(&v);
    view_hold(&v, s, p.x, p.y);
    [self flyTo:v seconds:0.3];
}

- (void)tappedTwice:(UITapGestureRecognizer *)g { [self zoomBy:1 at:[g locationInView:self]]; }
- (void)tappedWithTwo:(UITapGestureRecognizer *)g { [self zoomBy:-1 at:CGPointMake((CGFloat)_look.w / 2, (CGFloat)_look.h / 2)]; }

- (void)tapped:(UITapGestureRecognizer *)g {
    CGPoint p = [g locationInView:self];
    HD2Place *hit = nil;
    CGFloat best = 30;
    for (HD2Place *q in _places) {                      // the head of the pin counts, and the finger is wide
        CGPoint t = [self pointOf:q.at];
        CGFloat d = hypotf(t.x - p.x, t.y - 18 - p.y);
        if (d < best) { best = d; hit = q; }
    }
    self.chosen = hit == _chosen ? nil : hit;
}

- (void)held:(UILongPressGestureRecognizer *)g {
    if (g.state != UIGestureRecognizerStateBegan || _held) return;
    CGPoint p = [g locationInView:self];
    spot s = view_spot(&_look, p.x, p.y);
    if (s.y >= 0 && s.y <= 1) [self.user map:self heldAt:degrees_of(s)];
}

@end
