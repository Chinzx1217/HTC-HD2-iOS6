/* See lyrics.h. Motion as in the owner's iPad app: 0.35 s, a quarter of a second early, the line being sung in the middle, the
 * others dim and a little smaller, 4 s after the finger back to the song. A timer exists only while the words are in a window, the
 * app is active, and there is something to wait for: the next line, or the end of those 4 s. No ARC, like the rest of the app. */
#import "lyrics.h"
#import <QuartzCore/QuartzCore.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

enum { FILE_MAX = 1 << 20, EARLY = 250 };
static const double MOVE = 0.35, BACK = 4;
static const CGFloat SIDE = 16, GAP = 9, DIM = 0.4f, SMALL = 0.94f, EDGE = 28;

/* ---- where the words come from ---- */

static NSString *decoded(const unsigned char *p, size_t n, int kind)
{
	const CFStringEncoding how[] = { kCFStringEncodingUTF8, kCFStringEncodingUTF16LE, kCFStringEncodingUTF16BE,
		kCFStringEncodingGB_18030_2000, kCFStringEncodingBig5, kCFStringEncodingDOSJapanese };
	size_t skip = 0;
	if (kind < 0) kind = hd2_lyr_guess(p, n, &skip);
	p += skip;
	n -= skip;
	if (kind == HD2_LYR_UTF16LE || kind == HD2_LYR_UTF16BE) n &= ~(size_t)1;
	for (size_t cut = 0; cut < 4 && n > cut; ++cut) {               /* the last bytes may be half a letter */
		CFStringRef s = CFStringCreateWithBytes(0, p, (CFIndex)(n - cut), how[kind], false);
		if (s) return [(NSString *)s autorelease];
	}
	return kind == HD2_LYR_BIG5 || kind == HD2_LYR_SJIS ? decoded(p, n, HD2_LYR_GB18030) : nil;
}

static NSString *beside(NSString *song)
{
	NSString *base = [song stringByDeletingPathExtension];
	for (NSString *end in [NSArray arrayWithObjects:@"lrc", @"LRC", @"Lrc", nil]) {
		int fd = open([[base stringByAppendingPathExtension:end] fileSystemRepresentation], O_RDONLY);
		if (fd < 0) continue;
		struct stat s;
		NSString *text = nil;
		if (!fstat(fd, &s) && S_ISREG(s.st_mode) && s.st_size > 0 && s.st_size <= FILE_MAX) {
			NSMutableData *d = [NSMutableData dataWithLength:(NSUInteger)s.st_size];
			if (read(fd, [d mutableBytes], [d length]) == (ssize_t)[d length]) text = decoded([d bytes], [d length], -1);
		}
		close(fd);
		if ([text length]) return text;
	}
	return nil;
}

static NSString *in_tag(NSString *song)
{
	int fd = open([song fileSystemRepresentation], O_RDONLY), kind = -1;
	size_t n = 0;
	if (fd < 0) return nil;
	unsigned char *p = hd2_lyr_tag(fd, &n, &kind);
	close(fd);
	NSString *text = p ? decoded(p, n, kind) : nil;
	free(p);
	return text;
}

/* a strip that goes from black into nothing: the words do not end at a hard edge */
static UIImage *strip(BOOL below)
{
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(2, EDGE), NO, 1);
	CGFloat parts[8] = { 0, 0, 0, 1, 0, 0, 0, 0 };
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGGradientRef g = CGGradientCreateWithColorComponents(space, parts, NULL, 2);
	CGContextDrawLinearGradient(UIGraphicsGetCurrentContext(), g, CGPointMake(0, below ? EDGE : 0), CGPointMake(0, below ? 0 : EDGE), 0);
	CGGradientRelease(g);
	CGColorSpaceRelease(space);
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}

static NSString *no_lyrics(void)
{
	NSArray *all = [NSLocale preferredLanguages];
	NSString *l = [all count] ? [all objectAtIndex:0] : @"en";
	return [l hasPrefix:@"zh-Hant"] ? @"沒有歌詞" : [l hasPrefix:@"zh"] ? @"没有歌词" : [l hasPrefix:@"ja"] ? @"歌詞がありません" : @"No Lyrics";
}

@implementation HD2LyricsView

