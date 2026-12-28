/* leo-music.dylib: what our Music app had and Apple's does not, inside Apple's own program (loaded by one LC_LOAD_DYLIB, build.py):
 *  - new songs: /usr/sbin/leo-music looks for them when Music opens and when it comes back to the front, beside the app, never at boot;
 *  - words: Apple's own lyrics page (tap the cover) also shows a .lrc file beside the song, and with times it runs with the song.
 * Everything else is Apple's. If a class or method is not there, that part stays Apple's. No ARC. */
#include "../../../lyrics/lyrics.m"
#import <MediaPlayer/MediaPlayer.h>
#import <objc/runtime.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/wait.h>

@interface NSObject (HD2MusicInside)
- (MPMediaItem *)mediaItem;
- (double)currentTime;
- (BOOL)isPlaying;
- (void)_reloadDisplayableTextViewForItem:(id)item animate:(BOOL)animate;
- (NSString *)displayableText;
+ (id)sharedInstance;
- (id)item;
- (void)setItem:(id)item;
- (id)currentItem;
- (id)query;
- (int)indexOfSelectedCover;
- (void)clearWeakReferencesToObject:(id)object;
- (id)coverFlowView:(id)view requestFlipLayerAtIndex:(unsigned)index;
- (id)_updatePropertiesOfBacksideViewWithCoverIndex:(unsigned)index;
- (void)coverFlowView:(id)view selectionDidChange:(unsigned)index;
- (void)coverFlowViewFlipDidEnd:(id)view;
- (void)_finishedTransitionToCoverFlow;
- (void)_reloadForChangeFromItem:(id)from toItem:(id)to;
- (void)_flipFromViewController:(id)from toViewController:(id)to withType:(id)type;
@end
extern NSString *const MPMediaItemPropertyFilePath;

/* ---- new songs ---- */

/* A changed library may make Music drop the song that plays. leo-music asks before it, whoever started it; the answer is whether a song plays. */
extern uint32_t notify_register_check(const char *, int *), notify_set_state(int, uint64_t);
extern uint32_t notify_register_dispatch(const char *, int *, dispatch_queue_t, void (^)(int));
static void answer(void)
{
	static int ask = -1, state = -1;
	if (notify_register_check("org.htcleo.music.playing", &state)) return;
	(void)notify_register_dispatch("org.htcleo.music.ask", &ask, dispatch_get_main_queue(), ^(int t) {
		Class one = NSClassFromString(@"MPAVController");
		if ([one respondsToSelector:@selector(sharedInstance)] && [[one sharedInstance] isPlaying]) (void)notify_set_state(state, 1);
	});
}

static void songs(void)
{
	words_forget();                                         /* a .lrc may have come since the last time */
	static dispatch_queue_t line;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ line = dispatch_queue_create("org.htcleo.music", NULL); });
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC), line, ^{      /* the first picture of Music comes first */
		extern char **environ;
		char *arguments[] = { (char *)"/usr/sbin/leo-music", 0 };
		int pid = 0, status = 0, bad = posix_spawn(&pid, arguments[0], 0, 0, arguments, environ);
		if (!bad) (void)waitpid(pid, &status, 0);
		NSLog(@"HD2Music: leo-music started=%d status=%x", !bad, status);
	});
}

/* ---- words ---- */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static NSString *file_of(id item)
{
	NSString *p = [item respondsToSelector:@selector(mediaItem)] ? [[item mediaItem] valueForProperty:MPMediaItemPropertyFilePath] : nil;
	return [p isKindOfClass:[NSString class]] && [p hasPrefix:@"/"] ? p : nil;
}

/* what Apple's text page shows: the words without the times */
static NSString *plain_words(NSString *text)
{
	const char *u = [text UTF8String];
	hd2_lyr_line *lines = NULL;
	int n = u ? hd2_lyr_parse(u, strlen(u), &lines) : 0;
	NSMutableString *all = [NSMutableString string];
	for (int i = 0; i < n; ++i) {
		NSString *l = [NSString stringWithUTF8String:lines[i].text];
		if (l) { [all appendString:l]; [all appendString:@"\n"]; }
	}
	hd2_lyr_free(lines, n);
	if (n || !u) return all;
	char *p = hd2_lyr_plain(u, strlen(u));
	NSString *out = p ? [NSString stringWithUTF8String:p] : nil;
	free(p);
	return out;
}

