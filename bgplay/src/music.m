/* Music for the HD2: Songs list and Now Playing in the iOS 6 look.
 * Runs as the executable of /Applications/Music~iphone.app (its icon, name and
 * background-audio right stay). Plays every mp3/m4a/aac/wav/caf file in
 * the Songs places below with AVAudioPlayer; title, artist and cover come from the file. */
#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <MediaPlayer/MediaPlayer.h>

@interface NSObject (Celestial)
+ (id)sharedAVSystemController;
- (BOOL)setAttribute:(id)value forKey:(NSString *)key error:(NSError **)error;
@end

@interface Song : NSObject {
@public
	NSString *_path, *_title, *_artist;
	double _length;
}
@end
@implementation Song
- (void)dealloc { [_path release]; [_title release]; [_artist release]; [super dealloc]; }
@end

static Song *SongAt(NSString *path) {
	Song *s = [[[Song alloc] init] autorelease];
	s->_path = [path copy];
	AudioFileID file = 0;
	if (AudioFileOpenURL((CFURLRef)[NSURL fileURLWithPath:path], kAudioFileReadPermission, 0, &file) == 0) {
		CFDictionaryRef info = 0;
		UInt32 size = sizeof(info);
		if (AudioFileGetProperty(file, kAudioFilePropertyInfoDictionary, &size, &info) == 0 && info) {
			s->_title = [[(NSDictionary *)info objectForKey:@"title"] copy];
			s->_artist = [[(NSDictionary *)info objectForKey:@"artist"] copy];
			CFRelease(info);
		}
		size = sizeof(s->_length);
		AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &s->_length);
		AudioFileClose(file);
	}
	if (![s->_title length]) { [s->_title release]; s->_title = [[[path lastPathComponent] stringByDeletingPathExtension] copy]; }
	return s;
}
/* Cover picture of an ID3v2.3/2.4 tag. */
static UIImage *CoverOf(NSString *path) {
	NSData *data = [NSData dataWithContentsOfFile:path options:NSDataReadingMappedIfSafe error:NULL];
	const unsigned char *b = [data bytes];
	unsigned n = [data length];
	if (n < 20 || b[0] != 'I' || b[1] != 'D' || b[2] != '3' || b[3] < 3) return nil;
	unsigned end = 10 + (b[6] << 21 | b[7] << 14 | b[8] << 7 | b[9]), at = 10;
	if (end > n) end = n;
	while (at + 10 < end && b[at]) {
		const unsigned char *h = b + at;
		unsigned size = b[3] == 4 ? (unsigned)(h[4] << 21 | h[5] << 14 | h[6] << 7 | h[7]) : (unsigned)(h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7]);
		if (size > end - at - 10) break;
		if (h[0] == 'A' && h[1] == 'P' && h[2] == 'I' && h[3] == 'C') {
			for (unsigned i = 0; i + 4 < size && i < 400; i++) {      /* the picture starts at its own signature */
				const unsigned char *p = h + 10 + i;
				if ((p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff) || (p[0] == 0x89 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G'))
					return [UIImage imageWithData:[NSData dataWithBytes:p length:size - i]];
			}
		}
		at += 10 + size;
	}
	return nil;
}
static NSString *Clock(double seconds) {
	int t = seconds > 0 ? (int)seconds : 0;
	return [NSString stringWithFormat:@"%d:%02d", t / 60, t % 60];
}

static MPMediaItemArtwork *ArtworkOf(NSString *path) {
	UIImage *image = CoverOf(path);
	CGSize size = image.size;
	if (size.width < 1 || size.height < 1) return nil;
	float by = 320 / MAX(size.width, size.height);
	if (by < 1) {
		CGRect r = CGRectMake(0, 0, floorf(size.width * by), floorf(size.height * by));
		UIGraphicsBeginImageContextWithOptions(r.size, YES, 1);
		[image drawInRect:r];
		image = UIGraphicsGetImageFromCurrentImageContext();
		UIGraphicsEndImageContext();
	}
	return image ? [[[MPMediaItemArtwork alloc] initWithImage:image] autorelease] : nil;
}

/* ---- the player, one for the app ---- */
static NSMutableArray *songs;
static int current = -1;
static AVAudioPlayer *player;
static NSString *const PlayerChanged = @"HD2PlayerChanged";

@interface Engine : NSObject <AVAudioPlayerDelegate>
- (void)begin;
- (void)remember;
@end
static Engine *engine;
static MPMediaItemArtwork *artwork;
static int artworkOf = -1;
static double startAt;                  /* seconds, for the next open: only */
static NSString *const LastSong = @"HD2LastSong", *const LastTime = @"HD2LastTime";
static UIBackgroundTaskIdentifier holding;
static BOOL PlayNow(NSURL *url) {       /* what mediaremoted opens when play is pressed and no app plays */
	return [[url scheme] isEqualToString:@"music"] && [[url host] caseInsensitiveCompare:@"playImmediately"] == NSOrderedSame;
}
@implementation Engine
- (void)remember {
	if (current < 0 || !player) return;
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	[d setObject:((Song *)[songs objectAtIndex:current])->_path forKey:LastSong];
	[d setDouble:player.currentTime forKey:LastTime];
	[d synchronize];
}
/* Play from outside: go on where it stopped, else the last song at its place, else the first song. No songs: nothing. */
- (void)begin {
	if (player) { if (!player.playing) [self toggle]; return; }
	if (![songs count]) return;
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	NSString *last = [d stringForKey:LastSong];
	int index = 0;
	for (int i = 0; last && i < (int)[songs count]; i++)
		if ([((Song *)[songs objectAtIndex:i])->_path isEqualToString:last]) { index = i; startAt = [d doubleForKey:LastTime]; break; }
	NSLog(@"HD2Music begins with song %d at %d s", index + 1, (int)startAt);
	[self open:index];
}
/* What the app switcher tray, the lock screen and a Bluetooth headset show. */
- (void)tell {
	if (current < 0 || !player) return;
	Song *s = [songs objectAtIndex:current];
	if (artworkOf != current) {
		artworkOf = current;
		[artwork release];
		artwork = [ArtworkOf(s->_path) retain];
	}
	NSMutableDictionary *d = [NSMutableDictionary dictionary];
	[d setObject:s->_title forKey:MPMediaItemPropertyTitle];
	if ([s->_artist length]) [d setObject:s->_artist forKey:MPMediaItemPropertyArtist];
	if (artwork) [d setObject:artwork forKey:MPMediaItemPropertyArtwork];
	[d setObject:[NSNumber numberWithDouble:player.duration] forKey:MPMediaItemPropertyPlaybackDuration];
	[d setObject:[NSNumber numberWithDouble:player.currentTime] forKey:MPNowPlayingInfoPropertyElapsedPlaybackTime];
	[d setObject:[NSNumber numberWithFloat:player.playing ? 1 : 0] forKey:MPNowPlayingInfoPropertyPlaybackRate];
	[d setObject:[NSNumber numberWithInt:current] forKey:MPNowPlayingInfoPropertyPlaybackQueueIndex];
	[d setObject:[NSNumber numberWithInt:(int)[songs count]] forKey:MPNowPlayingInfoPropertyPlaybackQueueCount];
	[MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = d;
}
- (void)obey:(UIEvent *)event {
	if (event.type != UIEventTypeRemoteControl) return;
	if (!player) {
		if ((int)event.subtype == UIEventSubtypeRemoteControlPlay || (int)event.subtype == UIEventSubtypeRemoteControlTogglePlayPause) [self begin];
		return;
	}
	NSLog(@"HD2Music remote command %d", (int)event.subtype);
	switch ((int)event.subtype) {
	case UIEventSubtypeRemoteControlPlay: if (!player.playing) [self toggle]; break;
	case UIEventSubtypeRemoteControlPause: case UIEventSubtypeRemoteControlStop: if (player.playing) [self toggle]; break;
	case UIEventSubtypeRemoteControlTogglePlayPause: [self toggle]; break;
	case UIEventSubtypeRemoteControlNextTrack: [self next]; break;
	case UIEventSubtypeRemoteControlPreviousTrack: [self previous]; break;
	}
}
- (void)open:(int)index {
	if (index < 0 || index >= (int)[songs count]) return;
	player.delegate = nil;
	[player stop];
	[player release];
	current = index;
	Song *s = [songs objectAtIndex:index];
	NSError *error = nil;
	[[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryPlayback error:NULL];
	[[AVAudioSession sharedInstance] setActive:YES error:NULL];
	player = [[AVAudioPlayer alloc] initWithContentsOfURL:[NSURL fileURLWithPath:s->_path] error:&error];
	player.delegate = self;
	if (startAt > 0 && startAt < player.duration - 1) player.currentTime = startAt;
	startAt = 0;
	[[UIApplication sharedApplication] beginReceivingRemoteControlEvents];
	BOOL ok = [player play];
	NSLog(@"HD2Music open %@ player=%d playing=%d error=%@", s->_title, player != nil, ok, error);
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
- (void)toggle {
	if (player.playing) [player pause]; else [player play];
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
/* As on an iPhone: pulling out the headphones (or losing a Bluetooth headset) pauses, the loudspeaker does not go on. */
- (void)routeChanged:(NSNotification *)n {
	if ([[[n userInfo] objectForKey:AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] == AVAudioSessionRouteChangeReasonOldDeviceUnavailable)
		[self performSelectorOnMainThread:@selector(hush) withObject:nil waitUntilDone:NO];
}
- (void)hush {
	if (!player.playing) return;
	[player pause];
	NSLog(@"HD2Music paused: the output is gone");
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
- (void)next { [self open:(current + 1) % (int)[songs count]]; }
- (void)previous {
	if (player.currentTime > 3 || [songs count] < 2) { player.currentTime = 0; [self tell]; }
	else [self open:(current + (int)[songs count] - 1) % (int)[songs count]];
}
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)p successfully:(BOOL)ok {
	(void)p; (void)ok;
	if (current + 1 < (int)[songs count]) [self open:current + 1];
	else { player.currentTime = 0; [[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil]; }
}
- (void)audioPlayerBeginInterruption:(AVAudioPlayer *)p {
	(void)p;
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
- (void)audioPlayerEndInterruption:(AVAudioPlayer *)p withOptions:(NSUInteger)flags {
	(void)flags;
	[p play];
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
@end

/* ---- drawn controls ---- */
enum { SignPrevious, SignPlay, SignPause, SignNext, SignNote };
static void Triangle(CGContextRef c, float x0, float x1, float mid, float half) {
	CGContextMoveToPoint(c, x0, mid - half);
	CGContextAddLineToPoint(c, x1, mid);
	CGContextAddLineToPoint(c, x0, mid + half);
	CGContextClosePath(c);
	CGContextFillPath(c);
}
static UIImage *Sign(int kind) {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(40, 32), NO, 0);
	CGContextRef c = UIGraphicsGetCurrentContext();
	[[UIColor whiteColor] set];
	if (kind == SignPlay) Triangle(c, 9, 33, 16, 13);
	else if (kind == SignPause) { CGContextFillRect(c, CGRectMake(10, 4, 7, 24)); CGContextFillRect(c, CGRectMake(23, 4, 7, 24)); }
	else if (kind == SignNext) { Triangle(c, 5, 19, 16, 9); Triangle(c, 19, 33, 16, 9); CGContextFillRect(c, CGRectMake(33, 7, 3, 18)); }
	else { Triangle(c, 35, 21, 16, 9); Triangle(c, 21, 7, 16, 9); CGContextFillRect(c, CGRectMake(4, 7, 3, 18)); }
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}
/* The grey note Apple shows for songs without a cover. */
static UIImage *NoteCover(void) {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(320, 320), YES, 0);
	CGContextRef c = UIGraphicsGetCurrentContext();
	CGFloat parts[8] = { 0.97f, 0.97f, 0.98f, 1, 0.80f, 0.82f, 0.85f, 1 };
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGGradientRef g = CGGradientCreateWithColorComponents(space, parts, NULL, 2);
	CGContextDrawLinearGradient(c, g, CGPointZero, CGPointMake(0, 320), 0);
	CGGradientRelease(g);
	CGColorSpaceRelease(space);
	[[UIColor colorWithRed:0.62f green:0.65f blue:0.70f alpha:1] set];
	CGContextFillEllipseInRect(c, CGRectMake(92, 196, 52, 40));
	CGContextFillEllipseInRect(c, CGRectMake(180, 176, 52, 40));
	CGContextFillRect(c, CGRectMake(132, 92, 12, 126));
	CGContextFillRect(c, CGRectMake(220, 72, 12, 126));
	CGContextMoveToPoint(c, 132, 92); CGContextAddLineToPoint(c, 232, 70); CGContextAddLineToPoint(c, 232, 102); CGContextAddLineToPoint(c, 132, 124);
	CGContextClosePath(c); CGContextFillPath(c);
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}

/* ---- Now Playing ---- */
@interface NowPlaying : UIViewController {
	UIImageView *_cover;
	UILabel *_artist, *_title, *_count, *_past, *_left;
	UISlider *_place;
	UIButton *_play;
	NSTimer *_timer;
	int _shown;
	BOOL _dragging;
}
@end
@implementation NowPlaying
- (UILabel *)label:(CGRect)frame size:(float)size color:(UIColor *)color in:(UIView *)view {
	UILabel *l = [[[UILabel alloc] initWithFrame:frame] autorelease];
	l.backgroundColor = [UIColor clearColor];
	l.font = [UIFont boldSystemFontOfSize:size];
	l.textColor = color;
	l.textAlignment = NSTextAlignmentCenter;
	[view addSubview:l];
	return l;
}
- (UIButton *)button:(int)sign x:(float)x action:(SEL)action in:(UIView *)view {
	UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
	b.frame = CGRectMake(x, 2, 80, 48);
	b.showsTouchWhenHighlighted = YES;
	[b setImage:Sign(sign) forState:UIControlStateNormal];
	[b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
	[view addSubview:b];
	return b;
}
- (UIView *)bar:(CGRect)frame in:(UIView *)view mask:(UIViewAutoresizing)mask {
	UIView *bar = [[[UIView alloc] initWithFrame:frame] autorelease];
	bar.backgroundColor = [UIColor colorWithWhite:0 alpha:0.72f];
	bar.autoresizingMask = mask;
	[view addSubview:bar];
	return bar;
}
- (void)loadView {
	CGRect r = [UIScreen mainScreen].applicationFrame;
	float w = r.size.width, h = r.size.height - 44;
	UIView *v = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, w, h)] autorelease];
	v.backgroundColor = [UIColor blackColor];
	self.view = v;
	_cover = [[UIImageView alloc] initWithFrame:CGRectMake(0, 0, w, h)];
	_cover.contentMode = UIViewContentModeScaleAspectFit;
	_cover.autoresizingMask = UIViewAutoresizingFlexibleHeight;
	[v addSubview:_cover];

	UIView *top = [self bar:CGRectMake(0, 0, w, 54) in:v mask:UIViewAutoresizingNone];
	UIColor *grey = [UIColor colorWithWhite:0.75f alpha:1];
	_past = [[self label:CGRectMake(4, 22, 44, 20) size:12 color:[UIColor whiteColor] in:top] retain];
	_left = [[self label:CGRectMake(w - 48, 22, 44, 20) size:12 color:[UIColor whiteColor] in:top] retain];
	_count = [[self label:CGRectMake(60, 2, w - 120, 16) size:12 color:grey in:top] retain];
	_place = [[UISlider alloc] initWithFrame:CGRectMake(50, 21, w - 100, 23)];
	[_place addTarget:self action:@selector(hold) forControlEvents:UIControlEventTouchDown];
	[_place addTarget:self action:@selector(seek) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
	[_place addTarget:self action:@selector(tick) forControlEvents:UIControlEventValueChanged];
	[top addSubview:_place];

	UIView *low = [self bar:CGRectMake(0, h - 96, w, 96) in:v mask:UIViewAutoresizingFlexibleTopMargin];
	[self button:SignPrevious x:w / 2 - 125 action:@selector(previous) in:low];
	_play = [[self button:SignPause x:w / 2 - 40 action:@selector(toggle) in:low] retain];
	[self button:SignNext x:w / 2 + 45 action:@selector(next) in:low];
	MPVolumeView *volume = [[[MPVolumeView alloc] initWithFrame:CGRectMake(28, 60, w - 56, 23)] autorelease];
	[low addSubview:volume];

	UIView *names = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, 200, 44)] autorelease];
	_artist = [[self label:CGRectMake(0, 4, 200, 16) size:12 color:grey in:names] retain];
	_title = [[self label:CGRectMake(0, 20, 200, 18) size:14 color:[UIColor whiteColor] in:names] retain];
	self.navigationItem.titleView = names;
	_shown = -1;
}
- (void)show {
	if (current < 0) return;
	Song *s = [songs objectAtIndex:current];
	if (_shown != current) {
		_shown = current;
		UIImage *image = CoverOf(s->_path);
		_cover.image = image ? image : NoteCover();
		_title.text = s->_title;
		_artist.text = s->_artist;
		_count.text = [NSString stringWithFormat:@"%d of %d", current + 1, (int)[songs count]];
	}
	[_play setImage:Sign(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal];
	[self tick];
}
- (void)tick {
	double length = player.duration;
	double at = _dragging ? _place.value * length : player.currentTime;
	if (!_dragging) _place.value = length > 0 ? at / length : 0;
	_past.text = Clock(at);
	_left.text = [@"-" stringByAppendingString:Clock(length - at)];
}
- (void)hold { _dragging = YES; }
- (void)seek { player.currentTime = _place.value * player.duration; _dragging = NO; [self tick]; [engine tell]; }
- (void)toggle { [engine toggle]; }
- (void)next { [engine next]; }
- (void)previous { [engine previous]; [self tick]; }
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(show) name:PlayerChanged object:nil];
	_timer = [NSTimer scheduledTimerWithTimeInterval:0.5 target:self selector:@selector(tick) userInfo:nil repeats:YES];
	[self show];
}
- (void)viewWillDisappear:(BOOL)animated {
	[super viewWillDisappear:animated];
	[_timer invalidate];
	_timer = nil;
	[[NSNotificationCenter defaultCenter] removeObserver:self];
}
@end

/* ---- Songs ---- */
@interface SongList : UITableViewController {
	NowPlaying *_now;
}
@end
@implementation SongList
- (void)viewDidLoad {
	[super viewDidLoad];
	self.title = @"Songs";
	self.tableView.rowHeight = 55;
	_now = [[NowPlaying alloc] init];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(changed) name:PlayerChanged object:nil];
	if (player) [self changed];
}
- (void)changed {
	if (!self.navigationItem.rightBarButtonItem)
		self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithTitle:@"Now Playing" style:UIBarButtonItemStyleBordered
		                                                                          target:self action:@selector(openNow)] autorelease];
	[self.tableView reloadData];
}
- (void)openNow {
	if (self.navigationController.topViewController == self) [self.navigationController pushViewController:_now animated:YES];
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section { (void)t; (void)section; return [songs count] ? [songs count] : 3; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"song"];
	if (!cell) cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"song"] autorelease];
	if (![songs count]) {
		cell.textLabel.text = path.row == 2 ? @"No Songs" : nil;
		cell.textLabel.textColor = [UIColor grayColor];
		cell.textLabel.textAlignment = NSTextAlignmentCenter;
		cell.selectionStyle = UITableViewCellSelectionStyleNone;
		return cell;
	}
	Song *s = [songs objectAtIndex:path.row];
	cell.textLabel.text = s->_title;
	cell.detailTextLabel.text = [s->_artist length] ? s->_artist : Clock(s->_length);
	cell.accessoryType = path.row == current ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone;
	return cell;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
	[t deselectRowAtIndexPath:path animated:YES];
	if (![songs count]) return;
	if (path.row != current || !player) [engine open:path.row];
	else if (!player.playing) [engine toggle];
	[self openNow];
}
@end