- (id)initWithFrame:(CGRect)frame
{
	if (!(self = [super initWithFrame:frame])) return nil;
	self.backgroundColor = [UIColor blackColor];
	self.clipsToBounds = YES;
	_now = -1;
	_font = [[UIFont boldSystemFontOfSize:19] retain];
	_shown = [[NSMutableDictionary alloc] init];
	_spare = [[NSMutableArray alloc] init];
	_ground = [[UIImageView alloc] initWithFrame:CGRectZero];
	[self addSubview:_ground];
	_scroll = [[UIScrollView alloc] initWithFrame:CGRectZero];
	_scroll.delegate = self;
	_scroll.showsVerticalScrollIndicator = NO;
	_scroll.showsHorizontalScrollIndicator = NO;
	_scroll.scrollsToTop = NO;
	_scroll.alwaysBounceVertical = YES;
	_scroll.hidden = YES;
	[self addSubview:_scroll];
	for (int i = 0; i < 2; ++i) {
		_edge[i] = [[UIImageView alloc] initWithImage:strip(i)];
		_edge[i].hidden = YES;
		[self addSubview:_edge[i]];
	}
	_none = [[UILabel alloc] initWithFrame:CGRectZero];
	_none.backgroundColor = [UIColor clearColor];
	_none.textColor = [UIColor colorWithWhite:0.6f alpha:1];
	_none.font = _font;
	_none.textAlignment = NSTextAlignmentCenter;
	_none.text = no_lyrics();
	[self addSubview:_none];
	NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
	[c addObserver:self selector:@selector(wake) name:UIApplicationDidBecomeActiveNotification object:nil];
	[c addObserver:self selector:@selector(rest) name:UIApplicationWillResignActiveNotification object:nil];
	return self;
}

- (void)forget
{
	[self rest];
	for (UILabel *l in [_shown allValues]) [l removeFromSuperview];
	[_shown removeAllObjects];
	[_spare removeAllObjects];
	hd2_lyr_free(_lines, _count);
	free(_top);
	_lines = NULL;
	_top = NULL;
	_count = 0;
	_now = -1;
	_timed = _byHand = NO;
}

- (void)dealloc
{
	[[NSNotificationCenter defaultCenter] removeObserver:self];
	_scroll.delegate = nil;
	[self forget];
	[_song release]; [_ground release]; [_cover release]; [_edge[0] release]; [_edge[1] release]; [_none release];
	[_scroll release]; [_font release]; [_shown release]; [_spare release];
	[super dealloc];
}

- (BOOL)hasLyrics { return _count > 0; }

- (void)setSong:(NSString *)path
{
	if (path && [path isEqualToString:_song]) return;
	[self forget];
	[_song release];
	_song = [path copy];
	_at = 0;
	_playing = NO;
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSString *text = path ? beside(path) : nil;
	if (path && ![text length]) text = in_tag(path);
	const char *u = [text UTF8String];
	if (u) {
		_count = hd2_lyr_parse(u, strlen(u), &_lines);
		_timed = _count > 0;
		if (!_timed) {                                          /* plain words: one line each, an empty line stays a gap */
			char *plain = hd2_lyr_plain(u, strlen(u)), *p = plain;
			int n = p && *p ? 1 : 0;
			for (char *q = p; q && *q; ++q) n += *q == '\n';
			if (n && (_lines = calloc((size_t)n, sizeof *_lines)))
				for (char *next; _count < n && (next = strsep(&p, "\n")); ++_count) _lines[_count].text = strdup(next);
			free(plain);
		}
	}
	[pool release];
	_none.hidden = _count > 0;
	_scroll.hidden = _edge[0].hidden = _edge[1].hidden = !_count;
	_size = CGSizeZero;
	[self setNeedsLayout];
}

- (void)setCover:(UIImage *)image
{
	if (image == _cover) return;
	[_cover release];
	_cover = [image retain];
	_ground.image = nil;
	_size = CGSizeZero;
	[self setNeedsLayout];
}

/* ---- places ---- */