static id (*apple_text)(id, SEL);
static id text(id self, SEL s)
{
	static NSString *song, *words;
	NSString *path = file_of(self), *found = nil;
	if (path) {
		pthread_mutex_lock(&lock);
		if (![path isEqualToString:song]) {
			NSString *w = plain_words(words_from(path, 0));
			[song release];
			[words release];
			song = [path copy];
			words = [w copy];
		}
		found = [[words retain] autorelease];
		pthread_mutex_unlock(&lock);
	}
	if ([found length]) return found;
	NSString *apple = apple_text(self, s);
	return [apple isKindOfClass:[NSString class]] && [apple rangeOfString:@"["].length ? plain_words(apple) : apple;
}

/* the running words; they lie on Apple's text page, so that they come, fade and go with it */
@interface HD2RunningWords : HD2LyricsView {
@public
	id _player;                                             /* MPAVController */
	NSTimer *_beat;
}
- (void)tell;
@end
@implementation HD2RunningWords
- (void)tell { [self setTime:[_player currentTime] playing:[_player isPlaying]]; }
- (id)initWithFrame:(CGRect)frame
{
	if (!(self = [super initWithFrame:frame])) return nil;
	NSNotificationCenter *c = [NSNotificationCenter defaultCenter];         /* taken off again by HD2LyricsView's dealloc */
	[c addObserver:self selector:@selector(beat) name:UIApplicationDidBecomeActiveNotification object:nil];
	[c addObserver:self selector:@selector(quiet) name:UIApplicationWillResignActiveNotification object:nil];
	return self;
}
- (void)didMoveToWindow
{
	[super didMoveToWindow];
	[self quiet];
	if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive) [self beat];
}
- (void)quiet { [_beat invalidate]; _beat = nil; }
/* The player is asked twice a second while the words are seen, never behind another app or with the screen off. */
- (void)beat
{
	[self quiet];                                           /* the timer keeps this view: it lives only while the view is in a window */
	if (!self.window) return;
	[self tell];
	_beat = [NSTimer scheduledTimerWithTimeInterval:0.5 target:self selector:@selector(tell) userInfo:nil repeats:YES];
}
- (void)dealloc { [_player release]; [super dealloc]; }
@end

static BOOL runs(NSString *path)                                /* words with times? */
{
	NSString *t = words_from(path, 0);
	if (![t length]) t = words_from(path, 1);
	const char *u = [t UTF8String];
	hd2_lyr_line *lines = NULL;
	int n = u ? hd2_lyr_parse(u, strlen(u), &lines) : 0;
	hd2_lyr_free(lines, n);
	return n > 0;
}

static id inside(id object, const char *name)
{
	Ivar v = object ? class_getInstanceVariable(object_getClass(object), name) : NULL;
	return v ? object_getIvar(object, v) : nil;
}

static void (*apple_page)(id, SEL, id, BOOL);
static void page(id self, SEL s, id item, BOOL animate)
{
	apple_page(self, s, item, animate);
	UIView *sheet = inside(self, "_displayableTextView");
	if (![sheet isKindOfClass:[UIView class]]) return;
	UIView *apple = inside(sheet, "_scrollView");
	HD2RunningWords *words = nil;
	for (UIView *v in sheet.subviews)
		if ([v isKindOfClass:[HD2RunningWords class]]) words = (HD2RunningWords *)v;
	NSString *path = file_of(item);
	if (!path || !sheet.superview || !runs(path)) {
		[words removeFromSuperview];
		apple.hidden = NO;
		return;
	}
	if (!words) {
		words = [[[HD2RunningWords alloc] initWithFrame:sheet.bounds] autorelease];
		words.backgroundColor = [UIColor clearColor];           /* Apple's dark cover stays behind the words */
		words.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
		words->_player = [inside(self, "_player") retain];
	}
	apple.hidden = YES;
	[words setSong:path];
	[sheet addSubview:words];
	[words tell];
}

