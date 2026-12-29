/* See lyrics.h. Motion as in the owner's iPad app: 0.35 s, a quarter of a second early, the line being sung in the middle, the
 * others dim and a little smaller, 4 s after the finger back to the song. A timer exists only while the words are in a window, the
 * app is active, and there is something to wait for: the next line, or the end of those 4 s. No ARC, like the rest of the app. */
#import "lyrics.h"
#import <QuartzCore/QuartzCore.h>
#include "lyrfit.h"
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef MEASURE
static double _began;
#endif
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

/* ---- the words of a song, read and measured once ---- */

/* The places of all lines for one width. Never changed after it is made. */
@interface HD2Places : NSObject { @public CGFloat _wide; HD2LyricSizes _sizes; CGFloat *_top; }
@end
@implementation HD2Places
- (void)dealloc { free(_top); [super dealloc]; }
@end

/* The lines never change after they are made; the places come later, one for each of the two views. */
@interface HD2Words : NSObject { @public NSString *_path; hd2_lyr_line *_lines; int _count; BOOL _timed; HD2Places *_places[2]; }
@end
enum { WORDS_KEPT = 8, WIDE_UPRIGHT = 288, WIDE_LARGE = 348 };         /* the two views of the player without their margins */
static pthread_mutex_t kept_lock = PTHREAD_MUTEX_INITIALIZER;
static NSMutableArray *kept;                                    /* HD2Words, the one used last at the end */

@implementation HD2Words
- (void)dealloc
{
	hd2_lyr_free(_lines, _count);
	[_places[0] release]; [_places[1] release]; [_path release];
	[super dealloc];
}

/* what is there already, or nil; any thread, never waits for a file */
+ (HD2Words *)known:(NSString *)path
{
	HD2Words *w = nil;
	pthread_mutex_lock(&kept_lock);
	for (HD2Words *k in kept) if ([k->_path isEqualToString:path]) { w = [[k retain] autorelease]; break; }
	if (w) { [kept removeObjectIdenticalTo:w]; [kept addObject:w]; }
	pthread_mutex_unlock(&kept_lock);
	return w;
}

/* any thread; reads the files if the song is not known. The lock is never held while a file is read. */
+ (HD2Words *)of:(NSString *)path
{
	HD2Words *w = [self known:path];
	if (w || !path) return w;
	w = [[[HD2Words alloc] init] autorelease];
	w->_path = [path copy];
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSString *text = beside(path);
	if (![text length]) text = in_tag(path);
	const char *u = [text UTF8String];
	if (u) {
		w->_count = hd2_lyr_parse(u, strlen(u), &w->_lines);
		w->_timed = w->_count > 0;
		if (!w->_timed) {                                       /* plain words: one line each, an empty line stays a gap */
			char *plain = hd2_lyr_plain(u, strlen(u)), *p = plain;
			int n = p && *p ? 1 : 0;
			for (char *q = p; q && *q; ++q) n += *q == '\n';
			if (n && (w->_lines = calloc((size_t)n, sizeof *w->_lines)))
				for (char *next; w->_count < n && (next = strsep(&p, "\n")); ++w->_count) w->_lines[w->_count].text = strdup(next);
			free(plain);
		}
	}
	[pool release];
	pthread_mutex_lock(&kept_lock);
	HD2Words *twin = nil;                                           /* another thread was quicker */
	for (HD2Words *k in kept) if ([k->_path isEqualToString:path]) { twin = [[k retain] autorelease]; break; }
	if (!twin) {
		if (!kept) kept = [[NSMutableArray alloc] init];
		[kept addObject:w];
		if ([kept count] > WORDS_KEPT) [kept removeObjectAtIndex:0];
	}
	pthread_mutex_unlock(&kept_lock);
	return twin ? twin : w;
}

- (HD2Places *)placesIfKnown:(BOOL)large wide:(CGFloat)wide
{
	HD2Places *p;
	@synchronized(self) { p = [[_places[large] retain] autorelease]; }
	return p && fabsf(p->_wide - wide) < 0.5f ? p : nil;
}
@end