- (void)layoutSubviews
{
	[super layoutSubviews];
	CGSize s = self.bounds.size;
	if (CGSizeEqualToSize(s, _size) || s.width < 80 || s.height < 60) return;
	_size = s;
	_none.frame = CGRectMake(0, s.height / 2 - 20, s.width, 40);
	_edge[0].frame = CGRectMake(0, 0, s.width, EDGE);
	_edge[1].frame = CGRectMake(0, s.height - EDGE, s.width, EDGE);
	_ground.frame = self.bounds;
	CGSize c = _cover.size;
	if (c.width >= 1 && c.height >= 1) {                            /* one opaque picture, half the points are enough behind words */
		c.height *= 0.9f;                                       /* a point of this screen is 1.5 x 1.667 pixels */
		CGFloat by = MIN(s.width / c.width, s.height / c.height);
		CGRect r = CGRectMake((s.width - c.width * by) / 2, (s.height - c.height * by) / 2, c.width * by, c.height * by);
		UIGraphicsBeginImageContextWithOptions(s, YES, 0.5f);
		[[UIColor blackColor] set];
		UIRectFill(self.bounds);
		[_cover drawInRect:r blendMode:kCGBlendModeNormal alpha:0.3f];
		_ground.image = UIGraphicsGetImageFromCurrentImageContext();
		UIGraphicsEndImageContext();
	}
	if (!_count) return;
	for (UILabel *l in [_shown allValues]) [l removeFromSuperview];
	[_shown removeAllObjects];
	free(_top);
	if (!(_top = calloc((size_t)_count + 1, sizeof *_top))) { [self forget]; return; }
	CGFloat y = 0, gap = _timed ? GAP : 2;
	for (int i = 0; i < _count; ++i) {
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		NSString *t = [NSString stringWithUTF8String:_lines[i].text];
		_top[i] = y;
		y += ceilf([([t length] ? t : @" ") sizeWithFont:_font constrainedToSize:CGSizeMake(s.width - 2 * SIDE, 1000) lineBreakMode:NSLineBreakByWordWrapping].height) + 2 * gap;
		[pool release];
	}
	_top[_count] = y;
	_scroll.frame = self.bounds;
	_scroll.contentInset = _timed ? UIEdgeInsetsMake(s.height * 0.4f, 0, s.height * 0.5f, 0) : UIEdgeInsetsMake(EDGE, 0, EDGE, 0);
	_scroll.contentSize = CGSizeMake(s.width, y);
	[self follow:NO];
	[self fill];
}

- (int)rowAt:(CGFloat)y
{
	int a = 0, b = _count - 1;
	while (a < b) {
		int m = (a + b + 1) / 2;
		if (_top[m] <= y) a = m;
		else b = m - 1;
	}
	return a;
}

- (void)light:(UILabel *)l on:(BOOL)on
{
	l.alpha = on ? 1 : DIM;
	l.transform = on ? CGAffineTransformIdentity : CGAffineTransformMakeScale(SMALL, SMALL);
}

- (UILabel *)labelOf:(int)row { return row < 0 ? nil : [_shown objectForKey:[NSNumber numberWithInt:row]]; }

/* labels for what can be seen, and one screen more on both sides, so that a move finds its lines there */
- (void)fill
{
	CGFloat y = _scroll.contentOffset.y, h = _scroll.bounds.size.height;
	if (!_top || h <= 0) return;
	int from = [self rowAt:y - h], to = [self rowAt:y + 2 * h];
	for (NSNumber *k in [_shown allKeys])
		if ([k intValue] < from || [k intValue] > to) {
			UILabel *l = [_shown objectForKey:k];
			[l removeFromSuperview];
			[_spare addObject:l];
			[_shown removeObjectForKey:k];
		}
	CGFloat gap = _timed ? GAP : 2;
	BOOL moving = [UIView areAnimationsEnabled];
	[UIView setAnimationsEnabled:NO];                               /* a line that comes in during a move does not fly */
	for (int i = from; i <= to; ++i) {
		if ([self labelOf:i]) continue;
		UILabel *l = [[_spare lastObject] retain];
		if (l) [_spare removeLastObject];
		else {
			l = [[UILabel alloc] initWithFrame:CGRectZero];
			l.font = _font;
			l.textColor = [UIColor whiteColor];
			l.backgroundColor = [UIColor clearColor];
			l.textAlignment = NSTextAlignmentCenter;
			l.numberOfLines = 0;
			l.lineBreakMode = NSLineBreakByWordWrapping;
		}
		l.transform = CGAffineTransformIdentity;
		l.frame = CGRectMake(SIDE, _top[i] + gap, _size.width - 2 * SIDE, _top[i + 1] - _top[i] - 2 * gap);
		l.text = [NSString stringWithUTF8String:_lines[i].text];
		[self light:l on:!_timed || i == _now];
		[_scroll addSubview:l];
		[_shown setObject:l forKey:[NSNumber numberWithInt:i]];
		[l release];
	}
	[UIView setAnimationsEnabled:moving];
}