static void *change(const char *name, SEL selector, void *mine)
{
	Method m = class_getInstanceMethod(objc_getClass(name), selector);
	if (!m) { NSLog(@"HD2Music: %s %s is not there", name, sel_getName(selector)); return NULL; }
	return (void *)method_setImplementation(m, (IMP)mine);
}

/* ---- the other side is ready before the flip ----
 * Apple makes the back (list, cover, database question) between the tap and the first picture of the flip. Here that work is done while nothing
 * moves; Apple's own code then finds it finished: _flip takes the controller in _preFlipController, and a second setItem: with the same item does
 * nothing. During the flip both sides are one picture each. Length, curve and look are Apple's. */

static void draw(CALayer *l)                                    /* lays out and draws a tree that is not on the screen yet */
{
	if (l.hidden) return;
	[l layoutIfNeeded];
	[l displayIfNeeded];
	for (CALayer *k in [NSArray arrayWithArray:l.sublayers]) draw(k);
}

static void as_picture(CALayer *l, BOOL on)
{
	l.rasterizationScale = [UIScreen mainScreen].scale;
	l.shouldRasterize = on;
}

static BOOL at_rest(void)
{
	UIApplication *a = [UIApplication sharedApplication];
	return a.applicationState == UIApplicationStateActive && ![a isIgnoringInteractionEvents];
}

static id page_on;                                              /* Now Playing while it is seen; not retained */
static CALayer *moving[2];

static int *state_of(id flow)
{
	Ivar v = class_getInstanceVariable(object_getClass(flow), "_state");
	return v ? (int *)(void *)((char *)flow + ivar_getOffset(v)) : NULL;
}

static id (*apple_back)(id, SEL, id, unsigned);

@interface HD2Ready : NSObject
@end
@implementation HD2Ready
+ (void)page:(id)page
{
	if (page != page_on || moving[0] || !at_rest()) return;
	id seen = inside(page, "_mainController"), other = inside(page, "_preFlipController"), item = [(NSObject *)page item];
	UIView *room = inside(page, "_transitionView");
	Class front = objc_getClass("IUNowPlayingAlbumFrontViewController"), back = objc_getClass("IUNowPlayingAlbumBackViewController");
	Class wanted = [seen isKindOfClass:front] ? back : [seen isKindOfClass:back] ? front : Nil;
	if (!wanted || !item || !room) return;
	if (![other isKindOfClass:wanted]) {
		id made = [[wanted alloc] init];
		if (!made) return;
		object_setIvar(page, class_getInstanceVariable(object_getClass(page), "_preFlipController"), made);
		[other release];
		other = made;
	}
	[(UINavigationController *)other setDelegate:page];     /* the same steps as in _flip */
	[other setItem:item];
	UIView *v = [(UIViewController *)other view];
	v.frame = room.bounds;
	draw(v.layer);
	[other clearWeakReferencesToObject:page];               /* _flip sets the delegate again */
#ifdef WATCH
	NSLog(@"HD2Watch: %@ ready before the flip", [other class]);
#endif
}
+ (void)cover:(id)flow
{
	int *state = state_of(flow), before = state ? *state : 0;
	UIView *view = inside(flow, "_coverFlowView");
	if (!at_rest() || (before & 0xff) != 0x20 || inside(flow, "_flipView")) return;     /* shown, not turned, nothing moves */
	if (!view.window || view.hidden) return;                /* the landscape player lies over it */
	int index = [view indexOfSelectedCover];
	if (index < 0) return;
	CALayer *l = apple_back(flow, @selector(coverFlowView:requestFlipLayerAtIndex:), view, (unsigned)index);
	*state = before;                                        /* no flip has begun */
	draw(l);
#ifdef WATCH
	NSLog(@"HD2Watch: back of cover %d ready before the flip", index);
#endif
}
@end