/* one after the other, so that a song asked for twice is read and measured once */
static dispatch_queue_t words_line(void)
{
	static dispatch_queue_t line;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ line = dispatch_queue_create("org.htcleo.words", NULL); });
	return line;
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

/* Words and translation of one moment: the first line as ever, the others smaller and softer. nil = one line only. Any thread. */
static const HD2LyricSizes plain_sizes = { { { 19 }, { 19, 16 }, { 19, 16, 16 } } };
static const signed char WIDE_START[3][3] = { { 34 }, { 32, 28 }, { 30, 26, 26 } }, WIDE_LEAST[3][3] = { { 28 }, { 28, 26 }, { 28, 26, 26 } };
static NSArray *rows_of(NSString *text) { return [text componentsSeparatedByString:@"\n"]; }

/* beside the main thread */
static HD2LyricSizes sizes_for(NSArray *texts, CGFloat wide)
{
	HD2LyricSizes r;
	(void)lyr_break;                                        /* only the lock screen breaks lines by hand */
	int count = (int)[texts count];
	float *w = malloc(sizeof *w * (size_t)(count + 1));
	for (int n = 0; n < 3; ++n)
		for (int k = 0; k < 3; ++k) {
			int start = k <= n ? WIDE_START[n][k] : 0, many = 0;
			r.at[n][k] = start;
			if (!start || !w) continue;
			UIFont *font = [UIFont boldSystemFontOfSize:start];
			for (NSString *t in texts) {
				NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
				NSArray *rows = rows_of(t);
				int lines = (int)[rows count];
				if ((lines > 3 ? 3 : lines) == n + 1 && k < lines) w[many++] = [[rows objectAtIndex:(NSUInteger)k] sizeWithFont:font].width;
				[pool release];
			}
			r.at[n][k] = lyr_size(w, many, start, WIDE_LEAST[n][k], wide);
		}
	free(w);
	return r;
}

static NSAttributedString *together(NSString *text, HD2LyricSizes sizes)
{
	int lines = (int)[rows_of(text) count];
	const float *size = sizes.at[lines > 3 ? 2 : lines - 1];
	UIFont *font = [UIFont boldSystemFontOfSize:size[0]];
	NSRange first = [text rangeOfString:@"\n"];
	if (first.location == NSNotFound) return nil;
	NSMutableParagraphStyle *middle = [[[NSMutableParagraphStyle alloc] init] autorelease];
	middle.alignment = NSTextAlignmentCenter;
	middle.lineBreakMode = NSLineBreakByWordWrapping;
	NSMutableAttributedString *s = [[[NSMutableAttributedString alloc] initWithString:text attributes:[NSDictionary dictionaryWithObjectsAndKeys:font, NSFontAttributeName,
		[UIColor whiteColor], NSForegroundColorAttributeName, middle, NSParagraphStyleAttributeName, nil]] autorelease];
	NSRange rest = NSMakeRange(first.location + 1, [text length] - first.location - 1);
	[s addAttribute:NSFontAttributeName value:[UIFont boldSystemFontOfSize:size[1]] range:rest];
	[s addAttribute:NSForegroundColorAttributeName value:[UIColor colorWithWhite:1 alpha:0.8f] range:rest];
	return s;
}