@interface MusicDelegate : UIResponder <UIApplicationDelegate> {
	UIWindow *_window;
}
@end
@implementation MusicDelegate
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
	(void)options;
	application.statusBarStyle = UIStatusBarStyleBlackOpaque;
	engine = [[Engine alloc] init];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(tell) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(remember) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(routeChanged:) name:AVAudioSessionRouteChangeNotification object:nil];
	/* As Apple's Music says it to mediaserverd: without it no app may begin a song in the background unless it was the last one to play. */
	NSError *refused = nil;
	[[NSClassFromString(@"AVSystemController") sharedAVSystemController] setAttribute:[NSNumber numberWithBool:YES]
	                                                                          forKey:@"AVSystemController_IAmTheiPodAppAttribute" error:&refused];
	if (refused) NSLog(@"HD2Music is not the iPod app: %@", refused);
	[application beginReceivingRemoteControlEvents];
	songs = [[NSMutableArray alloc] init];
	NSArray *places = [NSArray arrayWithObjects:[[NSBundle mainBundle] bundlePath], @"/private/var/mobile/Media/Music", nil];
	NSArray *kinds = [NSArray arrayWithObjects:@"mp3", @"m4a", @"aac", @"wav", @"caf", @"aif", @"aiff", nil];
	for (NSString *place in places)
		for (NSString *name in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:place error:NULL])
			if ([kinds containsObject:[[name pathExtension] lowercaseString]]) [songs addObject:SongAt([place stringByAppendingPathComponent:name])];
	_window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
	SongList *list = [[[SongList alloc] initWithStyle:UITableViewStylePlain] autorelease];
	UINavigationController *nav = [[[UINavigationController alloc] initWithRootViewController:list] autorelease];
	nav.navigationBar.barStyle = UIBarStyleBlack;
	_window.rootViewController = nav;
	[_window makeKeyAndVisible];
	return YES;
}
- (void)remoteControlReceivedWithEvent:(UIEvent *)event { [engine obey:event]; }
- (BOOL)application:(UIApplication *)application openURL:(NSURL *)url sourceApplication:(NSString *)from annotation:(id)note {
	(void)application; (void)from; (void)note;
	NSLog(@"HD2Music opens %@", url);
	if (PlayNow(url) && [songs count]) {
		/* Between SpringBoard's own hold on a starting app and mediaremoted's there is a gap: the app counts as suspended for a
		   moment and mediaserverd stops the song that has just begun. Ten seconds of our own go over it. */
		if (!holding) {
			holding = [application beginBackgroundTaskWithExpirationHandler:nil];
			[self performSelector:@selector(letGo:) withObject:application afterDelay:10];
		}
		[engine begin];
	}
	return YES;
}
- (void)letGo:(UIApplication *)application { [application endBackgroundTask:holding]; holding = 0; }
- (void)applicationDidEnterBackground:(UIApplication *)application { (void)application; [engine remember]; }
- (void)applicationWillTerminate:(UIApplication *)application { (void)application; [engine remember]; }
- (UIWindow *)window { return _window; }
- (void)setWindow:(UIWindow *)window { (void)window; }
@end

int main(int argc, char **argv) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	int r = UIApplicationMain(argc, argv, nil, @"MusicDelegate");
	[pool release];
	return r;
}