/* the line being sung to the middle */
- (void)follow:(BOOL)move
{
	if (!_top) return;
	CGFloat h = _scroll.bounds.size.height, first = -_scroll.contentInset.top, y = first;
	if (_now >= 0) y = (_top[_now] + _top[_now + 1]) / 2 - h / 2;
	y = roundf(MAX(first, MIN(y, _top[_count] + _scroll.contentInset.bottom - h)));
	CGFloat way = fabsf(y - _scroll.contentOffset.y);
	if (way < 1) return;
	if (move && way <= h)
		[UIView animateWithDuration:MOVE delay:0 options:UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionCurveEaseOut |
			UIViewAnimationOptionAllowUserInteraction animations:^{ _scroll.contentOffset = CGPointMake(0, y); } completion:NULL];
	else _scroll.contentOffset = CGPointMake(0, y);                 /* far away, after a jump in the song: at once */
}

- (void)scrollViewDidScroll:(UIScrollView *)s { (void)s; [self fill]; }
- (void)scrollViewWillBeginDragging:(UIScrollView *)s { (void)s; _byHand = YES; }
- (void)scrollViewDidEndDragging:(UIScrollView *)s willDecelerate:(BOOL)more { (void)s; if (!more) [self left]; }
- (void)scrollViewDidEndDecelerating:(UIScrollView *)s { (void)s; [self left]; }
- (void)left
{
	_letGo = CACurrentMediaTime();
	[self look:YES];
}

/* ---- the song ---- */

- (void)setTime:(double)seconds playing:(BOOL)playing
{
	_at = seconds;
	_playing = playing;
	_heard = CACurrentMediaTime();
	[self look:YES];
}

- (void)didMoveToWindow
{
	[super didMoveToWindow];
	if (self.window) [self wake];
	else [self rest];
}

- (void)wake
{
	_byHand = NO;
	[self look:NO];
	[self follow:NO];
}

- (void)rest
{
	[_timer invalidate];
	_timer = nil;
}

- (void)ring { _timer = nil; [self look:YES]; }

- (void)look:(BOOL)move
{
	[self rest];
	if (!_timed || !self.window || [UIApplication sharedApplication].applicationState != UIApplicationStateActive) return;
	CFTimeInterval clock = CACurrentMediaTime();
	int ms = (int)((_at + (_playing ? clock - _heard : 0)) * 1000) + EARLY, row = hd2_lyr_at(_lines, _count, ms);
	double wait = 0;
	if (_byHand && !_scroll.dragging && !_scroll.decelerating) {
		wait = _letGo + BACK - clock;
		if (wait <= 0.01) { _byHand = NO; wait = 0; if (row == _now) [self follow:move]; }
	}
	if (row != _now) {
		UILabel *was = [self labelOf:_now], *is = [self labelOf:row];
		_now = row;
#ifdef FLOWLOG
		NSLog(@"HD2Lyrics row %d at %d ms, begins at %d, playing=%d by hand=%d", row, ms - EARLY, row < 0 ? -1 : _lines[row].ms, _playing, _byHand);
#endif
		if (move) [UIView animateWithDuration:MOVE delay:0 options:UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionCurveEaseOut |
			UIViewAnimationOptionAllowUserInteraction animations:^{ [self light:was on:NO]; [self light:is on:YES]; } completion:NULL];
		else { [self light:was on:NO]; [self light:is on:YES]; }
		if (!_byHand) [self follow:move];
	}
	if (_playing && row + 1 < _count) {
		double next = (_lines[row + 1].ms - ms) / 1000.0 + 0.005;
		if (!wait || next < wait) wait = MAX(next, 0.02);
	}
	if (!wait) return;
	_timer = [NSTimer timerWithTimeInterval:wait target:self selector:@selector(ring) userInfo:nil repeats:NO];
	[[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
@end