/* beside the main thread */
static HD2Places *places_for(HD2Words *w, BOOL view, CGFloat wide)
{
	HD2Places *p = [w placesIfKnown:view wide:wide];
	if (p) return p;
	const int count = w->_count;
	const BOOL timed = w->_timed, large = view && timed;
	const CGFloat gap = timed ? GAP : 2;
	p = [[[HD2Places alloc] init] autorelease];
	if (!(p->_top = calloc((size_t)count + 1, sizeof *p->_top))) return nil;
	p->_wide = wide;
	NSAutoreleasePool *outer = [[NSAutoreleasePool alloc] init];
	NSMutableArray *texts = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
	for (int i = 0; i < count; ++i) {
		NSString *t = [NSString stringWithUTF8String:w->_lines[i].text];
		[texts addObject:[t length] ? t : @" "];
	}
	p->_sizes = large ? sizes_for(texts, wide) : plain_sizes;
	UIFont *font = [UIFont boldSystemFontOfSize:large ? p->_sizes.at[0][0] : view ? WIDE_START[0][0] : 19];
	CGFloat y = 0;
	for (int i = 0; i < count; ++i) {
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		p->_top[i] = y;
		NSString *t = [texts objectAtIndex:(NSUInteger)i];
		NSAttributedString *a = timed ? together(t, p->_sizes) : nil;
		CGFloat high = a ? [a boundingRectWithSize:CGSizeMake(wide, 1000) options:NSStringDrawingUsesLineFragmentOrigin context:nil].size.height
			: [t sizeWithFont:font constrainedToSize:CGSizeMake(wide, 1000) lineBreakMode:NSLineBreakByWordWrapping].height;
		y += ceilf(high) + 2 * gap;
		[pool release];
	}
	p->_top[count] = y;
	[outer release];
	@synchronized(w) {
		[w->_places[view] release];
		w->_places[view] = [p retain];
	}
	return p;
}

/* The view whose words are read while its song plays: the screen stays on for it. Main thread. */
static HD2LyricsView *reader;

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
	_now = _from = _to = -1;
	_sizes = plain_sizes;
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
	[c addObserver:self selector:@selector(active) name:UIApplicationDidBecomeActiveNotification object:nil];
	[c addObserver:self selector:@selector(resign) name:UIApplicationWillResignActiveNotification object:nil];
	return self;
}

- (void)forget
{
	[self rest];
	[self clear];
	_lines = NULL;
	_count = 0;
	[_words release];
	_words = nil;
	_now = -1;
	++_job;
	_timed = _byHand = NO;
	[self keep];
}

/* no line is seen, their labels wait for the next ones */
- (void)clear
{
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(fill) object:nil];
	for (UILabel *l in [_shown allValues]) {
		[l.layer removeAllAnimations];
		[l removeFromSuperview];
		[_spare addObject:l];
	}
	[_shown removeAllObjects];
	[_places release];
	_places = nil;
	_top = NULL;
	_from = _to = -1;
	_more = NO;
}

/* The screen does not switch itself off while words are on it and their song plays: only then. Pause, the end, another page, a call, the
 * lock key or the app going away give the normal time back; so does silence from the player (setTime: comes at least once a second). */
- (void)keep
{
	UIApplication *app = [UIApplication sharedApplication];
	BOOL want = self.window && _count && _playing && !_off && app.applicationState == UIApplicationStateActive;
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(silent) object:nil];
	if (want) {
		[self performSelector:@selector(silent) withObject:nil afterDelay:6 inModes:[NSArray arrayWithObject:NSRunLoopCommonModes]];
		reader = self;
	} else if (reader == self) reader = nil;
	else return;
	if (app.idleTimerDisabled != (reader != nil)) {
		app.idleTimerDisabled = reader != nil;
		NSLog(@"HD2Lyrics: the screen %@", reader ? @"stays on" : @"may switch itself off again");
	}
}

- (void)silent { _playing = NO; [self keep]; }

- (void)resign
{
	[self rest];
	_off = YES;
	[self keep];
}

- (void)active
{
	_off = NO;
	[self wake];
	[self keep];
}

- (void)dealloc
{
	[[NSNotificationCenter defaultCenter] removeObserver:self];
	_scroll.delegate = nil;
	_playing = NO;
	[self forget];
	[_song release]; [_ground release]; [_cover release]; [_edge[0] release]; [_edge[1] release]; [_none release];
	[_scroll release]; [_font release]; [_shown release]; [_spare release];
	[super dealloc];
}

- (void)large
{
	_large = YES;
	[_font release];
	_font = [[UIFont boldSystemFontOfSize:WIDE_START[0][0]] retain];
	_none.font = _font;
	_none.contentScaleFactor = 1;
	self.backgroundColor = [UIColor clearColor];
}

+ (BOOL)knows:(NSString *)path { return path && [HD2Words of:path]->_count > 0; }

