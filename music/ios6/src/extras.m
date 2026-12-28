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
@end
extern NSString *const MPMediaItemPropertyFilePath;

/* ---- new songs ---- */

static void songs(void)
{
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
			NSString *w = plain_words(beside(path));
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
- (void)didMoveToWindow
{
	[super didMoveToWindow];
	[_beat invalidate];                                     /* the timer keeps this view: it lives only while the view is in a window */
	_beat = nil;
	if (!self.window) return;
	[self tell];
	_beat = [NSTimer scheduledTimerWithTimeInterval:0.5 target:self selector:@selector(tell) userInfo:nil repeats:YES];
}
- (void)dealloc { [_player release]; [super dealloc]; }
@end

static BOOL runs(NSString *path)                                /* words with times? */
{
	NSString *t = beside(path);
	if (![t length]) t = in_tag(path);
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
				NSLog(@"HD2Watch: %ds window=%@ top=%@ modal=%@ songs=%u albums=%u", 3 + 10 * k, [w class], [c class], [c.modalViewController class],
				      (unsigned)[[[MPMediaQuery songsQuery] items] count], (unsigned)[[[MPMediaQuery albumsQuery] collections] count]);
			});
			sleep(6);
			if (!answered) NSLog(@"HD2Watch: %ds main thread does not answer", 3 + 10 * k);
		});
}
#endif

__attribute__((constructor)) static void begin(void)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
#ifdef WATCH
	watch();
#endif
	apple_text = change("MPMediaQueryNowPlayingItem", @selector(displayableText), (void *)text);
	if (apple_text) apple_page = change("IUPortraitInfoOverlay", @selector(_reloadDisplayableTextViewForItem:animate:), (void *)page);
	for (NSString *when in [NSArray arrayWithObjects:UIApplicationDidFinishLaunchingNotification, UIApplicationWillEnterForegroundNotification, nil])
		[[NSNotificationCenter defaultCenter] addObserverForName:when object:nil queue:nil usingBlock:^(NSNotification *n) { (void)n; songs(); }];
	[pool release];
}