static void later(SEL what, id whom, double seconds)            /* default run loop mode: never while a finger scrolls */
{
	if (!whom) return;
	[NSObject cancelPreviousPerformRequestsWithTarget:[HD2Ready class] selector:what object:whom];
	[HD2Ready performSelector:what withObject:whom afterDelay:seconds];
}

static void still(void)
{
	for (int i = 0; i < 2; ++i) { as_picture(moving[i], NO); [moving[i] release]; moving[i] = nil; }
}

static void (*apple_appear)(id, SEL, BOOL);
static void appear(id self, SEL s, BOOL animated) { apple_appear(self, s, animated); page_on = self; later(@selector(page:), self, 0.6); }

static void (*apple_leave)(id, SEL, BOOL);
static void leave(id self, SEL s, BOOL animated)
{
	if (page_on == self) page_on = nil;
	[NSObject cancelPreviousPerformRequestsWithTarget:[HD2Ready class] selector:@selector(page:) object:self];
	apple_leave(self, s, animated);
}

static void (*apple_other)(id, SEL, id, id);
static void other_song(id self, SEL s, id from, id to) { apple_other(self, s, from, to); if (self == page_on) later(@selector(page:), self, 0.6); }

static void (*apple_flip)(id, SEL, id, id, id);
static void flip(id self, SEL s, id from, id to, id type)
{
	still();
	moving[0] = [[(UIViewController *)from view].layer retain];
	moving[1] = [[(UIViewController *)to view].layer retain];
	draw(moving[1]);
	for (int i = 0; i < 2; ++i) as_picture(moving[i], YES);
	apple_flip(self, s, from, to, type);
}

static void (*apple_stop)(id, SEL, id, BOOL);
static void stop(id self, SEL s, id animation, BOOL finished)
{
	apple_stop(self, s, animation, finished);
	still();
	later(@selector(page:), page_on, 0.6);
}

static void (*apple_chosen)(id, SEL, id, unsigned);
static void chosen(id self, SEL s, id view, unsigned index) { apple_chosen(self, s, view, index); later(@selector(cover:), self, 0.4); }

static void (*apple_shown)(id, SEL);
static void shown(id self, SEL s) { apple_shown(self, s); later(@selector(cover:), self, 0.4); }

/* The questions about this cover were answered in cover: above. Asked again only if the cover, the library, the song or the back is another one. */
static id (*apple_properties)(id, SEL, unsigned);
static id properties(id self, SEL s, unsigned index)
{
	static id query, now, answer;
	static unsigned known;
	id q = [self query], n = [[NSClassFromString(@"MPAVController") sharedInstance] currentItem], back = inside(self, "_backsideViewController");
	if (answer && back && inside(back, "_customQuery") && index == known && q == query && n == now) return [[answer retain] autorelease];
	id a = apple_properties(self, s, index);
	[q retain]; [n retain]; [a retain];
	[query release]; [now release]; [answer release];
	query = q; now = n; answer = a;
	known = index;
	return a;
}

static id back_layer(id self, SEL s, id view, unsigned index)
{
	[NSObject cancelPreviousPerformRequestsWithTarget:[HD2Ready class] selector:@selector(cover:) object:self];
	CALayer *l = apple_back(self, s, view, index);
	still();
	moving[0] = [l retain];
	draw(l);
	as_picture(l, YES);
	return l;
}

static void (*apple_turned)(id, SEL, id);
static void turned(id self, SEL s, id view) { still(); apple_turned(self, s, view); later(@selector(cover:), self, 0.4); }