+ (void)prepare:(NSString *)path
{
	if (!path) return;
	dispatch_async(words_line(), ^{
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		HD2Words *w = [HD2Words of:path];
		if (w->_count) {
			(void)places_for(w, NO, WIDE_UPRIGHT);
			(void)places_for(w, YES, WIDE_LARGE);
		}
		[pool release];
	});
}

+ (void)keepOnly:(NSString *)path and:(NSString *)other
{
	pthread_mutex_lock(&kept_lock);
	for (int i = (int)[kept count] - 1; i >= 0; --i) {
		NSString *p = ((HD2Words *)[kept objectAtIndex:(NSUInteger)i])->_path;
		if (![p isEqualToString:path] && ![p isEqualToString:other]) [kept removeObjectAtIndex:(NSUInteger)i];
	}
	pthread_mutex_unlock(&kept_lock);
}

- (BOOL)hasLyrics { return _count > 0; }

- (void)setSong:(NSString *)path
{
	if (path && [path isEqualToString:_song]) return;
#ifdef MEASURE
	_began = CACurrentMediaTime();
#endif
	[self forget];
	[_song release];
	_song = [path copy];
	_at = 0;
	_playing = NO;
	HD2Words *w = path ? [HD2Words known:path] : nil;
	if (w || !path) { [self take:w]; return; }
	_none.hidden = _scroll.hidden = _edge[0].hidden = _edge[1].hidden = YES;       /* not known yet: nothing is said before it is */
	const int job = _job;
	__block HD2LyricsView *me = [self retain];                      /* held and let go on the main thread only */
	NSString *of = _song;
	dispatch_async(words_line(), ^{
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		HD2Words *came = [[HD2Words of:of] retain];
		[pool release];
		dispatch_async(dispatch_get_main_queue(), ^{
			if (job == me->_job) [me take:came];
			[came release];
			[me release];
		});
	});
}

- (void)take:(HD2Words *)w
{
	[_words release];
	_words = [w retain];
	_lines = w ? w->_lines : NULL;
	_count = w ? w->_count : 0;
	_timed = w && w->_timed;
	_none.hidden = _count > 0;
	_scroll.hidden = _edge[0].hidden = _edge[1].hidden = !_count;
	_size = CGSizeZero;
	[self setNeedsLayout];
	[self keep];
#ifdef MEASURE
	NSLog(@"HD2Measure words: %d lines taken, %d ms after the song came", _count, (int)((CACurrentMediaTime() - _began) * 1000));
#endif
}

- (void)setCover:(UIImage *)image
{
	if (image == _cover) return;
	[_cover release];
	_cover = [image retain];
	_grounded = NO;
	[self setNeedsLayout];
}

/* ---- places ---- */

/* one opaque picture, half the points are enough behind words */
- (void)ground:(CGSize)s
{
	_grounded = YES;
	CGSize c = _cover.size;
	if (c.width < 1 || c.height < 1) { _ground.image = nil; return; }
	c.height *= 0.9f;                                               /* a point of this screen is 1.5 x 1.667 pixels */
	CGFloat by = MIN(s.width / c.width, s.height / c.height);
	CGRect r = CGRectMake((s.width - c.width * by) / 2, (s.height - c.height * by) / 2, c.width * by, c.height * by);
	UIGraphicsBeginImageContextWithOptions(s, YES, 0.5f);
	[[UIColor blackColor] set];
	UIRectFill(self.bounds);
	[_cover drawInRect:r blendMode:kCGBlendModeNormal alpha:0.3f];
	_ground.image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
}

