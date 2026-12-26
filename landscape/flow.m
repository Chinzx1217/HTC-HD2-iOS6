/* Part of music.m (build.py puts it in front of "Now Playing"): albums, the track list, and Cover Flow when the phone lies on its side.
 *
 * The screen has 320 x 480 points on 480 x 800 square pixels: a point is 1.5 pixels wide and 1.667 high. Portrait: a picture that is to look square
 * is drawn 0.9 as high as wide. Cover Flow draws on a canvas of 533 x 320 units of 1.5 x 1.5 pixels, turned by one fixed transform, so everything on
 * it has its right shape and nothing is computed for that while it moves. */
#define GLASS 0.9f

/* ---- albums ---- */
@interface Album : NSObject {
@public
	NSString *_name, *_artist;
	NSMutableArray *_tracks;                /* NSNumber, places in songs */
}
@end
@implementation Album
- (void)dealloc { [_name release]; [_artist release]; [_tracks release]; [super dealloc]; }
- (NSComparisonResult)order:(Album *)other {
	NSComparisonResult r = [(_artist ? _artist : @"") localizedCaseInsensitiveCompare:other->_artist ? other->_artist : @""];
	return r ? r : [_name localizedCaseInsensitiveCompare:other->_name];
}
@end
static NSInteger TrackOrder(id a, id b, void *none) {
	(void)none;
	Song *x = [songs objectAtIndex:[a intValue]], *y = [songs objectAtIndex:[b intValue]];
	if (x->_track != y->_track) return x->_track < y->_track ? NSOrderedAscending : NSOrderedDescending;
	return [(NSNumber *)a compare:b];
}
/* A song without an album name is an album of its own. */
static NSArray *Albums(void) {
	static NSMutableArray *all;
	if (all) return all;
	all = [[NSMutableArray alloc] init];
	NSMutableDictionary *known = [NSMutableDictionary dictionary];
	for (int i = 0; i < (int)[songs count]; i++) {
		Song *s = [songs objectAtIndex:i];
		Album *a = [s->_album length] ? [known objectForKey:[s->_album lowercaseString]] : nil;
		if (!a) {
			a = [[[Album alloc] init] autorelease];
			a->_name = [([s->_album length] ? s->_album : s->_title) copy];
			a->_artist = [s->_artist copy];
			a->_tracks = [[NSMutableArray alloc] init];
			[all addObject:a];
			if ([s->_album length]) [known setObject:a forKey:[s->_album lowercaseString]];
		}
		[a->_tracks addObject:[NSNumber numberWithInt:i]];
	}
	for (Album *a in all) [a->_tracks sortUsingFunction:TrackOrder context:NULL];
	[all sortUsingSelector:@selector(order:)];
	return all;
}
static int AlbumOf(int song) {
	NSArray *all = Albums();
	for (int i = 0; i < (int)[all count]; i++)
		if ([((Album *)[all objectAtIndex:i])->_tracks containsObject:[NSNumber numberWithInt:song]]) return i;
	return 0;
}
/* The cover made small while it is decoded: a 1400 x 1400 JPEG never stands in the memory at its full size. */
static UIImage *SmallCover(NSString *path, int side) {
	NSData *data = CoverData(path);
	if (!data) return nil;
	CGImageSourceRef source = CGImageSourceCreateWithData((CFDataRef)data, NULL);
	if (!source) return nil;
	NSDictionary *how = [NSDictionary dictionaryWithObjectsAndKeys:(id)kCFBooleanTrue, kCGImageSourceCreateThumbnailFromImageAlways,
	                     [NSNumber numberWithInt:side], kCGImageSourceThumbnailMaxPixelSize, nil];
	CGImageRef small = CGImageSourceCreateThumbnailAtIndex(source, 0, (CFDictionaryRef)how);
	CFRelease(source);
	if (!small) return nil;
	UIImage *image = [UIImage imageWithCGImage:small];
	CGImageRelease(small);
	return image;
}