static void *change(const char *name, SEL selector, void *mine);
static void ready_begin(void)
{
	const char *page = "IUNowPlayingPortraitViewController", *flow = "IUMusicCoverFlowController";
	if ((apple_stop = change(page, @selector(animationDidStop:finished:), (void *)stop)) &&
	    (apple_flip = change(page, @selector(_flipFromViewController:toViewController:withType:), (void *)flip)) &&
	    (apple_leave = change(page, @selector(viewWillDisappear:), (void *)leave)) &&
	    (apple_other = change(page, @selector(_reloadForChangeFromItem:toItem:), (void *)other_song)))
		apple_appear = change(page, @selector(viewDidAppear:), (void *)appear);
	if ((apple_turned = change(flow, @selector(coverFlowViewFlipDidEnd:), (void *)turned)) &&
	    (apple_back = change(flow, @selector(coverFlowView:requestFlipLayerAtIndex:), (void *)back_layer)) &&
	    (apple_properties = change(flow, @selector(_updatePropertiesOfBacksideViewWithCoverIndex:), (void *)properties)) &&
	    (apple_shown = change(flow, @selector(_finishedTransitionToCoverFlow), (void *)shown)))
		apple_chosen = change(flow, @selector(coverFlowView:selectionDidChange:), (void *)chosen);
	[[NSNotificationCenter defaultCenter] addObserverForName:UIApplicationDidBecomeActiveNotification object:nil queue:nil
		usingBlock:^(NSNotification *n) { (void)n; later(@selector(page:), page_on, 0.6); }];
}

#ifdef WATCH
/* emulator only (build.py watch): what Music sees, on the console */
static void watch(void)
{
	NSLog(@"HD2Watch: library in, asking main thread later");
	for (int k = 0; k < 40; ++k)
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (3 + 10LL * k) * NSEC_PER_SEC), dispatch_get_global_queue(0, 0), ^{
			__block BOOL answered = NO;
			dispatch_async(dispatch_get_main_queue(), ^{
				answered = YES;
				UIWindow *w = [[UIApplication sharedApplication] keyWindow];
				UIViewController *c = w.rootViewController;
				if ([c isKindOfClass:[UITabBarController class]]) c = [(UITabBarController *)c selectedViewController];
				if ([c isKindOfClass:[UINavigationController class]]) c = [(UINavigationController *)c topViewController];
				Class one = NSClassFromString(@"MPAVController");
				id player = [one respondsToSelector:@selector(sharedInstance)] ? [one performSelector:@selector(sharedInstance)] : nil;
				UIApplication *app = [UIApplication sharedApplication];
				NSLog(@"HD2Watch: %ds player=%@ playing=%d time=%.1f app=%d left=%.0f", 3 + 10 * k, [player class], player ? [player isPlaying] : -1,
				      player ? [player currentTime] : -1.0, (int)app.applicationState, app.backgroundTimeRemaining);
				NSLog(@"HD2Watch: %ds window=%@ top=%@ modal=%@ songs=%u albums=%u", 3 + 10 * k, [w class], [c class], [c.modalViewController class],
				      (unsigned)[[[MPMediaQuery songsQuery] items] count], (unsigned)[[[MPMediaQuery albumsQuery] collections] count]);
			});
			sleep(6);
			if (!answered) NSLog(@"HD2Watch: %ds main thread does not answer", 3 + 10 * k);
		});
}
#endif

#include "../../../music-landscape/src/landscape.m"

/* Preparing a new or broken library, Apple's MusicLibrary deletes the songs under iTunes_Control/Music that it does not list yet. Not here. */
static void no_tidying(id self, SEL s) { (void)self; (void)s; NSLog(@"HD2Music: tidying of files left out"); }

__attribute__((constructor)) static void begin(void)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
#ifdef WATCH
	watch();
#endif
	answer();
	(void)change("ML3MusicLibrary", sel_registerName("removeOrphanedTracks"), (void *)no_tidying);
	apple_text = change("MPMediaQueryNowPlayingItem", @selector(displayableText), (void *)text);
	if (apple_text) apple_page = change("IUPortraitInfoOverlay", @selector(_reloadDisplayableTextViewForItem:animate:), (void *)page);
	ready_begin();
	landscape_begin();
	for (NSString *when in [NSArray arrayWithObjects:UIApplicationDidFinishLaunchingNotification, UIApplicationWillEnterForegroundNotification, nil])
		[[NSNotificationCenter defaultCenter] addObserverForName:when object:nil queue:nil usingBlock:^(NSNotification *n) { (void)n; songs(); }];
	[pool release];
}