- (void)layoutSubviews
{
	[super layoutSubviews];
	CGSize s = self.bounds.size;
	if (s.width < 80 || s.height < 60) return;
	BOOL same = CGSizeEqualToSize(s, _size);
	if (!same) _ground.frame = self.bounds;
	if (!_grounded || !CGSizeEqualToSize(s, _groundSize)) { _groundSize = s; [self ground:s]; }
	if (same) return;
	_size = s;
	_none.frame = CGRectMake(0, s.height / 2 - 20, s.width, 40);
	_edge[0].frame = CGRectMake(0, 0, s.width, EDGE);
	_edge[1].frame = CGRectMake(0, s.height - EDGE, s.width, EDGE);
	if (!_count) return;
	[self clear];
	const CGFloat wide = s.width - 2 * SIDE;
	const BOOL large = _large;
	HD2Places *p = [_words placesIfKnown:large wide:wide];
	if (p) { [self stand:p]; return; }
	/* The heights of all lines are measured beside the main thread. The view is held and let go on the main thread only. */
	const int job = ++_job;
	HD2Words *w = _words;
	__block HD2LyricsView *me = [self retain];
	dispatch_async(words_line(), ^{
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		HD2Places *made = [places_for(w, large, wide) retain];
		[pool release];
		dispatch_async(dispatch_get_main_queue(), ^{
			if (made && job == me->_job) [me stand:made];   /* not another song or another size since then */
			[made release];
			[me release];
		});
	});
}

- (void)stand:(HD2Places *)p
{
	[_places release];
	_places = [p retain];
	_top = p->_top;
	_sizes = p->_sizes;
	if (_large && _timed) {
		[_font release];
		_font = [[UIFont boldSystemFontOfSize:_sizes.at[0][0]] retain];
	}
	CGSize s = _size;
	_scroll.frame = self.bounds;
	_scroll.contentInset = _timed ? UIEdgeInsetsMake(s.height * 0.4f, 0, s.height * 0.5f, 0) : UIEdgeInsetsMake(EDGE, 0, EDGE, 0);
	_scroll.contentSize = CGSizeMake(s.width, _top[_count]);
#ifdef MEASURE
	double filling = CACurrentMediaTime();
#endif
	[self look:NO];
	[self follow:NO];
	[self fill];
#ifdef MEASURE
	NSLog(@"HD2Measure words: seen %d ms after the song came, labels %d ms on the main thread, large %d", (int)((CACurrentMediaTime() - _began) * 1000), (int)((CACurrentMediaTime() - filling) * 1000), _large);
#endif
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

/* Labels for what can be seen at once, then for one screen more on both sides, a few at a time, so that a move finds its lines there. */
- (void)fill
{
	CGFloat y = _scroll.contentOffset.y, h = _scroll.bounds.size.height;
	if (!_top || h <= 0) return;
	int from = [self rowAt:y - h], to = [self rowAt:y + 2 * h], first = [self rowAt:y], last = [self rowAt:y + h], room = 3;
	if (from == _from && to == _to && !_more) return;
	_from = from;
	_to = to;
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
	_more = NO;
	for (int k = first; k <= to + first - from; ++k) {              /* the seen ones, those below them, those above them */
		int i = k <= to ? k : first - (k - to);
		if ([self labelOf:i]) continue;
		if ((i < first || i > last) && --room < 0) { _more = YES; break; }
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
			if (_large) l.contentScaleFactor = 1;
		}
		l.transform = CGAffineTransformIdentity;
		l.frame = CGRectMake(SIDE, _top[i] + gap, _size.width - 2 * SIDE, _top[i + 1] - _top[i] - 2 * gap);
		NSString *t = [NSString stringWithUTF8String:_lines[i].text];
		NSAttributedString *a = _timed ? together(t, _sizes) : nil;
		if (a) l.attributedText = a;
		else {                                                  /* a label that had such a text before keeps its looks otherwise */
			l.attributedText = nil;
			l.font = _font;
			l.textColor = [UIColor whiteColor];
			l.textAlignment = NSTextAlignmentCenter;
			l.lineBreakMode = NSLineBreakByWordWrapping;
			l.text = t;
		}
		[self light:l on:!_timed || i == _now];
		[_scroll addSubview:l];
		[_shown setObject:l forKey:[NSNumber numberWithInt:i]];
		[l release];
	}
	[UIView setAnimationsEnabled:moving];
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(fill) object:nil];
	if (_more) [self performSelector:@selector(fill) withObject:nil afterDelay:0.03 inModes:[NSArray arrayWithObject:NSRunLoopCommonModes]];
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
	[self keep];
}

- (void)didMoveToWindow
{
	[super didMoveToWindow];
	if (self.window) [self wake];
	else [self rest];
	[self keep];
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