/* ---- the track list of one album ---- */
@interface Tracks : UITableView <UITableViewDataSource, UITableViewDelegate> { Album *_album; }
- (void)setAlbum:(Album *)album;
@end
@implementation Tracks
- (id)initWithFrame:(CGRect)frame {
	if ((self = [super initWithFrame:frame style:UITableViewStylePlain])) {
		self.rowHeight = 40;
		self.dataSource = self;
		self.delegate = self;
		[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(reloadData) name:PlayerChanged object:nil];
	}
	return self;
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; [_album release]; [super dealloc]; }
- (void)setAlbum:(Album *)album {
	if (album == _album) return;
	[_album release];
	_album = [album retain];
	[self reloadData];
	self.contentOffset = CGPointZero;
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section { (void)t; (void)section; return _album ? [_album->_tracks count] : 0; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"track"];
	if (!cell) {
		cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleValue1 reuseIdentifier:@"track"] autorelease];
		cell.textLabel.font = [UIFont boldSystemFontOfSize:15];
		cell.detailTextLabel.font = [UIFont systemFontOfSize:13];
	}
	int index = [[_album->_tracks objectAtIndex:path.row] intValue];
	Song *s = [songs objectAtIndex:index];
	cell.textLabel.text = [NSString stringWithFormat:@"%d.  %@", s->_track > 0 ? s->_track : (int)path.row + 1, s->_title];
	cell.textLabel.textColor = index == current ? [UIColor colorWithRed:0.15f green:0.4f blue:0.85f alpha:1] : [UIColor blackColor];
	cell.detailTextLabel.text = Clock(s->_length);
	return cell;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
	[t deselectRowAtIndexPath:path animated:YES];
	int index = [[_album->_tracks objectAtIndex:path.row] intValue];
	if (index != current || !player) [engine open:index];
	else [engine toggle];
}
@end

/* ---- Cover Flow ---- */
#define WIDE (480 / GLASS)              /* units */
#define HIGH 320.f
#define COVER 190.f                     /* side of the cover in the middle */
#define MIRROR 62.f                     /* its reflection below, part of the same picture */
#define MIDDLE 136.f                    /* height of its centre */
#define DRAG 78.f                       /* finger way from cover to cover */
#define SIDE 126.f                      /* first cover beside the middle one */
#define STEP 46.f                       /* then from one to the next */
#define CARD 256.f                      /* the back of a cover */
#define PIXELS 256
enum { Slots = 13, Keep = 9 };

@interface Flow : NSObject <UIScrollViewDelegate> {
	UIWindow *_window;
	UIView *_canvas, *_stage, *_dark, *_card, *_back;
	UIImageView *_front;                    /* _front and _back are retained: one of them is outside of the card at any time */
	UIScrollView *_scroll;
	UILabel *_name, *_artist, *_backName, *_backArtist;
	UIButton *_play;
	Tracks *_tracks;
	CALayer *_slot[Slots];
	int _holds[Slots], _said, _open;
	NSMutableDictionary *_images;           /* NSNumber album -> UIImage, or NSNull while it is being made */
	UIImage *_none;
	dispatch_queue_t _work;
	BOOL _shown, _busy, _away;
#ifdef FLOWLOG
	int _frames;
	double _since;
#endif
}
- (void)watch;
@end
static Flow *flow;

/* Cover and reflection as one opaque picture, so that each cover is one layer. */
static UIImage *Mirrored(UIImage *cover) {
	int down = (int)(PIXELS * MIRROR / COVER);
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(PIXELS, PIXELS + down), YES, 1);
	CGContextRef c = UIGraphicsGetCurrentContext();
	CGSize size = cover.size;
	float by = PIXELS / MIN(size.width, size.height);        /* not square: cut to a square, never stretched */
	CGRect r = CGRectMake((PIXELS - size.width * by) / 2, (PIXELS - size.height * by) / 2, size.width * by, size.height * by);
	CGContextSaveGState(c);
	CGContextClipToRect(c, CGRectMake(0, 0, PIXELS, PIXELS));
	[cover drawInRect:r];
	CGContextRestoreGState(c);
	CGContextClipToRect(c, CGRectMake(0, PIXELS, PIXELS, down));
	CGContextSaveGState(c);
	CGContextTranslateCTM(c, 0, 2 * PIXELS);
	CGContextScaleCTM(c, 1, -1);
	[cover drawInRect:r];
	CGContextRestoreGState(c);
	CGFloat parts[8] = { 0, 0, 0, 0.62f, 0, 0, 0, 1 };
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGGradientRef g = CGGradientCreateWithColorComponents(space, parts, NULL, 2);
	CGContextDrawLinearGradient(c, g, CGPointMake(0, PIXELS), CGPointMake(0, PIXELS + down), 0);
	CGGradientRelease(g);
	CGColorSpaceRelease(space);
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}

@implementation Flow
- (void)watch {
	NSNotificationCenter *n = [NSNotificationCenter defaultCenter];
	[n addObserver:self selector:@selector(turned) name:UIDeviceOrientationDidChangeNotification object:nil];
	[n addObserver:self selector:@selector(back) name:UIApplicationDidBecomeActiveNotification object:nil];
	[n addObserver:self selector:@selector(gone) name:UIApplicationDidEnterBackgroundNotification object:nil];
	[n addObserver:self selector:@selector(played) name:PlayerChanged object:nil];
	[[UIDevice currentDevice] beginGeneratingDeviceOrientationNotifications];
}
- (void)gone { _away = YES; [self close]; }
- (void)back { _away = NO; [self turned]; }
- (void)turned {
	if (_away || [UIApplication sharedApplication].applicationState == UIApplicationStateBackground) return;
	UIDeviceOrientation o = [UIDevice currentDevice].orientation;
#ifdef FLOWLOG
	NSLog(@"HD2Music turned %d", (int)o);
#endif
	if (o == UIDeviceOrientationLandscapeLeft || o == UIDeviceOrientationLandscapeRight) {
		if (![songs count]) return;
		CGAffineTransform t = CGAffineTransformConcat(CGAffineTransformMakeRotation(o == UIDeviceOrientationLandscapeLeft ? (float)M_PI_2 : (float)-M_PI_2),
		                                              CGAffineTransformMakeScale(1, GLASS));
		if (!_shown) {
			[self open];
			_canvas.transform = t;
			_window.hidden = NO;
			[UIView animateWithDuration:0.35 delay:0 options:UIViewAnimationOptionBeginFromCurrentState animations:^{ _window.alpha = 1; } completion:NULL];
		} else if (!CGAffineTransformEqualToTransform(_canvas.transform, t)) _canvas.transform = t;
	} else if (o == UIDeviceOrientationPortrait && _shown) {
		_shown = NO;
		[UIView animateWithDuration:0.35 delay:0 options:UIViewAnimationOptionBeginFromCurrentState animations:^{ _window.alpha = 0; }
		                 completion:^(BOOL done) { (void)done; if (!_shown) [self close]; }];
	}
}
/* Everything goes away with it: in portrait Cover Flow costs no memory. */
- (void)close {
	_shown = _busy = NO;
	if (!_window) return;
	_scroll.delegate = nil;
	_window.hidden = YES;
	for (int i = 0; i < Slots; i++) _slot[i] = nil;
	[_front release]; [_back release]; [_canvas release]; [_images release]; [_none release]; [_window release];
	_front = nil; _back = nil; _canvas = nil; _images = nil; _none = nil; _window = nil;
	_stage = _dark = _card = nil;
	_scroll = nil; _tracks = nil; _play = nil;
	_name = _artist = _backName = _backArtist = nil;
}
- (UILabel *)label:(CGRect)frame size:(float)size color:(UIColor *)color in:(UIView *)view {
	UILabel *l = [[[UILabel alloc] initWithFrame:frame] autorelease];
	l.backgroundColor = [UIColor clearColor];
	l.font = [UIFont boldSystemFontOfSize:size];
	l.textColor = color;
	[view addSubview:l];
	return l;
}
- (void)open {
	_shown = YES;
	if (_window) return;
	_open = _said = -1;
	_images = [[NSMutableDictionary alloc] init];
	_none = [Mirrored(NoteCover()) retain];
	if (!_work) _work = dispatch_queue_create("covers", NULL);
	_window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
	_window.windowLevel = UIWindowLevelStatusBar + 1;          /* over the status bar: that one and the list below stay as they are */
	_window.backgroundColor = [UIColor blackColor];
	_window.alpha = 0;
	_canvas = [[UIView alloc] initWithFrame:CGRectMake(0, 0, WIDE, HIGH)];
	_canvas.center = CGPointMake(160, 240);
	[_window addSubview:_canvas];
	CGRect all = _canvas.bounds;

	_stage = [[[UIView alloc] initWithFrame:all] autorelease];
	CATransform3D deep = CATransform3DIdentity;
	deep.m34 = -1 / 700.f;
	_stage.layer.sublayerTransform = deep;
	[_canvas addSubview:_stage];
	for (int i = 0; i < Slots; i++) {
		CALayer *l = [CALayer layer];
		l.bounds = CGRectMake(0, 0, COVER, COVER + MIRROR);
		l.anchorPoint = CGPointMake(0.5f, COVER / 2 / (COVER + MIRROR));
		l.opaque = YES;
		l.hidden = YES;
		[_stage.layer addSublayer:l];
		_slot[i] = l;
		_holds[i] = -1;
	}
	int count = (int)[Albums() count], first = current >= 0 ? AlbumOf(current) : 0;
	_scroll = [[[UIScrollView alloc] initWithFrame:all] autorelease];
	_scroll.contentSize = CGSizeMake(WIDE + (count - 1) * DRAG, HIGH);
	_scroll.showsHorizontalScrollIndicator = _scroll.showsVerticalScrollIndicator = NO;
	_scroll.alwaysBounceHorizontal = YES;
	_scroll.scrollsToTop = NO;
	[_canvas addSubview:_scroll];
	[_scroll addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tapped:)] autorelease]];

	_name = [self label:CGRectMake(70, 268, WIDE - 140, 20) size:15 color:[UIColor whiteColor] in:_canvas];
	_artist = [self label:CGRectMake(70, 288, WIDE - 140, 18) size:13 color:[UIColor colorWithWhite:0.7f alpha:1] in:_canvas];
	_name.textAlignment = _artist.textAlignment = NSTextAlignmentCenter;
	_dark = [[[UIView alloc] initWithFrame:all] autorelease];
	_dark.backgroundColor = [UIColor blackColor];
	_dark.alpha = 0;
	_dark.hidden = YES;
	[_dark addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(flip)] autorelease]];
	[_canvas addSubview:_dark];
	_play = [UIButton buttonWithType:UIButtonTypeCustom];
	_play.frame = CGRectMake(8, 264, 60, 48);
	_play.showsTouchWhenHighlighted = YES;
	[_play addTarget:self action:@selector(toggle) forControlEvents:UIControlEventTouchUpInside];
	[_canvas addSubview:_play];
	UIButton *info = [UIButton buttonWithType:UIButtonTypeInfoLight];
	info.frame = CGRectMake(WIDE - 68, 264, 60, 48);
	[info addTarget:self action:@selector(flip) forControlEvents:UIControlEventTouchUpInside];
	[_canvas addSubview:info];
	[self played];
	_scroll.contentOffset = CGPointMake(first * DRAG, 0);
	_scroll.delegate = self;
	[self arrange];
}
- (void)played { [_play setImage:Sign(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal]; }
- (void)toggle { if (player) [engine toggle]; else [engine begin]; }

/* ---- covers ---- */
- (void)want:(int)index {
	NSNumber *key = [NSNumber numberWithInt:index];
	if ([_images objectForKey:key]) return;
	[_images setObject:[NSNull null] forKey:key];
	Album *a = [Albums() objectAtIndex:index];
	NSMutableArray *paths = [NSMutableArray array];
	for (NSNumber *n in a->_tracks) [paths addObject:((Song *)[songs objectAtIndex:[n intValue]])->_path];
	NSMutableDictionary *mine = _images;
	dispatch_async(_work, ^{
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		UIImage *image = nil;
		for (NSString *p in paths) if ((image = SmallCover(p, PIXELS))) break;
		if (image) image = Mirrored(image);
		[image retain];
		[pool release];
		dispatch_async(dispatch_get_main_queue(), ^{
			if (mine == _images && [mine objectForKey:key]) {
				UIImage *now = image ? image : _none;
				[mine setObject:now forKey:key];
				int s = index % Slots;
				if (_holds[s] == index) {
					[CATransaction begin];
					[CATransaction setDisableActions:YES];
					_slot[s].contents = (id)now.CGImage;
					[CATransaction commit];
				}
			}
			[image release];
		});
	});
}
- (float)place { return _scroll.contentOffset.x / DRAG; }
- (int)nearest {
	int n = (int)floorf([self place] + 0.5f);
	return MAX(0, MIN((int)[Albums() count] - 1, n));
}
- (void)arrange {
	float at = [self place];
	int count = (int)[Albums() count], mid = [self nearest];
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	for (int k = 0; k < Slots; k++) {
		int i = mid - Slots / 2 + k, s = (i + Slots) % Slots;
		CALayer *l = _slot[s];
		if (i < 0 || i >= count) { l.hidden = YES; _holds[s] = -1; continue; }
		if (_holds[s] != i) {
			_holds[s] = i;
			id image = [_images objectForKey:[NSNumber numberWithInt:i]];
			l.contents = (id)([image isKindOfClass:[UIImage class]] ? (UIImage *)image : _none).CGImage;
		}
		float d = i - at, c = MAX(-1.f, MIN(1.f, d));
		l.hidden = NO;
		l.position = CGPointMake(WIDE / 2 + c * SIDE + (d - c) * STEP, MIDDLE);
		l.zPosition = -130 * fabsf(c) - fabsf(d);
		l.transform = CATransform3DMakeRotation(-c * 68 * (float)M_PI / 180, 0, 1, 0);
	}
	[CATransaction commit];
	if (mid != _said) {
		_said = mid;
		Album *a = [Albums() objectAtIndex:mid];
		_name.text = a->_name;
		_artist.text = a->_artist;
		for (NSNumber *key in [_images allKeys]) if (abs([key intValue] - mid) > Keep) [_images removeObjectForKey:key];
		[self want:mid];
		for (int k = 1; k <= Slots / 2; k++) {
			if (mid + k < count) [self want:mid + k];
			if (mid - k >= 0) [self want:mid - k];
		}
	}
#ifdef FLOWLOG
	double now = CACurrentMediaTime();
	if (now - _since > 5) { _since = now; _frames = 0; }
	else if (++_frames == 30) { NSLog(@"HD2Music flow: 30 moves in %d ms", (int)((now - _since) * 1000)); _since = now; _frames = 0; }
#endif
}
- (void)scrollViewDidScroll:(UIScrollView *)s { (void)s; [self arrange]; }
- (void)scrollViewWillEndDragging:(UIScrollView *)s withVelocity:(CGPoint)v targetContentOffset:(inout CGPoint *)target {
	(void)s; (void)v;
	target->x = floorf(target->x / DRAG + 0.5f) * DRAG;
}
- (void)tapped:(UITapGestureRecognizer *)tap {
	float x = [tap locationInView:_canvas].x - WIDE / 2;
	if (fabsf(x) <= COVER / 2) { [self flip]; return; }
	int by = 1 + (int)MAX(0.f, (fabsf(x) - COVER / 2 - STEP) / STEP);
	int to = MAX(0, MIN((int)[Albums() count] - 1, [self nearest] + (x > 0 ? by : -by)));
	[_scroll setContentOffset:CGPointMake(to * DRAG, 0) animated:YES];
}

/* ---- the cover turns over to its songs ---- */
- (void)makeCard {
	_card = [[[UIView alloc] initWithFrame:CGRectMake((WIDE - CARD) / 2, 6, CARD, CARD)] autorelease];
	[_canvas addSubview:_card];
	_front = [[UIImageView alloc] initWithFrame:_card.bounds];
	_front.layer.contentsRect = CGRectMake(0, 0, 1, COVER / (COVER + MIRROR));
	_back = [[UIView alloc] initWithFrame:_card.bounds];
	_back.backgroundColor = [UIColor colorWithRed:0.24f green:0.27f blue:0.32f alpha:1];
	_backName = [self label:CGRectMake(10, 4, CARD - 20, 19) size:15 color:[UIColor whiteColor] in:_back];
	_backArtist = [self label:CGRectMake(10, 22, CARD - 20, 17) size:12 color:[UIColor colorWithWhite:0.8f alpha:1] in:_back];
	_tracks = [[[Tracks alloc] initWithFrame:CGRectMake(1, 43, CARD - 2, CARD - 44)] autorelease];
	[_back addSubview:_tracks];
}
- (void)flip {
	if (_busy || !_window || (_open < 0 && (_scroll.dragging || _scroll.decelerating))) return;
	_busy = YES;
	UIWindow *mine = _window;
	CGAffineTransform small = CGAffineTransformConcat(CGAffineTransformMakeScale(COVER / CARD, COVER / CARD), CGAffineTransformMakeTranslation(0, MIDDLE - 6 - CARD / 2));
	if (_open < 0) {
		_open = [self nearest];
		if (!_card) [self makeCard];
		Album *a = [Albums() objectAtIndex:_open];
		_backName.text = a->_name;
		_backArtist.text = a->_artist;
		[_tracks setAlbum:a];
		CALayer *l = _slot[_open % Slots];
		_front.image = [UIImage imageWithCGImage:(CGImageRef)l.contents];
		[_card addSubview:_front];
		_card.transform = small;
		_card.hidden = NO;
		[CATransaction begin];
		[CATransaction setDisableActions:YES];
		l.hidden = YES;
		[CATransaction commit];
		_dark.hidden = NO;
		_scroll.scrollEnabled = NO;
		[UIView animateWithDuration:0.5 animations:^{ _card.transform = CGAffineTransformIdentity; _dark.alpha = 0.55f; }];
		[UIView transitionFromView:_front toView:_back duration:0.5 options:UIViewAnimationOptionTransitionFlipFromRight
		                completion:^(BOOL done) { (void)done; if (_window == mine) _busy = NO; }];
		return;
	}
	[UIView animateWithDuration:0.5 animations:^{ _card.transform = small; _dark.alpha = 0; }];
	[UIView transitionFromView:_back toView:_front duration:0.5 options:UIViewAnimationOptionTransitionFlipFromLeft completion:^(BOOL done) {
		(void)done;
		if (!_window || _window != mine) return;
		_open = -1;
		_card.hidden = YES;
		_dark.hidden = YES;
		_scroll.scrollEnabled = YES;
		[self arrange];
		_busy = NO;
	}];
}
@end

/* The list itself stays upright, as Apple's does: on its side the phone shows Cover Flow. */
@interface Upright : UINavigationController
@end
@implementation Upright
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end
