/* Music for the HD2, version 2: lists, Now Playing, Cover Flow and the large player on its side, in the iOS 6 look. Apple's pictures, words and controls are
 * taken from the phone's own iPodUI and MediaPlayer while it runs; nothing of them is in this file.
 * Runs as the executable of /Applications/Music~iphone.app (its icon, name and
 * background-audio right stay). Plays every mp3/m4a/aac/wav/caf file in
 * the Songs places below with AVAudioPlayer; title, artist and cover come from the file. */
#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <MediaPlayer/MediaPlayer.h>
#import <QuartzCore/QuartzCore.h>
#import <ImageIO/ImageIO.h>
#import "lyrics.h"
#include <fcntl.h>
#include <notify.h>
#include <unistd.h>
#ifdef MEASURE
#include "measure.inc"
#endif

@interface NSObject (Celestial)
+ (id)sharedAVSystemController;
- (BOOL)setAttribute:(id)value forKey:(NSString *)key error:(NSError **)error;
@end

@interface Song : NSObject {
@public
	NSString *_path, *_title, *_artist, *_album, *_genre, *_composer;
	int _track;
	double _length;
}
@end
@implementation Song
- (void)dealloc { [_path release]; [_title release]; [_artist release]; [_album release]; [_genre release]; [_composer release]; [super dealloc]; }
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
			s->_album = [[(NSDictionary *)info objectForKey:@"album"] copy];
			s->_track = [[(NSDictionary *)info objectForKey:@"track number"] intValue];
			s->_genre = [[(NSDictionary *)info objectForKey:@"genre"] copy];
			s->_composer = [[(NSDictionary *)info objectForKey:@"composer"] copy];
			CFRelease(info);
		}
		size = sizeof(s->_length);
		AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &s->_length);
		AudioFileClose(file);
	}
	if (![s->_title length]) { [s->_title release]; s->_title = [[[path lastPathComponent] stringByDeletingPathExtension] copy]; }
	return s;
}
/* What was read of the songs last time, in a preferences file of its own: opening every song of a big collection takes seconds, a look at size and date does not.
 * Path -> size, date, title, artist, album, genre, composer, track, length. */
#define INDEX CFSTR("org.htcleo.music.index")
static NSArray *IndexRow(Song *s, NSNumber *size, NSNumber *date) {
	return [NSArray arrayWithObjects:size, date, s->_title, s->_artist ? s->_artist : @"", s->_album ? s->_album : @"", s->_genre ? s->_genre : @"",
	        s->_composer ? s->_composer : @"", [NSNumber numberWithInt:s->_track], [NSNumber numberWithDouble:s->_length], nil];
}
static Song *FromIndex(NSString *path, NSArray *row, NSNumber *size, NSNumber *date) {
	if (![row isKindOfClass:[NSArray class]] || [row count] != 9 || ![[row objectAtIndex:0] isEqual:size] || ![[row objectAtIndex:1] isEqual:date]) return nil;
	NSString *word[5];
	for (int i = 0; i < 5; i++) {
		word[i] = [row objectAtIndex:i + 2];
		if (![word[i] isKindOfClass:[NSString class]]) return nil;
		if (i && ![word[i] length]) word[i] = nil;
	}
	Song *s = [[[Song alloc] init] autorelease];
	s->_path = [path copy];
	s->_title = [word[0] copy]; s->_artist = [word[1] copy]; s->_album = [word[2] copy]; s->_genre = [word[3] copy]; s->_composer = [word[4] copy];
	s->_track = [[row objectAtIndex:7] intValue];
	s->_length = [[row objectAtIndex:8] doubleValue];
	return s;
}
static unsigned Big(const unsigned char *b) { return (unsigned)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
/* Cover picture of an M4A file: moov, udta, meta, ilst, covr, data. */
static NSData *AtomCover(const unsigned char *b, unsigned n) {
	static const char way[6][5] = { "moov", "udta", "meta", "ilst", "covr", "data" };
	for (int step = 0; step < 6; step++) {
		BOOL found = NO;
		while (n >= 8) {
			unsigned size = Big(b), head = 8;
			if (size == 1 && n >= 16 && !Big(b + 8)) { size = Big(b + 12); head = 16; }
			else if (size == 0) size = n;
			if (size < head || size > n) return nil;
			if (memcmp(b + 4, way[step], 4) == 0) {
				if (step == 2) head += 4;
				if (step == 5) head += 8;
				if (size <= head) return nil;
				b += head; n = size - head;
				found = YES;
				break;
			}
			b += size; n -= size;
		}
		if (!found) return nil;
	}
	return [NSData dataWithBytes:b length:n];
}
/* Cover picture of an ID3v2.3/2.4 tag, or of an M4A file. */
static NSData *CoverData(NSString *path) {
	NSData *data = [NSData dataWithContentsOfFile:path options:NSDataReadingMappedIfSafe error:NULL];
	const unsigned char *b = [data bytes];
	unsigned n = [data length];
	if (n >= 20 && memcmp(b + 4, "ftyp", 4) == 0) return AtomCover(b, n);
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
					return [NSData dataWithBytes:p length:size - i];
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

static UIImage *SmallCover(NSString *path, int side);
static MPMediaItemArtwork *ArtworkOf(UIImage *image) {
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
static NSArray *songs;                  /* put there once, when all are read; never changed after that */
static BOOL reading = YES;              /* until then: no list, no cache of a list, and play waits */
static BOOL wanted;                     /* play was asked for meanwhile */
static NSArray *songSections;           /* the Songs list, already in its letters */
static NSString *const SongsCame = @"HD2SongsCame";
static int current = -1;
static AVAudioPlayer *player;
static NSString *const PlayerChanged = @"HD2PlayerChanged";

/* ---- the playing order: places in songs. Shuffle keeps the order it came from. ---- */
static NSArray *source;                 /* what was chosen: all songs, an album, an artist, a playlist */
static NSMutableArray *queue;           /* as it is played */
static BOOL shuffled;
static int again;                       /* repeat: 0 off, 1 all, 2 this song */
static BOOL Queued(NSArray *tracks) { return source && [source isEqualToArray:tracks]; }
static void Mix(void) {                 /* the song that plays stays the first one */
	[queue release];
	queue = [source mutableCopy];
	if (!shuffled) return;
	int n = [queue count];
	for (int i = n - 1; i > 0; i--) [queue exchangeObjectAtIndex:i withObjectAtIndex:arc4random_uniform(i + 1)];
	NSUInteger at = [queue indexOfObject:[NSNumber numberWithInt:current]];
	if (at != NSNotFound) [queue exchangeObjectAtIndex:0 withObjectAtIndex:at];
}
static int Place(void) {
	NSUInteger at = [queue indexOfObject:[NSNumber numberWithInt:current]];
	return at == NSNotFound ? 0 : (int)at;
}
static int Step(int by) {
	int n = [queue count];
	return n ? [[queue objectAtIndex:((Place() + by) % n + n) % n] intValue] : current;
}
static void Order(NSArray *tracks) {
	NSArray *old = source;
	source = [tracks copy];
	[old release];
	Mix();
}
static NSArray *Everything(void) {
	NSMutableArray *all = [NSMutableArray array];
	for (int i = 0; i < (int)[songs count]; i++) [all addObject:[NSNumber numberWithInt:i]];
	return all;
}
static void SetShuffle(BOOL on) {
	shuffled = on;
	[[NSUserDefaults standardUserDefaults] setBool:on forKey:@"HD2Shuffle"];
	if (source) Mix();
}
static void SetAgain(int how) { again = how; [[NSUserDefaults standardUserDefaults] setInteger:how forKey:@"HD2Repeat"]; }

@interface Engine : NSObject <AVAudioPlayerDelegate>
- (void)play:(NSArray *)tracks at:(int)place;
- (void)begin;
- (void)remember;
- (void)scan:(int)way;
- (void)rest;
- (void)hold;
- (void)letGo;
- (void)askLong:(BOOL)on;
@end
static Engine *engine;
static NSString *const Scanned = @"HD2Scanned";
static BOOL flowCovers;                 /* Cover Flow or the player on its side lies over the pages */
/* It comes or goes: said to the pages, and to SpringBoard, which takes its floating button away meanwhile (state: our pid and 1, or 0). */
static NSString *const FlowGoes = @"HD2FlowGoes", *const FlowComes = @"HD2FlowComes";
@interface UIApplication (AppleTurns)                    /* what Apple's Cover Flow calls, and the same without the message to SpringBoard */
- (void)setStatusBarOrientation:(UIInterfaceOrientation)way animation:(int)how duration:(double)seconds;
- (void)setStatusBarOrientation:(UIInterfaceOrientation)way animationParameters:(id)how notifySpringBoardAndFence:(BOOL)tell;
@end
@interface NSObject (AppleVolume)                       /* MPVolumeHUDController */
+ (id)sharedInstance;
- (void)pushContext;
- (void)popContext;
@end
/* SpringBoard shows the volume the way the front app lies, so it has to know that this page lies on its side. When Music has left the front
 * already it is not told any more: another app may stand there. */
static void Lies(UIInterfaceOrientation way) {
	static UIInterfaceOrientation told = UIInterfaceOrientationPortrait;
	UIApplication *app = [UIApplication sharedApplication];
	if (app.applicationState == UIApplicationStateBackground) {
		if (app.statusBarOrientation != way) [app setStatusBarOrientation:way animationParameters:nil notifySpringBoardAndFence:NO];
		return;
	}
	if (told == way && app.statusBarOrientation == way) return;
	told = way;
	[app setStatusBarOrientation:way animation:0 duration:0];
}
static void Cover(BOOL on) {
	static int told = -1;
	if (flowCovers == on) return;
	flowCovers = on;
	/* As Apple's Cover Flow: the volume slider of the page below does not count while it is covered, so the volume keys show their picture. */
	id volume = [NSClassFromString(@"MPVolumeHUDController") sharedInstance];
	if (on) [volume pushContext];
	else [volume popContext];
	[[NSNotificationCenter defaultCenter] postNotificationName:on ? FlowComes : FlowGoes object:nil];
	if (told < 0 && notify_register_check("org.htcleo.music.landscape", &told)) { told = -1; return; }
	notify_set_state(told, on ? ((uint64_t)getpid() << 8 | 1) : 0);
	notify_post("org.htcleo.music.landscape");
}
static BOOL asleep;                     /* behind another app or a dark screen */
static NSString *songAsked;             /* file name from a link, while the songs are still being read */
static int scanWay;                     /* a held button: -1 back, 1 on, 0 none */
static int scanLevel;
static double scanAt, scanLook;         /* when this level began, when it moved last */
static NSTimer *scanTimer;
/* The previous and next buttons: held for 0.75 s they scan, as Apple's MPButton does; then leaving them is no tap. */
@interface ScanButton : UIButton { @public int _way; BOOL _held; }
@end
@implementation ScanButton
- (void)held { _held = YES; [engine scan:_way]; }
- (void)left {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(held) object:nil];
	if (_held) [engine rest];
}
- (BOOL)beginTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event {
	[self left];
	_held = NO;
	[self performSelector:@selector(held) withObject:nil afterDelay:0.75];
	return [super beginTrackingWithTouch:touch withEvent:event];
}
- (void)endTrackingWithTouch:(UITouch *)touch withEvent:(UIEvent *)event { [self left]; [super endTrackingWithTouch:touch withEvent:event]; }
- (void)cancelTrackingWithEvent:(UIEvent *)event { [self left]; [super cancelTrackingWithEvent:event]; }
- (void)willMoveToWindow:(UIWindow *)window { if (!window) [self left]; [super willMoveToWindow:window]; }
- (void)sendAction:(SEL)action to:(id)target forEvent:(UIEvent *)event { if (!_held) [super sendAction:action to:target forEvent:event]; }
@end
static UIButton *TransportButton(SEL action) {
	int way = action == @selector(next) ? 1 : action == @selector(previous) ? -1 : 0;
	if (!way) return [UIButton buttonWithType:UIButtonTypeCustom];
	ScanButton *b = [ScanButton buttonWithType:UIButtonTypeCustom];
	b->_way = way;
	return b;
}
static MPMediaItemArtwork *artwork;
static int artworkOf = -1;
static UIImage *cover;                  /* of song artworkOf, 480 pixels; nil and coverCame = it has none */
static BOOL coverCame;
static NSString *const CoverCame = @"HD2CoverCame";
static dispatch_queue_t Beside(void) {
	static dispatch_queue_t line;
	if (!line) line = dispatch_queue_create("org.htcleo.beside", NULL);
	return line;
}
/* What can wait: rows of a list, the cover of the next song. Behind everything else, so that neither the finger nor the song that plays waits for it. */
static dispatch_queue_t Late(void) {
	static dispatch_queue_t line;
	if (!line) {
		line = dispatch_queue_create("org.htcleo.late", NULL);
		dispatch_set_target_queue(line, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0));
	}
	return line;
}
enum { ArtSide = 480 };                 /* pixels: a cover is unpacked once to this size, everything else is drawn from it */
static void LandFetch(NSString *path);
static void LandWarm(void);
static NSString *PathOf(int song);
static double startAt;                  /* seconds, for the next open: only */
static NSString *const LastSong = @"HD2LastSong", *const LastTime = @"HD2LastTime";
static UIBackgroundTaskIdentifier holding;      /* the app counts as running, not as suspended, as long as a song plays */
static BOOL broken;                     /* interrupted by a call or an alarm, not paused by hand */
static BOOL PlayNow(NSURL *url) {       /* what mediaremoted opens when play is pressed and no app plays */
	return [[url scheme] isEqualToString:@"music"] && [[url host] caseInsensitiveCompare:@"playImmediately"] == NSOrderedSame;
}
@implementation Engine
/* In front or not, mediaserverd lets no suspended app begin a song, and between two songs nothing else holds this one. As Apple's Music
   (unboundedTaskCompletion): a task from the first song on, gone ten seconds after the music has stopped, so that the phone sleeps. */
- (void)hold {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(letGo) object:nil];
	if (!holding) holding = [[UIApplication sharedApplication] beginBackgroundTaskWithExpirationHandler:^{ [self drop]; }];
}
- (void)drop {
	UIBackgroundTaskIdentifier was = holding;
	holding = 0;
	if (was) [[UIApplication sharedApplication] endBackgroundTask:was];
}
- (void)letGo {
	if (reading) [self performSelector:_cmd withObject:nil afterDelay:5];
	else if (!player.playing) [self drop];
}
/* While a song plays a longer sound buffer is asked for, so that a short stop of the sound service is not heard (the plug-in then keeps 8192 frames
 * ready). One second after the music has stopped the usual size of iOS is asked for again: games and key clicks stay as they are. */
static BOOL longAsked;
- (void)askLong:(BOOL)on {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(askShort) object:nil];
	if (longAsked == on) return;
	longAsked = on;
	NSError *error = nil;
	BOOL ok = [[AVAudioSession sharedInstance] setPreferredIOBufferDuration:on ? 0.085 : 1024 / 44100.0 error:&error];
	NSLog(@"HD2Music sound buffer: %@ asked, answer %d %@", on ? @"85 ms" : @"23 ms", ok, error);
	[self performSelector:@selector(granted) withObject:nil afterDelay:2];
}
- (void)askShort { if (!player.playing) [self askLong:NO]; }
- (void)granted {
	AVAudioSession *s = [AVAudioSession sharedInstance];
	NSLog(@"HD2Music sound buffer: wanted %d ms, granted %d ms at %d Hz, playing %d", (int)(s.preferredIOBufferDuration * 1000 + 0.5), (int)(s.IOBufferDuration * 1000 + 0.5), (int)s.sampleRate, player.playing);
}
- (void)held {                          /* at every PlayerChanged */
	if (player.playing) { broken = NO; [self hold]; [self ahead]; return; }
	if (longAsked) {
		[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(askShort) object:nil];
		[self performSelector:@selector(askShort) withObject:nil afterDelay:1];
	}
	if (!holding) return;
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(letGo) object:nil];
	[self performSelector:@selector(letGo) withObject:nil afterDelay:broken ? 600 : 10];
}
- (void)remember {
	if (current < 0 || !player) return;
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	[d setObject:((Song *)[songs objectAtIndex:current])->_path forKey:LastSong];
	[d setDouble:player.currentTime forKey:LastTime];
	/* A write keeps the card busy, and the song and an app that opens wait for it: while a song plays the place is written 20 seconds later. */
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(write) object:nil];
	if (player.playing) [self performSelector:@selector(write) withObject:nil afterDelay:20];
	else if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive) [self write];
	else [d synchronize];
}
- (void)write { dispatch_async(Late(), ^{ [[NSUserDefaults standardUserDefaults] synchronize]; }); }
/* A little of the song, 2.5 MB (a minute and more), is read ahead of the place that plays, so that the player does not wait for the card while another
 * app opens. It lies in the file cache of the system, which may take it back at any time; Music keeps nothing. Looked at every 15 s while a song
 * plays. After a memory warning no more until the next song. */
static BOOL aheadOff, aheadBusy;
static int aheadOf = -1;
static long long aheadTo;               /* read up to here */
- (void)lowMemory { aheadOff = YES; }
- (void)ahead {
	enum { Piece = 64 << 10, Window = 5 << 19 };
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ahead) object:nil];
	if (aheadOff || !player.playing || current < 0 || player.duration < 1) return;
	[self performSelector:@selector(ahead) withObject:nil afterDelay:15];
	if (aheadBusy) return;
	aheadBusy = YES;
	const int index = current;
	const double part = MIN(1, player.currentTime / player.duration);
	const long long done = aheadOf == index ? aheadTo : 0;
	NSString *path = PathOf(index);
	dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{
		int file = open([path fileSystemRepresentation], O_RDONLY);
		char *hand = file < 0 ? NULL : malloc(Piece);
		long long all = file < 0 ? 0 : lseek(file, 0, SEEK_END), here = (long long)(all * part), to = MIN(all, here + Window);
		long long at = done >= here && done <= to ? done : here;        /* the finger went to another place: from there */
		while (hand && at < to && current == index && !aheadOff) {
			ssize_t n = pread(file, hand, Piece, at);
			if (n <= 0) break;
			at += n;
			usleep(40000);
		}
		free(hand);
		if (file >= 0) close(file);
		dispatch_async(dispatch_get_main_queue(), ^{
			aheadBusy = NO;
			aheadOf = index;
			aheadTo = at;
			if (current != index) [self ahead];
		});
	});
}
/* Play from outside: go on where it stopped, else the last song at its place, else the first song. No songs: nothing. */
- (void)begin {
	if (player) { if (!player.playing) [self toggle]; return; }
	if (reading) { wanted = YES; return; }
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
		[cover release];
		artwork = nil;
		cover = nil;
		coverCame = NO;
		int index = current, after = Step(1);
		NSString *path = s->_path, *next = after == current ? nil : ((Song *)[songs objectAtIndex:after])->_path;
		BOOL seen = [UIApplication sharedApplication].applicationState != UIApplicationStateBackground;
		if (seen) [HD2LyricsView prepare:path];
		dispatch_async(seen ? Beside() : Late(), ^{             /* unseen: behind everything else, only the lock screen wants it */
			if (artworkOf != index) return;
			NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
			UIImage *image = SmallCover(path, ArtSide);
			dispatch_async(dispatch_get_main_queue(), ^{    /* the page first, the small one for the lock screen after it */
				if (artworkOf != index || coverCame) return;
				cover = [image retain];
				coverCame = YES;
				[[NSNotificationCenter defaultCenter] postNotificationName:CoverCame object:nil];
			});
			if (seen) LandFetch(path);              /* so the player on its side is there when the phone is turned */
			MPMediaItemArtwork *small = ArtworkOf(image);
			if (small) dispatch_async(dispatch_get_main_queue(), ^{
				if (artworkOf != index || artwork) return;
				artwork = [small retain];
				[self tell];
			});
			[pool release];
			if (seen) LandWarm();
		});
		if (next) dispatch_async(Late(), ^{
			NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
			(void)SmallCover(next, ArtSide);
			if (seen) [HD2LyricsView prepare:next];
			[pool release];
		});
	}
	NSMutableDictionary *d = [NSMutableDictionary dictionary];
	[d setObject:s->_title forKey:MPMediaItemPropertyTitle];
	if ([s->_artist length]) [d setObject:s->_artist forKey:MPMediaItemPropertyArtist];
	if (artwork) [d setObject:artwork forKey:MPMediaItemPropertyArtwork];
	[d setObject:[NSNumber numberWithDouble:player.duration] forKey:MPMediaItemPropertyPlaybackDuration];
	[d setObject:[NSNumber numberWithDouble:player.currentTime] forKey:MPNowPlayingInfoPropertyElapsedPlaybackTime];
	[d setObject:[NSNumber numberWithFloat:player.playing ? 1 : 0] forKey:MPNowPlayingInfoPropertyPlaybackRate];
	[d setObject:[NSNumber numberWithInt:Place()] forKey:MPNowPlayingInfoPropertyPlaybackQueueIndex];
	[d setObject:[NSNumber numberWithInt:(int)[queue count]] forKey:MPNowPlayingInfoPropertyPlaybackQueueCount];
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
	case UIEventSubtypeRemoteControlBeginSeekingForward: [self scan:1]; break;
	case UIEventSubtypeRemoteControlBeginSeekingBackward: [self scan:-1]; break;
	case UIEventSubtypeRemoteControlEndSeekingForward: case UIEventSubtypeRemoteControlEndSeekingBackward: [self rest]; break;
	}
}
- (void)open:(int)index {
	if (index < 0 || index >= (int)[songs count]) return;
	[self hold];            /* before the old song goes */
	aheadOff = NO;
	player.delegate = nil;
	[player stop];
	[player release];
	current = index;
	if (![queue containsObject:[NSNumber numberWithInt:index]]) Order(Everything());
	Song *s = [songs objectAtIndex:index];
	NSError *error = nil;
	[[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryPlayback error:NULL];
	[self askLong:YES];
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
- (void)play:(NSArray *)tracks at:(int)place {
	int song = [[tracks objectAtIndex:place] intValue];
	current = song;         /* Mix() keeps it in front */
	Order(tracks);
	[self open:song];
}
- (void)toggle {
	[self rest];
	broken = NO;
	if (player.playing) [player pause]; else { [self hold]; [self askLong:YES]; [player play]; }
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
/* Apple's speeds for a song: 2, 6, 12 and 32 times, the next one after 2.5, 2 and 1.5 seconds. The place in the song moves, the file is only read. */
- (void)scan:(int)way {
	[self rest];
	if (!player) return;
	scanWay = way;
	scanLevel = 0;
	scanAt = scanLook = CACurrentMediaTime();
	scanTimer = [NSTimer scheduledTimerWithTimeInterval:0.25 target:self selector:@selector(scans) userInfo:nil repeats:YES];
}
- (void)scans {
	static const float speed[] = {2, 6, 12, 32}, wait[] = {2.5f, 2, 1.5f};
	double now = CACurrentMediaTime(), went = MIN(now - scanLook, 1), at;
	if (scanLevel < 3 && now - scanAt >= wait[scanLevel]) { scanLevel++; scanAt = now; }
	scanLook = now;
	at = player.currentTime + went * (scanWay * speed[scanLevel] - (player.playing ? 1 : 0));
	player.currentTime = MAX(0, MIN(at, player.duration - 0.2));
	[[NSNotificationCenter defaultCenter] postNotificationName:Scanned object:nil];
}
- (void)rest {
	if (!scanWay) return;
	scanWay = 0;
	[scanTimer invalidate];
	scanTimer = nil;
	[self tell];
}
- (void)next { [self open:Step(1)]; }
- (void)previous {
	if (player.currentTime > 3 || [songs count] < 2) { player.currentTime = 0; [self tell]; }
	else [self open:Step(-1)];
}
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)p successfully:(BOOL)ok {
	(void)p; (void)ok;
	if (again == 2) [self open:current];
	else if (again == 1 || Place() + 1 < (int)[queue count]) [self open:Step(1)];
	else { player.currentTime = 0; [[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil]; }
}
- (void)audioPlayerBeginInterruption:(AVAudioPlayer *)p {
	(void)p;
	broken = YES;
	[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];
}
- (void)audioPlayerEndInterruption:(AVAudioPlayer *)p withOptions:(NSUInteger)flags {
	(void)flags;
	[self askLong:YES];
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
static UIImage *DrawnNote(void) {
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

static UIImage *NoteCover(void) {
	static UIImage *kept;
	@synchronized([Song class]) { if (!kept) kept = [DrawnNote() retain]; }
	return kept;
}

/* Part of music.m (build.py puts it in front of "Now Playing"): albums, the track list, and Cover Flow when the phone lies on its side.
 *
 * The screen has 320 x 480 points on 480 x 800 square pixels: a point is 1.5 pixels wide and 1.667 high. Portrait: a picture that is to look square
 * is drawn 0.9 as high as wide. Cover Flow draws on a canvas of 533 x 320 units of 1.5 x 1.5 pixels, turned by one fixed transform, so everything on
 * it has its right shape and nothing is computed for that while it moves. */
#define GLASS 0.9f

/* ---- Apple's own words and pictures ---- */
static NSBundle *Apple(void) {
	static NSBundle *b;
	if (!b) b = [[NSBundle bundleWithPath:@"/System/Library/PrivateFrameworks/iPodUI.framework"] retain];
	return b;
}
static NSString *T(NSString *key) { return Apple() ? [Apple() localizedStringForKey:key value:key table:@"iPodUI"] : key; }
/* What Apple's files do not have: English, simplified, traditional, Japanese. */
static NSString *Own(NSString *en, NSString *hans, NSString *hant, NSString *ja) {
	NSString *l = [[NSLocale preferredLanguages] count] ? [[NSLocale preferredLanguages] objectAtIndex:0] : @"en";
	if ([l hasPrefix:@"zh-Hant"] || [l hasPrefix:@"zh-TW"] || [l hasPrefix:@"zh-HK"]) return hant;
	return [l hasPrefix:@"zh"] ? hans : [l hasPrefix:@"ja"] ? ja : en;
}
static UIImage *Look(NSString *name) {
	static NSMutableDictionary *seen;
	if (!seen) seen = [[NSMutableDictionary alloc] init];
	UIImage *i = [seen objectForKey:name];
	if (!i && (i = [UIImage imageWithContentsOfFile:[Apple() pathForResource:name ofType:@"png"]])) [seen setObject:i forKey:name];
	return i;
}
static UIImage *Wide(NSString *name, int left) { return [Look(name) stretchableImageWithLeftCapWidth:left topCapHeight:0]; }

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
	if (reading) return [NSArray array];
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
/* A cover, no side longer than this, in the byte order of the screen. The JPEG is asked for at a half, a quarter or an eighth where that is enough
 * (an option of the phone's own ImageIO), so a 1400 x 1400 picture never stands in the memory at its full size. */
static CGContextRef Paper(size_t w, size_t h);
static UIImage *Unpacked(NSData *data, int side) {
#ifdef MEASURE
	double began = CACurrentMediaTime();
#endif
	CGImageSourceRef source = CGImageSourceCreateWithData((CFDataRef)data, NULL);
	if (!source) return nil;
	NSDictionary *about = [(NSDictionary *)CGImageSourceCopyPropertiesAtIndex(source, 0, NULL) autorelease];
	float w = [[about objectForKey:(id)kCGImagePropertyPixelWidth] floatValue], h = [[about objectForKey:(id)kCGImagePropertyPixelHeight] floatValue], most = MAX(w, h);
	int part = 1;
	while (part < 8 && most / (part * 2) >= side) part *= 2;
	NSDictionary *how = [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:part], @"kCGImageSourceSubsampleFactor", (id)kCFBooleanFalse, kCGImageSourceShouldCache, nil];
	CGImageRef raw = w >= 1 && h >= 1 ? CGImageSourceCreateImageAtIndex(source, 0, (CFDictionaryRef)how) : NULL;
	CFRelease(source);
	if (!raw) return nil;
	float by = MIN(1.f, side / most);
	CGRect r = CGRectMake(0, 0, MAX(1.f, roundf(w * by)), MAX(1.f, roundf(h * by)));
	CGContextRef c = Paper((size_t)r.size.width, (size_t)r.size.height);
	UIImage *image = nil;
	if (c) {
		CGContextSetInterpolationQuality(c, kCGInterpolationMedium);
		CGContextDrawImage(c, r, raw);
		CGImageRef made = CGBitmapContextCreateImage(c);
		CGContextRelease(c);
		if (made) image = [UIImage imageWithCGImage:made];
		CGImageRelease(made);
	}
	CGImageRelease(raw);
#ifdef MEASURE
	unpackLast = (int)((CACurrentMediaTime() - began) * 1000);
	unpackMost = MAX(unpackMost, unpackLast);
	unpackCount++;
#endif
	return image;
}
/* The last covers at 480, known by what is in them: the songs of one album have the same picture and unpack it once. @synchronized */
@interface Art : NSObject { @public unsigned long long _mark; UIImage *_image; }
@end
@implementation Art
- (void)dealloc { [_image release]; [super dealloc]; }
@end
static NSMutableArray *arts;                    /* the newest last */
static NSMutableDictionary *artMarks;           /* path -> mark, 0 = has no cover */
static unsigned long long MarkOf(NSData *data) {
	const unsigned char *b = [data bytes];
	size_t n = [data length], some = MIN(n, (size_t)2048), from[3] = { 0, (n - some) / 2, n - some };
	unsigned long long mark = 14695981039346656037ULL ^ n;
	for (int i = 0; i < 3; i++) for (size_t k = 0; k < some; k++) mark = (mark ^ b[from[i] + k]) * 1099511628211ULL;
	return mark ? mark : 1;
}
static UIImage *ArtKnown(unsigned long long mark) {     /* inside of the lock */
	for (Art *a in arts) if (a->_mark == mark) {
		[[a retain] autorelease];
		[arts removeObject:a];
		[arts addObject:a];
		return [[a->_image retain] autorelease];
	}
	return nil;
}
/* At least so large, or as large as the file has it; nil = no cover. Any thread. */
static UIImage *SmallCover(NSString *path, int side) {
	UIImage *image = nil;
	NSNumber *known;
	unsigned long long mark;
	@synchronized([Art class]) {
		known = [[[artMarks objectForKey:path] retain] autorelease];
		if (known) image = ArtKnown([known unsignedLongLongValue]);
	}
	if (image || (known && ![known unsignedLongLongValue])) return image;
	NSData *data = CoverData(path);
	mark = [data length] ? MarkOf(data) : 0;
	@synchronized([Art class]) {
		if (!artMarks) { artMarks = [[NSMutableDictionary alloc] init]; arts = [[NSMutableArray alloc] init]; }
		[artMarks setObject:[NSNumber numberWithUnsignedLongLong:mark] forKey:path];
		if (mark) image = ArtKnown(mark);
	}
	if (image || !mark) return image;
	image = Unpacked(data, side);
	if (image && side == ArtSide) @synchronized([Art class]) {
		Art *a = [[[Art alloc] init] autorelease];
		a->_mark = mark;
		a->_image = [image retain];
		[arts addObject:a];
		while ([arts count] > (asleep ? 2 : 6)) [arts removeObjectAtIndex:0];
	}
	return image;
}

static void Draw(CALayer *l) {
	if (l.hidden) return;
	[l layoutIfNeeded];
	[l displayIfNeeded];
	for (CALayer *k in [NSArray arrayWithArray:l.sublayers]) Draw(k);
}
static void AsPicture(UIView *v, BOOL on) { v.layer.rasterizationScale = [UIScreen mainScreen].scale; v.layer.shouldRasterize = on; }

/* ---- the track list of one album ---- */
/* A track: number, a pair of lines, title, time. Dark = back of a cover (rows of 42, white on dark), light = the page of an album (45, two greys in turn). */
@interface TrackRow : UITableViewCell {
@public
	UILabel *_number, *_name, *_by, *_time;
	UIImageView *_mark;
	CALayer *_edge[4];                      /* pair beside the number, above, below */
	BOOL _dark;
	float _column;
}
- (id)initDark:(BOOL)dark name:(NSString *)name;
- (void)number:(NSString *)number name:(NSString *)name by:(NSString *)by time:(NSString *)time column:(float)column odd:(BOOL)odd;
- (void)playing:(BOOL)on;
@end
@implementation TrackRow
- (UILabel *)label:(float)size bold:(BOOL)bold {
	UILabel *l = [[[UILabel alloc] initWithFrame:CGRectZero] autorelease];
	l.backgroundColor = [UIColor clearColor];
	l.font = bold ? [UIFont boldSystemFontOfSize:size] : [UIFont systemFontOfSize:size];
	l.textColor = _dark ? [UIColor whiteColor] : [UIColor colorWithWhite:0.2588f alpha:1];
	l.highlightedTextColor = [UIColor whiteColor];
	[self.contentView addSubview:l];
	return l;
}
- (id)initDark:(BOOL)dark name:(NSString *)name {
	if ((self = [super initWithStyle:UITableViewCellStyleDefault reuseIdentifier:name])) {
		_dark = dark;
		self.backgroundView = [[[UIView alloc] initWithFrame:CGRectZero] autorelease];
		float size = dark ? 15 : 14;
		_number = [self label:size bold:YES];
		_name = [self label:size bold:YES];
		_by = [self label:12 bold:NO];
		_time = [self label:size bold:YES];
		_number.textAlignment = _time.textAlignment = NSTextAlignmentRight;
		_mark = [[[UIImageView alloc] initWithFrame:CGRectZero] autorelease];
		_mark.contentMode = UIViewContentModeCenter;
		_mark.hidden = YES;
		[self.contentView addSubview:_mark];
		static const float light[4] = { 0.7412f, 0.9608f, 0.9608f, 0.7412f };
		for (int i = 0; i < 4; i++) {
			_edge[i] = [CALayer layer];
			_edge[i].backgroundColor = (dark ? [UIColor colorWithWhite:1 alpha:i & 1 ? 0.1f : 0.15f] : [UIColor colorWithWhite:light[i] alpha:1]).CGColor;
			[self.backgroundView.layer addSublayer:_edge[i]];
		}
		_edge[2].hidden = dark;
	}
	return self;
}
- (void)number:(NSString *)number name:(NSString *)name by:(NSString *)by time:(NSString *)time column:(float)column odd:(BOOL)odd {
	_number.text = number;
	_name.text = name;
	_by.text = by;
	_time.text = time;
	_column = column;
	self.backgroundView.backgroundColor = _dark ? [UIColor clearColor] : [UIColor colorWithWhite:odd ? 0.8706f : 0.9176f alpha:1];
	[self setNeedsLayout];
}
- (void)layoutSubviews {
	[super layoutSubviews];
	float w = self.contentView.bounds.size.width, h = self.contentView.bounds.size.height, x = _column + 6;
	float time = _time.text ? ceilf([_time.text sizeWithFont:_time.font].width) : 0;
	float y = _dark ? 12 : 15, high = _dark ? 19 : 18, all = self.backgroundView.bounds.size.height;
	_number.frame = CGRectMake(4, y, _column - 15, high);
	_mark.frame = CGRectMake(0, 0, _column, h);
	_name.frame = CGRectMake(x, _by.text ? 6 : y, w - x - time - 16, high);
	_by.frame = CGRectMake(x, 25, w - x - time - 16, 15);
	_by.hidden = !_by.text;
	_time.frame = CGRectMake(w - time - 10, y, time, high);
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	_edge[0].frame = CGRectMake(_column, 0, 1, all);
	_edge[1].frame = CGRectMake(_column + 1, 0, 1, all);
	_edge[2].frame = CGRectMake(0, 0, w, 1);
	_edge[3].frame = CGRectMake(0, all - 1, w, 1);
	[CATransaction commit];
}
- (void)playing:(BOOL)on {                      /* the mark stands in the place of the number */
	if (on && !_mark.image) { _mark.image = Look(_dark ? @"NowPlayingListItemIcon_Sel" : @"NowPlayingListItemIcon"); _mark.highlightedImage = Look(@"NowPlayingListItemIcon_Sel"); }
	_mark.hidden = !on;
	_number.hidden = on;
}
@end
static float ColumnOf(Album *a, float size) {
	int most = 1;
	for (int i = 0; i < (int)[a->_tracks count]; i++) {
		Song *s = [songs objectAtIndex:[[a->_tracks objectAtIndex:i] intValue]];
		most = MAX(most, s->_track > 0 ? s->_track : i + 1);
	}
	return MAX(39.f, ceilf([[NSString stringWithFormat:@"%d.", most] sizeWithFont:[UIFont boldSystemFontOfSize:size]].width) + 26);
}

@interface NSObject (TrackBoss)
- (void)pick:(int)row of:(Album *)album;
@end
@interface Tracks : UITableView <UITableViewDataSource, UITableViewDelegate> { Album *_album; id _boss; float _column; }
- (void)setBoss:(id)boss;                       /* asked first when a song is touched: pick:of: */
- (void)setAlbum:(Album *)album;
@end
@implementation Tracks
- (id)initWithFrame:(CGRect)frame {
	if ((self = [super initWithFrame:frame style:UITableViewStylePlain])) {
		self.rowHeight = 42;
		self.backgroundColor = [UIColor colorWithWhite:0.09f alpha:1];
		self.separatorStyle = UITableViewCellSeparatorStyleNone;
		self.indicatorStyle = UIScrollViewIndicatorStyleWhite;
		self.dataSource = self;
		self.delegate = self;
		[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(marks) name:PlayerChanged object:nil];
	}
	return self;
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; [_album release]; [super dealloc]; }
- (void)setBoss:(id)boss { _boss = boss; }
- (void)marks { for (NSIndexPath *p in [self indexPathsForVisibleRows]) if (p.row < (int)[_album->_tracks count]) [(TrackRow *)[self cellForRowAtIndexPath:p] playing:[[_album->_tracks objectAtIndex:p.row] intValue] == current]; }
- (void)setAlbum:(Album *)album {
	if (album == _album) return;
	[_album release];
	_album = [album retain];
	_column = ColumnOf(album, 15);
	[self reloadData];
	self.contentOffset = CGPointZero;
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section { (void)t; (void)section; return _album ? [_album->_tracks count] : 0; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
	TrackRow *cell = (TrackRow *)[t dequeueReusableCellWithIdentifier:@"back"];
	if (!cell) cell = [[[TrackRow alloc] initDark:YES name:@"back"] autorelease];
	int index = [[_album->_tracks objectAtIndex:path.row] intValue];
	Song *s = [songs objectAtIndex:index];
	[cell number:[NSString stringWithFormat:@"%d.", s->_track > 0 ? s->_track : (int)path.row + 1] name:s->_title by:nil time:Clock(s->_length) column:_column odd:NO];
	[cell playing:index == current];
	return cell;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
	[t deselectRowAtIndexPath:path animated:YES];
	if (_boss) { [_boss pick:path.row of:_album]; return; }
	int index = [[_album->_tracks objectAtIndex:path.row] intValue];
	if (index != current || !player) [engine play:_album->_tracks at:path.row];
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

/* The back of a cover on the canvas, in pixels of 800 x 480: where the large player begins and ends. */
#define LandListSide (CARD * 1.5)
#define LandListX 400.
#define LandListY ((6 + CARD / 2) * 1.5)
@class Flow;
@interface Land : UIView {
	Flow *_below;                           /* not retained: it owns this view */
	CALayer *_ground, *_stage, *_face[2], *_mirror[2], *_back;
	int _front, _song, _writes[2], _ready, _way;    /* _ready: whose album stands below with a picture of its back */
	UIView *_names[2], *_controls;
	UILabel *_line[2][3], *_past, *_left;
	UISlider *_bar;
	UIButton *_play, *_wordsKey;
	HD2LyricsView *_words;
	NSTimer *_clock;
	BOOL _busy, _over, _wantsWords, _wordsOn, _scrubbing;
	UITouch *_finger;
	CGPoint _from;
	double _began, _last, _rx, _ry, _vx, _vy;
	void (^_first)(void);                   /* begins the chosen song when the cover has arrived */
}
- (id)initWithFlow:(Flow *)below;
- (void)openSong:(int)song then:(void (^)(void))then;
- (void)openPage:(int)way;
- (void)lie:(BOOL)left;
- (void)end;
@end
static void ListForget(void), ListAwake(void);  /* the small covers of the lists */
static BOOL PageSeen(void);                     /* Now Playing is on the screen */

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
	BOOL _shown, _busy, _away, _large;      /* _large: the player was seen when the screen went off */
	Land *_land;
#ifdef FLOWLOG
	int _frames;
	double _since;
#endif
}
- (void)watch;
- (void)cover:(BOOL)on;
- (CGImageRef)backOf:(int)song;
- (void)landGone;
@end
static Flow *flow;
static volatile int flowAt;                     /* the album in the middle, also read beside the main thread */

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

/* ---- the large player: the phone on its side, a song chosen on the back of a cover, or Now Playing turned ----
 * It lies over Cover Flow, which is unseen meanwhile and stands ready with the back of this album. Places are pixels of 800 x 480.
 *  - Cover pulled sideways: the next or the last song. Pulled down: it turns over to its songs again. Lyrics: the words instead of the controls.
 *  - Every movement is one set of Core Animation keyframes on flat layers with ready pictures; the main thread does nothing while it runs. */
enum { LandSide = 336, LandX = 208, LandY = 208, LandMirror = 92, LandMid = 604 };
static const double LandEye = 900, LandOpen = 0.55, LandChange = 0.30;

@interface LandPicture : NSObject {
@public
	NSString *_path;
	CGImageRef _face, _under;
}
@end
@implementation LandPicture
- (void)dealloc { [_path release]; CGImageRelease(_face); CGImageRelease(_under); [super dealloc]; }
@end
static NSMutableArray *landPictures;                            /* the last four, @synchronized */
static CGContextRef Paper(size_t w, size_t h) {
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGContextRef c = CGBitmapContextCreate(NULL, w, h, 8, w * 4, space, (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
	CGColorSpaceRelease(space);
	if (c) { CGContextSetRGBFillColor(c, 0, 0, 0, 1); CGContextFillRect(c, CGRectMake(0, 0, w, h)); }
	return c;
}
static LandPicture *LandKnown(NSString *path) {
	LandPicture *found = nil;
	@synchronized([LandPicture class]) {
		for (LandPicture *p in landPictures) if ([p->_path isEqualToString:path]) found = [[p retain] autorelease];
		if (found) { [landPictures removeObject:found]; [landPictures addObject:found]; }
	}
	return found;
}
static LandPicture *LandDrawn(NSString *path, UIImage *art) {   /* any thread */
	LandPicture *p;
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	p = [[LandPicture alloc] init];
	p->_path = [path copy];
	CGContextRef c = Paper(LandSide, LandSide), m = Paper(LandSide, LandMirror);
	if (c && m) {
		float w = CGImageGetWidth(art.CGImage), h = CGImageGetHeight(art.CGImage), by = MIN(LandSide / w, LandSide / h);
		CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
		CGContextDrawImage(c, CGRectMake((LandSide - w * by) / 2, (LandSide - h * by) / 2, w * by, h * by), art.CGImage);
		p->_face = CGBitmapContextCreateImage(c);
		const unsigned char *from = CGBitmapContextGetData(c);  /* the reflection is mixed with the black ground here, not on the screen */
		unsigned char *to = CGBitmapContextGetData(m);
		size_t row = CGBitmapContextGetBytesPerRow(c), under = CGBitmapContextGetBytesPerRow(m);
		for (int y = 0; y < LandMirror; y++) {
			int light = (int)(256 * powf(0.42f * (1 - (float)y / LandMirror), 1.25f));
			const unsigned char *a = from + (LandSide - 1 - y) * row;
			unsigned char *b = to + y * under;
			for (int x = 0; x < LandSide * 4; x++) b[x] = (unsigned char)(a[x] * light >> 8);
		}
		p->_under = CGBitmapContextCreateImage(m);
	}
	CGContextRelease(c);
	CGContextRelease(m);
	[pool release];
	return [p autorelease];
}
static LandPicture *LandNote(void) {                            /* stands there until the cover comes */
	static LandPicture *kept;
	@synchronized([LandPicture class]) { if (!kept) kept = [LandDrawn(@"", NoteCover()) retain]; }
	return kept;
}
/* Cover and words of a song made ready, not on the main thread. */
static NSString *const LandCame = @"HD2LandCame";
static void LandFetch(NSString *path) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	if (!LandKnown(path)) {
		UIImage *art = SmallCover(path, ArtSide);
		LandPicture *p = LandDrawn(path, art ? art : NoteCover());
		@synchronized([LandPicture class]) {
			if (!landPictures) landPictures = [[NSMutableArray alloc] init];
			[landPictures addObject:p];
			while ([landPictures count] > 5) [landPictures removeObjectAtIndex:0];
		}
		dispatch_async(dispatch_get_main_queue(), ^{ [[NSNotificationCenter defaultCenter] postNotificationName:LandCame object:p]; });
	}
	(void)[HD2LyricsView knows:path];
	[pool release];
}
static NSString *PathOf(int song) { return ((Song *)[songs objectAtIndex:song])->_path; }
/* The picture is made if it is not there; go() does not wait for it: LandCame puts it in its place. */
static void LandReady(int song, void (^go)(void)) {
	NSString *path = PathOf(song);
	if (!LandKnown(path)) dispatch_async(Beside(), ^{ LandFetch(path); });
	if (go) go();
}

typedef struct { double x, y, w, h, rx, ry, rz, z, light; } LandPose;
static const LandPose LandRest = { LandX, LandY, LandSide, LandSide, 0, 0, 0, 0, 1 };
static double Mixed(double a, double b, double k) { return a + (b - a) * k; }
static double InOut(double t) { return t < 0.5 ? 4 * t * t * t : 1 - pow(2 - 2 * t, 3) / 2; }
static double Out(double t) { return 1 - pow(1 - t, 3); }
static double Soft(double v) { return 38 * tanh(v / 38); }
static CATransform3D LandMatrix(LandPose p, BOOL back) {
	const float d = (float)(M_PI / 180);
	CATransform3D m = CATransform3DMakeScale((float)(p.w / LandSide), (float)(p.h / LandSide), 1), eye = CATransform3DIdentity;
	if (back) m = CATransform3DConcat(m, CATransform3DMakeRotation((float)M_PI, 0, 1, 0));
	if (p.rz != 0) m = CATransform3DConcat(m, CATransform3DMakeRotation((float)p.rz * d, 0, 0, 1));
	if (p.rx != 0) m = CATransform3DConcat(m, CATransform3DMakeRotation((float)-p.rx * d, 1, 0, 0));
	if (p.ry != 0) m = CATransform3DConcat(m, CATransform3DMakeRotation((float)-p.ry * d, 0, 1, 0));
	if (p.z != 0) m = CATransform3DConcat(m, CATransform3DMakeTranslation(0, 0, (float)-p.z));
	eye.m34 = (float)(-1 / LandEye);
	return CATransform3DConcat(m, eye);
}
static double LandLight(LandPose p) { return p.light * (1 - 0.10 * fabs(sin(p.ry * M_PI / 180)) - 0.08 * fabs(sin(p.rx * M_PI / 180))); }
static void LandPlace(CALayer *l, LandPose p, BOOL back) {
	l.position = CGPointMake((float)p.x, (float)p.y);
	l.transform = LandMatrix(p, back);
	l.opacity = back ? 1 : (float)LandLight(p);
}
static void LandKeys(CALayer *l, NSString *key, NSArray *values, double seconds) {
	CAKeyframeAnimation *a = [CAKeyframeAnimation animationWithKeyPath:key];
	a.values = values;
	a.duration = seconds;
	[l addAnimation:a forKey:key];
}
/* The whole way of one side of the card; the layer itself is put at the end of it. */
static void LandRun(CALayer *l, double seconds, BOOL back, LandPose (^at)(double t)) {
	int n = (int)ceil(seconds * 60);
	NSMutableArray *where = [NSMutableArray array], *how = [NSMutableArray array], *light = [NSMutableArray array];
	for (int i = 0; i <= n; i++) {
		LandPose p = at((double)i / n);
		[where addObject:[NSValue valueWithCGPoint:CGPointMake((float)p.x, (float)p.y)]];
		[how addObject:[NSValue valueWithCATransform3D:LandMatrix(p, back)]];
		[light addObject:[NSNumber numberWithDouble:LandLight(p)]];
	}
	LandPlace(l, at(1), back);
	LandKeys(l, @"position", where, seconds);
	LandKeys(l, @"transform", how, seconds);
	if (!back) LandKeys(l, @"opacity", light, seconds);
}
/* Opacity and a sideways way of a flat layer, from t0 to t1 of the movement. */
static void LandFade(CALayer *l, double seconds, double t0, double t1, float from, float to, float dx0, float dx1) {
	NSMutableArray *o = [NSMutableArray array], *m = [NSMutableArray array];
	int n = (int)ceil(seconds * 30);
	for (int i = 0; i <= n; i++) {
		double t = MIN(1, MAX(0, ((double)i / n - t0) / (t1 - t0)));
		[o addObject:[NSNumber numberWithDouble:Mixed(from, to, t * t * (3 - 2 * t))]];
		[m addObject:[NSNumber numberWithDouble:Mixed(dx0, dx1, dx1 == 0 ? Out(t) : 1 - Out(1 - t))]];
	}
	l.opacity = to;
	if (from != to) LandKeys(l, @"opacity", o, seconds);
	if (dx0 != dx1) LandKeys(l, @"transform.translation.x", m, seconds);
}
static UIImage *Bigger(NSBundle *of, NSString *name, float by) {        /* Apple's picture, read on the phone, scaled once and kept */
	static NSMutableDictionary *kept;
	UIImage *i;
	@synchronized([Flow class]) {
		if (!kept) kept = [[NSMutableDictionary alloc] init];
		i = [[[kept objectForKey:name] retain] autorelease];
	}
	if (i) return i;
	i = [UIImage imageWithContentsOfFile:[of pathForResource:name ofType:@"png"]];
	if (!i) return nil;
	CGSize s = CGSizeMake(roundf(CGImageGetWidth(i.CGImage) * by), roundf(CGImageGetHeight(i.CGImage) * by));
	UIGraphicsBeginImageContextWithOptions(s, NO, 1);
	CGContextSetInterpolationQuality(UIGraphicsGetCurrentContext(), kCGInterpolationHigh);
	[i drawInRect:CGRectMake(0, 0, s.width, s.height)];
	i = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	if (i) @synchronized([Flow class]) { [kept setObject:i forKey:name]; }
	return i;
}
static UIImage *NoCover(void) {
	static UIImage *kept;
	@synchronized([Album class]) { if (!kept) kept = [Mirrored(NoteCover()) retain]; }
	return kept;
}
/* Once, beside the main thread: what the first turn of the phone would otherwise have to draw. */
static void LandWarm(void) {
	static BOOL done;
	if (done) return;
	done = YES;
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSBundle *media = [NSBundle bundleForClass:[MPVolumeView class]];
	(void)NoCover();
	(void)LandNote();
	(void)Bigger(Apple(), @"now-playing-transport-previous", 1.95f);
	(void)Bigger(Apple(), @"now-playing-transport-play", 1.95f);
	(void)Bigger(Apple(), @"now-playing-transport-pause", 1.95f);
	(void)Bigger(Apple(), @"now-playing-transport-next", 1.95f);
	(void)Bigger(media, @"now-playing-scrub-filled", 1.5f);
	(void)Bigger(media, @"now-playing-scrub-unfilled", 1.5f);
	(void)Bigger(media, @"now-playing-scrub-knob", 1.55f);
	[pool release];
}
static UIImage *WordsKey(BOOL down) {                           /* like the black buttons of Now Playing */
	CGRect r = CGRectMake(0, 0, 112, 42);
	UIGraphicsBeginImageContextWithOptions(r.size, YES, 1);
	[[UIColor blackColor] set];
	UIRectFill(r);
	UIBezierPath *edge = [UIBezierPath bezierPathWithRoundedRect:CGRectInset(r, 1, 1) cornerRadius:9];
	[[UIColor colorWithWhite:down ? 0.02f : 0.05f alpha:1] setFill];
	[edge fill];
	[[UIColor colorWithWhite:down ? 0.09f : 0.16f alpha:1] setFill];
	[[UIBezierPath bezierPathWithRoundedRect:CGRectMake(2, 2, 108, 19) cornerRadius:8] fill];
	[[UIColor colorWithRed:0.27f green:0.28f blue:0.30f alpha:1] setStroke];
	edge.lineWidth = 2;
	[edge stroke];
	UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return i;
}

@implementation Flow
- (void)watch {
	NSNotificationCenter *n = [NSNotificationCenter defaultCenter];
	[n addObserver:self selector:@selector(turned) name:UIDeviceOrientationDidChangeNotification object:nil];
	[n addObserver:self selector:@selector(back) name:UIApplicationDidBecomeActiveNotification object:nil];
	[n addObserver:self selector:@selector(gone) name:UIApplicationDidEnterBackgroundNotification object:nil];
	[n addObserver:self selector:@selector(played) name:PlayerChanged object:nil];
	[n addObserver:self selector:@selector(turned) name:SongsCame object:nil];
	[n addObserver:self selector:@selector(tight) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
	[[UIDevice currentDevice] beginGeneratingDeviceOrientationNotifications];
}
/* The phone needs the memory, or nobody sees this app: every picture that can be made again goes. What is on the screen, the cover of the song that
 * plays and its words stay, and those of the next song, so that nothing is unpacked twice behind another app. The sound needs none of it. */
- (void)tight {
	NSString *now = current >= 0 && player ? PathOf(current) : nil, *next = now && [queue count] > 1 ? PathOf(Step(1)) : nil;
	@synchronized([Art class]) {
		NSNumber *a = now ? [artMarks objectForKey:now] : nil, *b = next ? [artMarks objectForKey:next] : nil;
		for (int i = (int)[arts count] - 1; i >= 0; i--) {
			unsigned long long mark = ((Art *)[arts objectAtIndex:i])->_mark;
			if (!(a && [a unsignedLongLongValue] == mark) && !(b && [b unsignedLongLongValue] == mark)) [arts removeObjectAtIndex:i];
		}
	}
	@synchronized([LandPicture class]) {
		for (int i = (int)[landPictures count] - 1; i >= 0; i--)
			if (!now || ![((LandPicture *)[landPictures objectAtIndex:i])->_path isEqualToString:now]) [landPictures removeObjectAtIndex:i];
	}
	[HD2LyricsView keepOnly:now and:next];
	ListForget();
	if (_window) return;
	[_images release];
	_images = nil;
}
- (void)gone { _away = asleep = YES; _large = _land != nil; [self close]; [self tight]; }
- (void)back {
	_away = asleep = NO;
	ListAwake();
	[self turned];
	if (!flowCovers) Lies(UIInterfaceOrientationPortrait);
}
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
			BOOL left = o == UIDeviceOrientationLandscapeLeft, page = !_window && player && current >= 0 && (_large || PageSeen());
			[self open];
			_canvas.transform = t;
			_window.hidden = NO;
			_large = NO;
			if (page) {
				[self large:left];
				_canvas.hidden = YES;
				[_land openPage:left ? 1 : -1];
			}
			[UIView animateWithDuration:0.35 delay:0 options:UIViewAnimationOptionBeginFromCurrentState animations:^{ _window.alpha = 1; } completion:NULL];
		} else if (!CGAffineTransformEqualToTransform(_canvas.transform, t)) {
			_canvas.transform = t;
			[_land lie:o == UIDeviceOrientationLandscapeLeft];
		}
		Lies(o == UIDeviceOrientationLandscapeLeft ? UIInterfaceOrientationLandscapeRight : UIInterfaceOrientationLandscapeLeft);
	} else if (o == UIDeviceOrientationPortrait && _shown) {
		_shown = NO;
		Lies(UIInterfaceOrientationPortrait);
		Cover(NO);              /* the page below is right before it is seen */
		[UIView animateWithDuration:0.35 delay:0 options:UIViewAnimationOptionBeginFromCurrentState animations:^{ _window.alpha = 0; }
		                 completion:^(BOOL done) { (void)done; if (!_shown) [self close]; }];
	}
}
/* The views go away with it. The covers near the last place stay, 19 at most (7 MB), so that the next turn shows them at once; tight lets them go. */
- (void)close {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ready) object:nil];
	_shown = _busy = NO;
	if (flowCovers) Lies(UIInterfaceOrientationPortrait);
	Cover(NO);
	if (!_window) return;
	[self landGone];
	_scroll.delegate = nil;
	_window.hidden = YES;
	for (int i = 0; i < Slots; i++) _slot[i] = nil;
	[_front release]; [_back release]; [_canvas release]; [_window release];
	_front = nil; _back = nil; _canvas = nil; _window = nil;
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
	Cover(YES);
	if (_window) return;
	_open = _said = -1;
	if (!_images) _images = [[NSMutableDictionary alloc] init];
	_none = NoCover();
	if (!_work) {
		_work = dispatch_queue_create("covers", NULL);
		dispatch_set_target_queue(_work, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0));
	}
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
	LandReady(current >= 0 ? current : 0, nil);
	_scroll.delegate = self;
	[self arrange];
}
/* ---- the large player over it ---- */
- (void)large:(BOOL)left {
	_land = [[Land alloc] initWithFlow:self];
	[_land lie:left];
	[_window addSubview:_land];
}
- (void)landGone {
	Land *was = _land;
	_land = nil;
	_canvas.hidden = NO;
	[was end];
	[was release];
}
- (void)cover:(BOOL)on { _canvas.hidden = on; }
/* A song on the back of the cover. */
- (void)pick:(int)row of:(Album *)album {
	if (_busy || _land || !_window) return;
	NSArray *tracks = album->_tracks;
	int song = [[tracks objectAtIndex:row] intValue];
	[self large:_canvas.transform.b > 0];
	[_land openSong:song then:^{
		if (song == current && player && Queued(tracks)) { if (!player.playing) [engine toggle]; }
		else [engine play:tracks at:row];
	}];
}
/* Unseen: Cover Flow goes to the album of this song and stands there turned over. The picture of that back, 1.5 pixels a unit. */
- (CGImageRef)backOf:(int)song {
	if (!_window) return NULL;
	int album = AlbumOf(song);
	if (_open != album) {
		if (!_card) [self makeCard];
		_open = album;
		_scroll.contentOffset = CGPointMake(album * DRAG, 0);
		[self arrange];
		_scroll.scrollEnabled = NO;
		[_front removeFromSuperview];
		_back.frame = _card.bounds;
		_back.hidden = NO;
		[_card addSubview:_back];
		_card.transform = CGAffineTransformIdentity;
		_card.hidden = _dark.hidden = NO;
		_dark.alpha = 0.55f;
		_front.image = [UIImage imageWithCGImage:(CGImageRef)_slot[album % Slots].contents];
		[CATransaction begin];
		[CATransaction setDisableActions:YES];
		_slot[album % Slots].hidden = YES;
		[CATransaction commit];
	}
	[self fillBack];
	CGContextRef c = Paper((size_t)LandListSide, (size_t)LandListSide);
	if (!c) return NULL;
	CGContextTranslateCTM(c, 0, LandListSide);
	CGContextScaleCTM(c, 1.5f, -1.5f);
	UIGraphicsPushContext(c);
	[_back.layer renderInContext:c];
	UIGraphicsPopContext();
	CGImageRef i = CGBitmapContextCreateImage(c);
	CGContextRelease(c);
	return (CGImageRef)[(id)i autorelease];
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
		if (abs(index - flowAt) > Keep) {               /* gone by meanwhile */
			dispatch_async(dispatch_get_main_queue(), ^{
				if (mine != _images) return;
				if ([mine objectForKey:key] == (id)[NSNull null]) [mine removeObjectForKey:key];
				if (_window && abs(index - flowAt) <= Slots / 2) [self want:index];
			});
			return;
		}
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
					if (index == _open) _front.image = now;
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
		_said = flowAt = mid;
		[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ready) object:nil];
		[self performSelector:@selector(ready) withObject:nil afterDelay:0.3];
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
	_back.backgroundColor = [UIColor colorWithWhite:0.16f alpha:1];
	_backName = [self label:CGRectMake(10, 4, CARD - 20, 19) size:15 color:[UIColor whiteColor] in:_back];
	_backArtist = [self label:CGRectMake(10, 22, CARD - 20, 17) size:12 color:[UIColor colorWithWhite:0.8f alpha:1] in:_back];
	_tracks = [[[Tracks alloc] initWithFrame:CGRectMake(1, 43, CARD - 2, CARD - 44)] autorelease];
	[_tracks setBoss:self];
	[_back addSubview:_tracks];
}
- (void)fillBack {
	Album *a = [Albums() objectAtIndex:_open < 0 ? [self nearest] : _open];
	if (!_card) { [self makeCard]; _card.hidden = YES; }
	_backName.text = a->_name;
	_backArtist.text = a->_artist;
	[_tracks setAlbum:a];
	Draw(_back.layer);
}
- (void)ready { if (_window && !_busy && _open < 0 && !_scroll.dragging && !_scroll.decelerating) [self fillBack]; }
- (void)flip {
	if (_busy || _land || !_window || (_open < 0 && (_scroll.dragging || _scroll.decelerating))) return;
	_busy = YES;
	UIWindow *mine = _window;
	CGAffineTransform small = CGAffineTransformConcat(CGAffineTransformMakeScale(COVER / CARD, COVER / CARD), CGAffineTransformMakeTranslation(0, MIDDLE - 6 - CARD / 2));
	if (_open < 0) {
		_open = [self nearest];
		[self fillBack];
		CALayer *l = _slot[_open % Slots];
		_front.image = [UIImage imageWithCGImage:(CGImageRef)l.contents];
		[_card addSubview:_front];
		_card.transform = small;
		_card.hidden = NO;
		AsPicture(_front, YES);
		AsPicture(_back, YES);
		[CATransaction begin];
		[CATransaction setDisableActions:YES];
		l.hidden = YES;
		[CATransaction commit];
		_dark.hidden = NO;
		_scroll.scrollEnabled = NO;
		[UIView animateWithDuration:0.5 animations:^{ _card.transform = CGAffineTransformIdentity; _dark.alpha = 0.55f; }];
		[UIView transitionFromView:_front toView:_back duration:0.5 options:UIViewAnimationOptionTransitionFlipFromRight
		                completion:^(BOOL done) { (void)done; if (_window == mine) { _busy = NO; AsPicture(_front, NO); AsPicture(_back, NO); } }];
		return;
	}
	AsPicture(_front, YES);
	AsPicture(_back, YES);
	[UIView animateWithDuration:0.5 animations:^{ _card.transform = small; _dark.alpha = 0; }];
	[UIView transitionFromView:_back toView:_front duration:0.5 options:UIViewAnimationOptionTransitionFlipFromLeft completion:^(BOOL done) {
		(void)done;
		if (!_window || _window != mine) return;
		_open = -1;
		_card.hidden = YES;
		_dark.hidden = YES;
		_scroll.scrollEnabled = YES;
		AsPicture(_front, NO);
		AsPicture(_back, NO);
		[self arrange];
		_busy = NO;
	}];
}
@end

@implementation Land
- (UILabel *)label:(CGRect)r size:(float)size bold:(BOOL)bold white:(float)white in:(UIView *)on {
	UILabel *l = [[[UILabel alloc] initWithFrame:r] autorelease];
	l.font = bold ? [UIFont boldSystemFontOfSize:size] : [UIFont systemFontOfSize:size];
	l.textColor = [UIColor colorWithWhite:white alpha:1];
	l.backgroundColor = [UIColor blackColor];               /* opaque: nothing is blended at rest */
	l.textAlignment = NSTextAlignmentCenter;
	l.contentScaleFactor = 1;
	[on addSubview:l];
	return l;
}
- (UIButton *)button:(NSString *)name at:(float)x action:(SEL)action {
	UIButton *b = TransportButton(action);
	b.frame = CGRectMake(x - 52, 316 - 44, 104, 88);
	[b setImage:Bigger(Apple(), name, 1.95f) forState:UIControlStateNormal];
	b.showsTouchWhenHighlighted = YES;
	[b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
	[_controls addSubview:b];
	return b;
}
- (CALayer *)layer:(CGRect)r in:(CALayer *)on {
	CALayer *l = [CALayer layer];
	l.bounds = CGRectMake(0, 0, r.size.width, r.size.height);
	l.position = CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r));
	l.opaque = YES;
	l.doubleSided = NO;
	[on addSublayer:l];
	return l;
}
- (id)initWithFlow:(Flow *)below {
	if (!(self = [super initWithFrame:CGRectMake(0, 0, 800, 480)])) return nil;
	_below = below;
	_song = _ready = _writes[0] = _writes[1] = -1;
	self.opaque = NO;
	self.multipleTouchEnabled = NO;
	_ground = [self layer:CGRectMake(0, 0, 800, 480) in:self.layer];
	_ground.backgroundColor = [UIColor blackColor].CGColor;
	_stage = [self layer:CGRectMake(0, 0, 800, 480) in:self.layer];        /* a flat layer of their own: the turning cards cannot cut the text */
	_stage.opaque = NO;
	for (int i = 0; i < 2; i++) {
		_mirror[i] = [self layer:CGRectMake(LandX - LandSide / 2, LandY + LandSide / 2 + 2, LandSide, LandMirror) in:_stage];
		_mirror[i].hidden = YES;
	}
	for (int i = 0; i < 3; i++) {
		CALayer *l = [self layer:CGRectMake(LandX - LandSide / 2, LandY - LandSide / 2, LandSide, LandSide) in:_stage];
		l.hidden = YES;
		if (i < 2) _face[i] = l; else _back = l;
	}
	_controls = [[[UIView alloc] initWithFrame:self.bounds] autorelease];
	for (int i = 0; i < 2; i++) {
		_names[i] = [[[UIView alloc] initWithFrame:CGRectMake(414, 56, 380, 116)] autorelease];
		_names[i].alpha = 0;
		_names[i].userInteractionEnabled = NO;
		[_controls addSubview:_names[i]];
		_line[i][0] = [self label:CGRectMake(0, 0, 380, 30) size:22 bold:NO white:0.66f in:_names[i]];
		_line[i][1] = [self label:CGRectMake(0, 34, 380, 42) size:31 bold:YES white:1 in:_names[i]];
		_line[i][1].adjustsFontSizeToFitWidth = YES;
		_line[i][1].minimumScaleFactor = 0.75f;
		_line[i][2] = [self label:CGRectMake(0, 80, 380, 30) size:22 bold:NO white:0.66f in:_names[i]];
	}
	_past = [self label:CGRectMake(414, 208, 56, 26) size:18 bold:YES white:0.84f in:_controls];
	_left = [self label:CGRectMake(736, 208, 60, 26) size:18 bold:YES white:0.84f in:_controls];
	_bar = [[[UISlider alloc] initWithFrame:CGRectMake(476, 200, 254, 42)] autorelease];
	NSBundle *media = [NSBundle bundleForClass:[MPVolumeView class]];
	UIImage *full = Bigger(media, @"now-playing-scrub-filled", 1.5f), *empty = Bigger(media, @"now-playing-scrub-unfilled", 1.5f), *knob = Bigger(media, @"now-playing-scrub-knob", 1.55f);
	if (full && empty && knob) {
		[_bar setMinimumTrackImage:[full stretchableImageWithLeftCapWidth:6 topCapHeight:0] forState:UIControlStateNormal];
		[_bar setMaximumTrackImage:[empty stretchableImageWithLeftCapWidth:6 topCapHeight:0] forState:UIControlStateNormal];
		[_bar setThumbImage:knob forState:UIControlStateNormal];
	}
	[_bar addTarget:self action:@selector(times) forControlEvents:UIControlEventValueChanged];
	[_bar addTarget:self action:@selector(hold) forControlEvents:UIControlEventTouchDown];
	[_bar addTarget:self action:@selector(drop) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
	[_controls addSubview:_bar];
	for (int i = 0; i < 2; i++) {
		CALayer *l = [CALayer layer];
		l.frame = CGRectMake(440, i ? 364 : 268, 328, 1);
		l.backgroundColor = [UIColor colorWithWhite:0.19f alpha:1].CGColor;
		[_controls.layer addSublayer:l];
	}
	[self button:@"now-playing-transport-previous" at:484 action:@selector(previous)];
	_play = [self button:@"now-playing-transport-play" at:LandMid action:@selector(toggle)];
	[_play setImage:Bigger(Apple(), @"now-playing-transport-pause", 1.95f) forState:UIControlStateSelected];
	[self button:@"now-playing-transport-next" at:724 action:@selector(next)];
	[self addSubview:_controls];
	_words = [[HD2LyricsView alloc] initWithFrame:CGRectMake(414, 0, 380, 372)];
	[_words large];
	_wordsKey = [UIButton buttonWithType:UIButtonTypeCustom];
	_wordsKey.frame = CGRectMake(548, 396, 112, 42);
	[_wordsKey setBackgroundImage:WordsKey(NO) forState:UIControlStateNormal];
	[_wordsKey setBackgroundImage:WordsKey(YES) forState:UIControlStateHighlighted];
	[_wordsKey setTitle:Own(@"Lyrics", @"\u6b4c\u8bcd", @"\u6b4c\u8a5e", @"\u6b4c\u8a5e") forState:UIControlStateNormal];
	[_wordsKey setTitleColor:[UIColor colorWithWhite:0.92f alpha:1] forState:UIControlStateNormal];
	[_wordsKey setTitleColor:[UIColor colorWithRed:0.37f green:0.70f blue:1 alpha:1] forState:UIControlStateSelected];
	_wordsKey.titleLabel.font = [UIFont boldSystemFontOfSize:20];
	_wordsKey.titleLabel.contentScaleFactor = 1;
	[_wordsKey addTarget:self action:@selector(switchWords) forControlEvents:UIControlEventTouchUpInside];
	[self addSubview:_wordsKey];
	NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
	[c addObserver:self selector:@selector(changed) name:PlayerChanged object:nil];
	[c addObserver:self selector:@selector(times) name:Scanned object:nil];
	[c addObserver:self selector:@selector(came:) name:LandCame object:nil];
	[c addObserver:self selector:@selector(watch) name:UIApplicationDidBecomeActiveNotification object:nil];
	[c addObserver:self selector:@selector(unwatch) name:UIApplicationWillResignActiveNotification object:nil];
	return self;
}
- (void)dealloc { [_words release]; [_first release]; [super dealloc]; }
/* Taken away: also in the middle of a movement. A song that was chosen but not yet begun is played all the same. */
- (void)end {
	[[NSNotificationCenter defaultCenter] removeObserver:self];
	[NSObject cancelPreviousPerformRequestsWithTarget:self];
	[self unwatch];
	_over = YES;
	[self removeFromSuperview];
	[self start];
}
- (void)start {
	void (^job)(void) = _first;
	_first = nil;
	if (!job) return;
	job();
	[job release];
}

/* ---- what is written there ---- */
- (void)write:(int)song on:(int)k {
	Song *s = [songs objectAtIndex:song];
	_line[k][0].text = s->_artist;
	_line[k][1].text = s->_title;
	_line[k][2].text = s->_album;
	LandPicture *p = LandKnown(s->_path);
	if (!p) p = LandNote();
	_writes[k] = song;
	_face[k].contents = (id)p->_face;
	_mirror[k].contents = (id)p->_under;
}
- (void)came:(NSNotification *)n {
	LandPicture *p = [n object];
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	for (int k = 0; k < 2; k++) if (_writes[k] >= 0 && [PathOf(_writes[k]) isEqualToString:p->_path]) {
		_face[k].contents = (id)p->_face;
		_mirror[k].contents = (id)p->_under;
	}
	[CATransaction commit];
}
- (void)times {
	if (_song < 0) return;
	BOOL mine = _song == current && player;
	double end = mine ? player.duration : ((Song *)[songs objectAtIndex:_song])->_length, now = _scrubbing ? _bar.value * end : mine ? player.currentTime : 0;
	if (_wordsOn) { [_words setTime:now playing:mine && player.playing]; return; }
	_past.text = Clock(now);
	_left.text = [@"-" stringByAppendingString:Clock(end - now)];
	if (!_scrubbing) _bar.value = end > 0 ? (float)(now / end) : 0;
}
- (void)unwatch { [_clock invalidate]; _clock = nil; }
- (void)watch {                                                 /* once a second, only while the song plays */
	[self unwatch];
	_play.selected = player.playing;
	if (_busy || _over || [UIApplication sharedApplication].applicationState != UIApplicationStateActive) return;
	[self times];
	if (player.playing) _clock = [NSTimer scheduledTimerWithTimeInterval:1 target:self selector:@selector(times) userInfo:nil repeats:YES];
}

/* ---- movement ---- */
- (void)move:(void (^)(void))what then:(void (^)(void))then {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(settle) object:nil];
	_busy = YES;
	[self unwatch];
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	[CATransaction setCompletionBlock:^{
		if (_over) return;
		_busy = NO;
		then();
	}];
	what();
	[CATransaction commit];
}
- (void)rest {                                                  /* a movement has ended */
	for (int i = 0; i < 2; i++) if (i != _front) _face[i].hidden = _mirror[i].hidden = YES;
	_back.hidden = YES;
	[_below cover:YES];
	[self watch];
	int n = (int)[queue count];
	for (int by = -1; by <= 1; by += 2) if (n > 1) LandReady(Step(by), nil);
	[self performSelector:@selector(settle) withObject:nil afterDelay:0.7];
	if (_song != current) [self performSelector:@selector(changed) withObject:nil afterDelay:0];
}
/* The right side comes or goes: names and controls, or the words. */
- (void)side:(BOOL)in seconds:(double)s from:(double)t0 to:(double)t1 {
	if (in && _wordsOn && !_words.superview) [self insertSubview:_words belowSubview:_wordsKey];
	_controls.hidden = _wordsOn;
	_names[_front].alpha = 1;
	CALayer *part[2] = { _wordsOn ? _words.layer : _controls.layer, _wordsKey.layer };
	for (int i = 0; i < 2; i++) LandFade(part[i], s, t0, t1, in ? 0 : 1, in ? 1 : 0, in ? 70 : 0, in ? 0 : 70);
}
- (void)readWords { [_words setSong:PathOf(_song)]; [self times]; }

/* From the back of a cover to the left side. The song begins when the cover has arrived: opening it is heavy work. */
- (void)openSong:(int)song then:(void (^)(void))then {
	_first = [then copy];
	_busy = YES;
	self.hidden = YES;                                      /* until its picture is ready the list stays seen */
	LandReady(song, ^{
		if (_over) return;
		_song = song;
		[self write:song on:_front];
		[self shoot];
		self.hidden = NO;
		[_below cover:NO];
		_controls.layer.opacity = _wordsKey.layer.opacity = 0;
		[self move:^{
			LandPose (^way)(double) = ^LandPose(double t) {
				double k = InOut(t);
				LandPose p = LandRest;
				p.x = Mixed(LandListX, LandX, k); p.y = Mixed(LandListY, LandY, k);
				p.w = p.h = Mixed(LandListSide, LandSide, k);
				p.ry = 180 * (1 - k); p.z = -20 * sin(M_PI * k);
				return p;
			};
			_face[_front].hidden = _back.hidden = _mirror[_front].hidden = NO;
			LandRun(_face[_front], LandOpen, NO, way);
			LandRun(_back, LandOpen, YES, way);
			LandFade(_ground, LandOpen, 0, 0.55, 0, 1, 0, 0);
			LandFade(_mirror[_front], LandOpen, 0.6, 1, 0, 1, 0, 0);
			[self side:YES seconds:LandOpen from:0.45 to:1];
		} then:^{ [self start]; _ready = -1; [self rest]; }];
	});
}
/* From the cover of Now Playing, while the phone turns: with the words if the song has them. */
- (void)openPage:(int)d {
	_busy = YES;
	int song = current;
	self.hidden = YES;
	LandReady(song, ^{
		if (_over) return;
		_song = song;
		[self write:song on:_front];
		self.hidden = NO;
		_wantsWords = YES;
		_wordsOn = _wordsKey.selected = [HD2LyricsView knows:PathOf(song)];
		if (_wordsOn) [self readWords];
		[self move:^{
			_face[_front].hidden = _mirror[_front].hidden = NO;
			LandRun(_face[_front], LandOpen, NO, ^LandPose(double t) {
				double k = InOut(t);
				LandPose p = LandRest;
				p.x = Mixed(400 - d * 27, LandX, k); p.y = Mixed(240, LandY, k);
				p.w = p.h = Mixed(480, LandSide, k);
				p.rz = -90 * d * (1 - k); p.ry = 26 * d * sin(M_PI * k);
				return p;
			});
			LandFade(_mirror[_front], LandOpen, 0.6, 1, 0, 1, 0, 0);
			[self side:YES seconds:LandOpen from:0.5 to:1];
		} then:^{ [self rest]; }];
	});
}
/* The old cover goes, the next one comes. */
- (void)change:(int)song way:(int)d then:(void (^)(void))done {
	int old = _front, new = !_front;
	double ry0 = _ry, rx0 = _rx;
	void (^then)(void) = [[done copy] autorelease];
	_busy = YES;
	[self unwatch];
	LandReady(song, ^{
		if (_over) return;
		_rx = _ry = 0;
		[self write:song on:new];
		_song = song;
		_ready = -1;
		BOOL was = _wordsOn, will = _wantsWords && [HD2LyricsView knows:PathOf(song)];
		[self move:^{
			_face[new].hidden = _mirror[new].hidden = NO;
			[_stage insertSublayer:_face[new] above:_face[old]];
			LandRun(_face[old], LandChange, NO, ^LandPose(double t) {
				double k = Out(t);
				LandPose p = LandRest;
				p.x -= 330 * d * k; p.ry = Mixed(ry0, 34 * d, k); p.rx = rx0 * (1 - k); p.light = 1 - k;
				return p;
			});
			LandRun(_face[new], LandChange, NO, ^LandPose(double t) {
				double k = Out(t);
				LandPose p = LandRest;
				p.x += 330 * d * (1 - k); p.ry = -50 * d * (1 - k); p.light = MIN(1, 0.15 + 1.3 * k);
				return p;
			});
			LandFade(_mirror[old], LandChange, 0, 0.35, _mirror[old].opacity, 0, 0, 0);
			LandFade(_mirror[new], LandChange, 0.6, 1, 0, 1, 0, 0);
			LandFade(_names[old].layer, LandChange, 0, 0.45, _names[old].layer.opacity, 0, 0, 0);
			LandFade(_names[new].layer, LandChange, 0.4, 1, 0, 1, 0, 0);
			if (was) LandFade(_words.layer, LandChange, 0, 0.45, 1, 0, 0, 0);
			_front = new;
		} then:^{
			if (then) then();
			if (was || will) {
				_wordsOn = _wordsKey.selected = _controls.hidden = will;
				if (will) {
					[self readWords];
					if (!_words.superview) [self insertSubview:_words belowSubview:_wordsKey];
				} else [_words removeFromSuperview];
				[CATransaction begin];
				[CATransaction setDisableActions:YES];
				LandFade(will ? _words.layer : _controls.layer, 0.2, 0, 1, 0, 1, 0, 0);
				[CATransaction commit];
			}
			[self rest];
		}];
	});
}
/* The finger let go without a change: a spring, worked out beforehand. */
- (void)swingBack {
	enum { Steps = 45 };
	double at[2 * (Steps + 1)], *all = at;
	for (int i = 0; i <= Steps; i++) {
		at[2 * i] = _rx; at[2 * i + 1] = _ry;
		_vx += (-150 * _rx - 15 * _vx) / 60; _vy += (-150 * _ry - 15 * _vy) / 60;
		_rx += _vx / 60; _ry += _vy / 60;
	}
	at[2 * Steps] = at[2 * Steps + 1] = 0;
	_rx = _ry = _vx = _vy = 0;
	float m = _mirror[_front].opacity;
	[self move:^{                                           /* called before this method ends: the numbers are still there */
		LandRun(_face[_front], Steps / 60.0, NO, ^LandPose(double t) {
			int i = (int)lround(t * Steps);
			LandPose p = LandRest;
			p.rx = all[2 * i]; p.ry = all[2 * i + 1];
			return p;
		});
		LandFade(_mirror[_front], Steps / 60.0, 0.2, 0.6, m, 1, 0, 0);
	} then:^{ [self rest]; }];
}
/* The same way back to the songs of the album. */
- (void)leave {
	if (_ready != _song) [self shoot];
	double rx0 = _rx, ry0 = _ry;
	_rx = _ry = 0;
	[_below cover:NO];
	[self move:^{
		LandPose (^way)(double) = ^LandPose(double t) {
			double k = 1 - InOut(t);
			LandPose p = LandRest;
			p.x = Mixed(LandListX, LandX, k); p.y = Mixed(LandListY, LandY, k);
			p.w = p.h = Mixed(LandListSide, LandSide, k);
			p.ry = 180 * (1 - k) + ry0 * k; p.rx = rx0 * k; p.z = -20 * sin(M_PI * k);
			return p;
		};
		_back.hidden = NO;
		LandRun(_face[_front], LandOpen, NO, way);
		LandRun(_back, LandOpen, YES, way);
		LandFade(_mirror[_front], LandOpen, 0, 0.35, _mirror[_front].opacity, 0, 0, 0);
		LandFade(_ground, LandOpen, 0.45, 1, 1, 0, 0, 0);
		[self side:NO seconds:LandOpen from:0 to:0.5];
	} then:^{ [_below landGone]; }];
}
/* Cover Flow below stands at the album of this song, turned over, and its back is kept as one picture. */
- (void)shoot {
	if (_song < 0) return;
	CGImageRef i = [_below backOf:_song];
	if (!i) return;
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	_back.contents = (id)i;
	[CATransaction commit];
	_ready = _song;
}
- (void)settle { if (!_busy && !_finger && !_over && _ready != _song) [self shoot]; }

/* ---- buttons ---- */
- (void)toggle { if (player) [engine toggle]; else [engine begin]; }
- (BOOL)go:(int)d {
	if (_song != current || [queue count] < 2) return NO;
	int to = Step(d);
	[self change:to way:d then:^{ if (current != to) [engine open:to]; }];
	return YES;
}
- (void)next { if (!_busy && ![self go:1]) [engine next]; }
- (void)previous {                                              /* Apple's rule: first back to the start of the song */
	if (_busy) return;
	_way = -1;
	if (player.currentTime > 3 || ![self go:-1]) { [engine previous]; _way = 0; [self watch]; }
}
- (void)changed {                                               /* the player has begun, stopped, or gone on to another song by itself */
	if (_busy || _finger || _over || current < 0) return;   /* rest and the end of the finger look again */
	if (_song != current) {
		int d = _way < 0 ? -1 : 1;
		_way = 0;
		[self change:current way:d then:nil];
	} else [self watch];
}
- (void)switchWords {
	if (_busy) return;
	_wantsWords = _wordsOn = !_wordsOn;
	_wordsKey.selected = _wordsOn;
	if (_wordsOn) {
		[self readWords];
		[self insertSubview:_words belowSubview:_wordsKey];
	} else [self times];
	_controls.hidden = NO;
	[self move:^{
		LandFade(_controls.layer, 0.25, 0, 1, _wordsOn ? 1 : 0, _wordsOn ? 0 : 1, 0, 0);
		LandFade(_words.layer, 0.25, 0, 1, _wordsOn ? 0 : 1, _wordsOn ? 1 : 0, 0, 0);
	} then:^{
		if (_wordsOn) _controls.hidden = YES;
		else [_words removeFromSuperview];
		_controls.layer.opacity = 1;
		[self rest];
	}];
}
- (void)hold { _scrubbing = YES; }
- (void)drop {
	if (_song == current) player.currentTime = _bar.value * player.duration;
	_scrubbing = NO;
	[engine tell];
	[self watch];
}

/* ---- the finger on the cover ---- */
- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)event;
	UITouch *t = [touches anyObject];
	CGPoint p = [t locationInView:self];
	if (_busy || _finger || p.x > 400) return;
	_finger = t;
	_from = p;
	_began = _last = t.timestamp;
	_rx = _ry = _vx = _vy = 0;
}
- (void)touchesMoved:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)event;
	if (!_finger || ![touches containsObject:_finger]) return;
	CGPoint p = [_finger locationInView:self];
	double y = Soft(-(p.x - _from.x) * 0.205), x = Soft((p.y - _from.y) * 0.205), dt = MAX(0.008, _finger.timestamp - _last);
	_vx = MIN(400, MAX(-400, 0.6 * _vx + 0.4 * (x - _rx) / dt));
	_vy = MIN(400, MAX(-400, 0.6 * _vy + 0.4 * (y - _ry) / dt));
	_rx = x; _ry = y;
	_last = _finger.timestamp;
	LandPose now = LandRest;
	now.rx = _rx; now.ry = _ry;
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	LandPlace(_face[_front], now, NO);
	_mirror[_front].opacity = (float)MAX(0, 1 - (fabs(_rx) + fabs(_ry)) / 12);
	[CATransaction commit];
}
- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)event;
	if (!_finger || ![touches containsObject:_finger]) return;
	CGPoint p = [_finger locationInView:self];
	double dx = p.x - _from.x, dy = p.y - _from.y;
	BOOL quick = _finger.timestamp - _began <= 22 / 60.0;
	if (_finger.timestamp - _last > 0.1) _vx = _vy = 0;
	_finger = nil;
	if (dy > (quick ? 56 : 130) && dy > 1.8 * fabs(dx)) { [self leave]; return; }
	if (fabs(dx) > (quick ? 70 : 160) && fabs(dx) > 1.8 * fabs(dy) && [self go:dx < 0 ? 1 : -1]) return;
	if (_rx != 0 || _ry != 0) [self swingBack];
	else [self rest];
}
- (void)touchesCancelled:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)event;
	if (!_finger || ![touches containsObject:_finger]) return;
	_finger = nil;
	[self swingBack];
}
- (void)lie:(BOOL)left {
	self.center = CGPointMake(160, 240);
	self.transform = CGAffineTransformScale(CGAffineTransformMakeRotation(left ? (float)M_PI_2 : (float)-M_PI_2), 480 / 800.f, 320 / 480.f);
}
@end
/* The list itself stays upright, as Apple's does: on its side the phone shows Cover Flow. */
@interface Upright : UINavigationController
@end
@implementation Upright
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end

/* The lists of our own Music player as in iOS 6: tabs, light bars, index letters, search, Shuffle row, covers, artists, genres, composers, playlists.
 * Part of music-own.m: edits.py puts it where SongList was. Words and pictures are read from Apple's iPodUI.framework on the phone, nothing of it is copied.
 * Reads songs and .m3u files only; no file is written, moved or deleted. */

/* ---- Now Playing ---- */
/* Apple's picture, or our own drawing if it is not there. */
static UIImage *Glyph(int sign) {
	static NSString *const names[] = { @"previous", @"play", @"pause", @"next" };
	UIImage *i = sign <= SignNext ? Look([@"now-playing-transport-" stringByAppendingString:names[sign]]) : nil;
	return i ? i : Sign(sign);
}
/* Apple's own controls, made by name from MediaPlayer on the phone; the numbers are those of iPodUI's bars. */
@interface UISlider (AppleOwn)
- (id)initWithFrame:(CGRect)frame style:(int)style;
- (void)setDuration:(double)seconds;
- (void)setAllowsScrubbing:(BOOL)on;
- (void)setAllowsDetailScrubbing:(BOOL)on;
- (void)setTimeLabelInsets:(UIEdgeInsets)insets;
- (void)setDelegate:(id)delegate;
- (NSString *)localizedScrubSpeedText;
@end
@interface MPVolumeView (AppleOwn)
- (BOOL)isShowingRouteButton;
@end
@interface UIControl (AppleTitles)
- (void)setTitles:(NSArray *)titles;
- (void)setMarqueeScrollableIndex:(unsigned)index;
- (void)setMarqueeScrollingActive:(BOOL)on;
@end
static NSBundle *Media(void) { return [NSBundle bundleForClass:[MPVolumeView class]]; }
enum { TopBar = 64, LowBar = 96 };

@interface NowPlaying : UIViewController {
	UIImageView *_cover;
	UIView *_flip, *_sides[3];
	int _side;
	Tracks *_tracks;
	UIButton *_turn;
	HD2LyricsView *_words;
	UILabel *_count, *_speed, *_help;
	UIControl *_names;                      /* MPPlaybackTitlesView: artist, title (it runs when it is too long), album */
	UISlider *_place, *_volume;             /* MPDetailSlider with its own time labels, MPVolumeSlider */
	MPVolumeView *_route;                   /* only for its button: where the sound goes */
	UIButton *_play, *_again, *_mix;
	NSTimer *_timer;
	int _shown, _pictured, _second;
	double _long;                           /* what the slider was told */
	double _asked;                          /* seconds the finger wants, -1 = none */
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
- (UIButton *)button:(int)sign x:(float)x action:(SEL)action in:(UIView *)view {          /* x = its middle */
	UIButton *b = TransportButton(action);
	b.frame = CGRectMake(x - 50, 0, 100, 48);
	b.showsTouchWhenHighlighted = YES;
	[b setImage:Glyph(sign) forState:UIControlStateNormal];
	[b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
	[view addSubview:b];
	return b;
}
- (UIButton *)small:(CGRect)frame action:(SEL)action in:(UIView *)view {
	UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
	b.frame = frame;
	b.showsTouchWhenHighlighted = YES;
	[b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
	[view addSubview:b];
	return b;
}
- (void)modes {
	[_again setImage:Look(again == 2 ? @"now-playing-transport-repeat-1" : again ? @"now-playing-transport-repeat-on" : @"now-playing-transport-repeat-off") forState:UIControlStateNormal];
	[_mix setImage:Look(shuffled ? @"now-playing-transport-shuffle-on" : @"now-playing-transport-shuffle-off") forState:UIControlStateNormal];
}
- (void)repeat { SetAgain((again + 1) % 3); [self modes]; }
- (void)mix { SetShuffle(!shuffled); [self modes]; [self number]; [engine tell]; }
- (void)number { _count.text = [NSString stringWithFormat:Own(@"%d of %d", @"\u7b2c %d \u9996\uff0c\u5171 %d \u9996", @"\u7b2c %d \u9996\uff0c\u5171 %d \u9996", @"%d/%d"), Place() + 1, (int)[queue count]]; }
- (UIView *)bar:(CGRect)frame look:(NSString *)name in:(UIView *)view mask:(UIViewAutoresizing)mask {
	UIImageView *bar = [[[UIImageView alloc] initWithFrame:frame] autorelease];
	bar.image = [Look(name) stretchableImageWithLeftCapWidth:0 topCapHeight:0];
	if (!bar.image) bar.backgroundColor = [UIColor colorWithWhite:0 alpha:0.72f];
	bar.userInteractionEnabled = YES;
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
	_flip = [[UIView alloc] initWithFrame:CGRectMake(0, 0, w, h)];
	[v addSubview:_flip];
	for (int i = 0; i < 3; i++) {
		_sides[i] = [[UIView alloc] initWithFrame:_flip.bounds];
		_sides[i].backgroundColor = [UIColor blackColor];
	}
	_side = 0;
	[_flip addSubview:_sides[0]];
	_cover = [[UIImageView alloc] initWithFrame:CGRectZero];
	[_sides[0] addSubview:_cover];
	[_sides[0] addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(words)] autorelease]];
	CGRect clear = CGRectMake(0, TopBar, w, h - TopBar - LowBar);              /* what the bars leave free */
	_tracks = [[Tracks alloc] initWithFrame:clear];
	[_sides[1] addSubview:_tracks];
	_words = [[HD2LyricsView alloc] initWithFrame:clear];
	[_sides[2] addSubview:_words];
	[_sides[2] addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(words)] autorelease]];
	_turn = [[UIButton buttonWithType:UIButtonTypeCustom] retain];
	_turn.frame = CGRectMake(0, 0, 34, 30);
	[_turn addTarget:self action:@selector(album) forControlEvents:UIControlEventTouchUpInside];
	self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithCustomView:_turn] autorelease];

	UIButton *back = [UIButton buttonWithType:UIButtonTypeCustom];          /* an arrow without words, as Apple's on this page */
	back.frame = CGRectMake(0, 0, 43, 30);
	[back setBackgroundImage:Look(@"now-playing-nav-bar-back") forState:UIControlStateNormal];
	back.accessibilityLabel = T(@"NO_CONTEXT_NAVTITLE_SONGS");
	[back addTarget:self action:@selector(leave) forControlEvents:UIControlEventTouchUpInside];
	if (Look(@"now-playing-nav-bar-back")) self.navigationItem.leftBarButtonItem = [[[UIBarButtonItem alloc] initWithCustomView:back] autorelease];

	UIView *top = [self bar:CGRectMake(0, 0, w, TopBar) look:@"now-playing-overlay-bg" in:v mask:UIViewAutoresizingNone];
	UIColor *soft = [UIColor colorWithWhite:0.757f alpha:1];
	UILabel *text[3];
	for (int i = 0; i < 3; i++) {
		text[i] = [[self label:CGRectMake(20, i == 2 ? 40 : 0, w - 40, 14) size:11 color:soft in:top] retain];
		text[i].shadowColor = [UIColor blackColor];
		text[i].shadowOffset = CGSizeMake(0, -1);
		text[i].alpha = i ? 0 : 1;
	}
	_count = text[0]; _speed = text[1]; _help = text[2];
	NSString *help = [Media() localizedStringForKey:@"DETAIL_SCRUB_INSTRUCTIONS" value:@"" table:@"MediaPlayer"];
	_help.text = help;
	_place = [[NSClassFromString(@"MPDetailSlider") alloc] initWithFrame:CGRectMake(2, 11, w - 6, 24) style:5];
	[_place setTimeLabelInsets:UIEdgeInsetsMake(0, -6, 0, 6)];
	[_place setAllowsScrubbing:YES];
	[_place setAllowsDetailScrubbing:YES];
	[_place setDelegate:self];
	[top addSubview:_place];
	_again = [[self small:CGRectMake(17 - 12, 35 - 6, 21 + 24, 28) action:@selector(repeat) in:top] retain];
	_mix = [[self small:CGRectMake(w - 17 - 19 - 13, 35 - 6, 19 + 26, 28) action:@selector(mix) in:top] retain];
	[self modes];

	UIView *low = [self bar:CGRectMake(0, h - LowBar, w, LowBar) look:@"now-playing-transport-bg" in:v mask:UIViewAutoresizingFlexibleTopMargin];
	for (int i = 0; i < 2; i++) {
		UIImageView *line = [[[UIImageView alloc] initWithImage:Look(@"now-playing-transport-divider")] autorelease];
		line.frame = CGRectMake(i ? 214 : 104, 2, 2, 49);
		[low addSubview:line];
	}
	[self button:SignPrevious x:49 action:@selector(previous) in:low];
	_play = [[self button:SignPause x:160 action:@selector(toggle) in:low] retain];
	[self button:SignNext x:272 action:@selector(next) in:low];
	_volume = [[NSClassFromString(@"MPVolumeSlider") alloc] initWithFrame:CGRectMake(46, 68, w - 92, 23) style:4];
	[low addSubview:_volume];
	_route = [[MPVolumeView alloc] initWithFrame:CGRectMake(252, 58, 44, 30)];
	_route.showsVolumeSlider = NO;
	[_route setRouteButtonImage:Look(@"now-playing-transport-airplay-off") forState:UIControlStateNormal];
	[_route setRouteButtonImage:Look(@"now-playing-transport-airplay-on") forState:UIControlStateSelected];
	[low addSubview:_route];
	[self routes];

	_names = [[NSClassFromString(@"MPPlaybackTitlesView") alloc] initWithFrame:CGRectMake(0, 0, 200, 44)];
	[_names setMarqueeScrollableIndex:1];
	self.navigationItem.titleView = _names;
	_asked = -1;
	_shown = _pictured = -1;
}
- (void)leave { [self.navigationController popViewControllerAnimated:YES]; }
/* The slider for the volume is shorter while there is a choice of outputs (Bluetooth). */
- (void)routes {
	BOOL choice = [_route isShowingRouteButton];
	float w = _volume.superview.bounds.size.width, high = [_volume sizeThatFits:CGSizeMake(w - 92, 40)].height;
	CGRect r = CGRectMake(46, 68, w - (choice ? 126 : 92), high > 0 ? high : 23);
	if (!CGRectEqualToRect(_volume.frame, r)) _volume.frame = r;
}
/* The button: a list, or the small cover while the list is seen. */
- (void)sign {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(34, 30), NO, 0);
	CGContextRef c = UIGraphicsGetCurrentContext();
	[Look(@"now-playing-nav-bar-flip-bg") drawAtPoint:CGPointZero];
	if (_side == 1) {
		CGRect box = CGRectMake(3, 2, 28, 25);
		CGContextSaveGState(c);
		[[UIBezierPath bezierPathWithRoundedRect:box cornerRadius:2] addClip];
		[_cover.image drawInRect:box];
		CGContextRestoreGState(c);
	} else [Look(@"now-playing-nav-bar-flip") drawAtPoint:CGPointZero];
	[_turn setImage:UIGraphicsGetImageFromCurrentImageContext() forState:UIControlStateNormal];
	UIGraphicsEndImageContext();
}
- (void)turnTo:(int)side {
	if (side == _side) return;
	UIView *from = _sides[_side], *to = _sides[side];
	_side = side;
	Draw(to.layer);
	AsPicture(from, YES);
	AsPicture(to, YES);
	[UIView transitionFromView:from toView:to duration:0.5
	                   options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft
	                completion:^(BOOL done) { (void)done; AsPicture(from, NO); AsPicture(to, NO); }];
	[UIView transitionWithView:_turn duration:0.5 options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft
	                animations:^{ [self sign]; } completion:NULL];
}
- (void)album {
	if (_side != 1 && current >= 0) [_tracks setAlbum:[Albums() objectAtIndex:AlbumOf(current)]];
	[self turnTo:_side == 1 ? 0 : 1];
}
- (void)words {
	if (_side == 2) { [self turnTo:0]; return; }
	[_words setTime:player.currentTime playing:player.playing];
	[self turnTo:2];
}
- (void)show {
	if (current < 0) return;
	Song *s = [songs objectAtIndex:current];
	if (_shown != current) {
		_shown = current;
		[_tracks setAlbum:[Albums() objectAtIndex:AlbumOf(current)]];
		[_words setSong:s->_path];
		[self sign];
		[_names setTitles:[NSArray arrayWithObjects:s->_artist ? s->_artist : @"", s->_title, s->_album ? s->_album : @"", nil]];
		[_names setMarqueeScrollingActive:!flowCovers];
		_long = -1;
	}
	[self number];
	[self modes];
	[_play setImage:Glyph(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal];
	[self picture];
	[self tick];
}
/* The cover of the last song stays until the new one is ready. */
- (void)picture {
	if (!coverCame || artworkOf != current || _pictured == current) return;
	_pictured = current;
	UIImage *image = cover ? cover : NoteCover();
	_cover.image = image;
	float w = _flip.bounds.size.width, by = w / MAX(image.size.width, image.size.height);
	_cover.bounds = CGRectMake(0, 0, image.size.width * by, image.size.height * by * GLASS);     /* square on the glass */
	_cover.center = CGPointMake(w / 2, (_flip.bounds.size.height - LowBar) / 2);           /* the upper bar lies over the cover, as Apple's */
	[_words setCover:image];
	[self sign];
	[self performSelector:@selector(ready) withObject:nil afterDelay:0.3];
}
- (void)ready { for (int i = 1; i < 3; i++) if (i != _side) Draw(_sides[i].layer); }
/* Nothing is drawn while nobody can see it: in the background, or under the player on its side. */
- (void)tick {
	if (flowCovers || [UIApplication sharedApplication].applicationState == UIApplicationStateBackground) return;
	double length = player.duration, at = player.currentTime;
	_second = (int)at;
	[self routes];
	if (!_dragging) {
		if (length != _long) { _long = length; [_place setDuration:length]; }
		[_place setValue:at animated:NO];
	}
	if (_side == 2) [_words setTime:at playing:player.playing];
}
/* The timer: nothing on the page changes before the next second does. */
- (void)beat { if (flowCovers) return; if ((int)player.currentTime != _second) [self tick]; else if (!player.playing) [self routes]; }
/* MPDetailSlider: the finger may slide down to move slower, Apple's words say how slow. The song goes there when the finger leaves. */
- (void)scrubs:(BOOL)on {
	_dragging = on;
	_speed.text = [_place localizedScrubSpeedText];
	[UIView animateWithDuration:0.25 animations:^{
		_count.alpha = _again.alpha = _mix.alpha = on ? 0 : 1;
		_speed.alpha = _help.alpha = on ? 1 : 0;
	}];
}
- (void)detailSliderTrackingDidBegin:(id)slider { (void)slider; _asked = -1; [self scrubs:YES]; }
- (void)detailSliderTrackingDidEnd:(id)slider {
	(void)slider;
	if (_asked >= 0) [self seek:_asked];
	[self scrubs:NO];
	[self tick];
}
- (void)detailSliderTrackingDidCancel:(id)slider { (void)slider; _asked = -1; [self scrubs:NO]; [self tick]; }
- (void)detailSlider:(id)slider didChangeValue:(float)seconds { (void)slider; if (_dragging) _asked = seconds; else [self seek:seconds]; }
- (void)detailSlider:(id)slider didChangeScrubSpeed:(int)speed { (void)slider; (void)speed; _speed.text = [_place localizedScrubSpeedText]; }
- (void)seek:(double)seconds {
	_asked = -1;
	player.currentTime = MAX(0, MIN(seconds, player.duration - 0.2));
	[engine tell];
}
- (void)toggle { [engine toggle]; }
- (void)next { [engine next]; }
- (void)previous { [engine previous]; [self tick]; }
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(show) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(tick) name:Scanned object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(picture) name:CoverCame object:nil];
	UINavigationBar *bar = self.navigationController.navigationBar;         /* dark here, light in the lists */
	bar.barStyle = UIBarStyleBlack;
	bar.shadowImage = [[[UIImage alloc] init] autorelease];
	[bar setBackgroundImage:Look(@"now-playing-nav-bar") forBarMetrics:UIBarMetricsDefault];
	[_names setMarqueeScrollingActive:!flowCovers];
	NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
	[c addObserver:self selector:@selector(under) name:FlowComes object:nil];
	[c addObserver:self selector:@selector(awake) name:FlowGoes object:nil];
	[c addObserver:self selector:@selector(awake) name:UIApplicationDidBecomeActiveNotification object:nil];
	[c addObserver:self selector:@selector(stopTimer) name:UIApplicationDidEnterBackgroundNotification object:nil];
	[self startTimer];
	[self show];
}
- (void)stopTimer { [_timer invalidate]; _timer = nil; }
- (void)startTimer {
	[self stopTimer];
	if (!flowCovers) _timer = [NSTimer scheduledTimerWithTimeInterval:0.5 target:self selector:@selector(beat) userInfo:nil repeats:YES];
}
- (void)under {                                 /* the player on its side comes over this page */
	[self stopTimer];
	[_words setTime:player.currentTime playing:NO];
	[self performSelector:@selector(still) withObject:nil afterDelay:0.5];
}
- (void)still { if (flowCovers) [_names setMarqueeScrollingActive:NO]; }
- (void)awake {                                 /* seen again */
	if (flowCovers) return;
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(still) object:nil];
	[_names setMarqueeScrollingActive:YES];
	[self startTimer];
	[self tick];
}
- (void)viewWillDisappear:(BOOL)animated {
	[super viewWillDisappear:animated];
	[self stopTimer];
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(still) object:nil];
	[_names setMarqueeScrollingActive:NO];
	[[NSNotificationCenter defaultCenter] removeObserver:self];
}
@end

/* ---- groups: artists, genres, composers, playlists are Album objects too ---- */
@interface Song (Names)
- (NSString *)name;
@end
@implementation Song (Names)
- (NSString *)name { return _title ? _title : @""; }
@end
@interface Album (Names)
- (NSString *)name;
@end
@implementation Album (Names)
- (NSString *)name { return _name ? _name : @""; }
@end

enum { ByArtist, ByGenre, ByComposer };
static NSArray *Groups(int by) {
	static NSMutableArray *kept[3];
	if (kept[by]) return kept[by];
	if (reading) return [NSArray array];
	kept[by] = [[NSMutableArray alloc] init];
	NSMutableDictionary *known = [NSMutableDictionary dictionary];
	for (int i = 0; i < (int)[songs count]; i++) {
		Song *s = [songs objectAtIndex:i];
		NSString *name = by == ByArtist ? s->_artist : by == ByGenre ? s->_genre : s->_composer;
		if (![name length]) { if (by != ByArtist) continue; name = T(@"UNKNOWN_ARTIST"); }
		Album *a = [known objectForKey:[name lowercaseString]];
		if (!a) {
			a = [[[Album alloc] init] autorelease];
			a->_name = [name copy];
			a->_tracks = [[NSMutableArray alloc] init];
			[known setObject:a forKey:[name lowercaseString]];
			[kept[by] addObject:a];
		}
		[a->_tracks addObject:[NSNumber numberWithInt:i]];
	}
	return kept[by];
}
/* .m3u / .m3u8 in Media/Music: a line is a file name or a path; only songs that the player has are taken. */
static NSArray *Playlists(void) {
	static NSMutableArray *all;
	if (all) return all;
	if (reading) return [NSArray array];
	all = [[NSMutableArray alloc] init];
	NSString *place = @"/private/var/mobile/Media/Music";
	NSMutableDictionary *where = [NSMutableDictionary dictionary];
	for (int i = 0; i < (int)[songs count]; i++)
		[where setObject:[NSNumber numberWithInt:i] forKey:[[[((Song *)[songs objectAtIndex:i])->_path lastPathComponent] precomposedStringWithCanonicalMapping] lowercaseString]];
	for (NSString *file in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:place error:NULL]) {
		if (![[[file pathExtension] lowercaseString] hasPrefix:@"m3u"]) continue;
		NSString *path = [place stringByAppendingPathComponent:file];
		if ([[[NSFileManager defaultManager] attributesOfItemAtPath:path error:NULL] fileSize] > 1 << 20) continue;
		NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
		if (!text) text = [NSString stringWithContentsOfFile:path encoding:NSWindowsCP1252StringEncoding error:NULL];
		Album *a = [[[Album alloc] init] autorelease];
		a->_name = [[file stringByDeletingPathExtension] copy];
		a->_tracks = [[NSMutableArray alloc] init];
		for (NSString *line in [text componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]]) {
			line = [[line stringByReplacingOccurrencesOfString:@"\\" withString:@"/"] lastPathComponent];
			NSNumber *n = [line hasPrefix:@"#"] ? nil : [where objectForKey:[[line precomposedStringWithCanonicalMapping] lowercaseString]];
			if (n && ![a->_tracks containsObject:n]) [a->_tracks addObject:n];
		}
		[all addObject:a];
	}
	[all sortUsingSelector:@selector(order:)];
	return all;
}

/* ---- small covers for the lists: made beside the main thread, the row that came last first, the newest 200 are kept (17 KB each) ---- */
static NSString *const SmallCame = @"HD2SmallCame";
static NSCache *listCovers;
static NSMutableArray *asked;                   /* the newest last; @synchronized */
static void ListForget(void) { [listCovers removeAllObjects]; }
static NSNumber *making;
static void ListNext(void);
/* The rows that were still waiting when the app went away. */
static void ListAwake(void) {
	int n;
	if (!asked) return;
	@synchronized(asked) { n = (int)[asked count]; }
	while (n-- > 0) ListNext();
}
static UIImage *ListCover(int song) {
	if (!listCovers) { listCovers = [[NSCache alloc] init]; listCovers.countLimit = 200; asked = [[NSMutableArray alloc] init]; }
	NSNumber *row = [NSNumber numberWithInt:song];
	UIImage *i = [listCovers objectForKey:row];
	if (i) return i;
	BOOL there;
	@synchronized(asked) {
		there = [asked containsObject:row] || [making isEqual:row];
		if (![making isEqual:row]) { [asked removeObject:row]; [asked addObject:row]; }
		while ([asked count] > 24) [asked removeObjectAtIndex:0];       /* rows that went by; they ask again when they come back */
	}
	if (!there) ListNext();
	return nil;
}
static void ListNext(void) {
	dispatch_async(Late(), ^{
		if (asleep) return;                     /* nobody sees the list: ListAwake asks again */
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		NSNumber *key;
		@synchronized(asked) {
			key = [[asked lastObject] retain];
			if (key) { making = key; [asked removeLastObject]; }
		}
		if (!key) { [pool release]; return; }
		NSString *path = ((Song *)[songs objectAtIndex:[key intValue]])->_path;
		UIImage *raw = SmallCover(path, 74), *made = nil;
		if (raw) {                              /* 44 x 40 points = 66 x 66 pixels, square on the glass; drawn here, not while the list moves */
			CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
			CGContextRef c = CGBitmapContextCreate(NULL, 66, 66, 8, 66 * 4, space, (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
			CGColorSpaceRelease(space);
			if (c) {
				CGContextDrawImage(c, CGRectMake(0, 0, 66, 66), raw.CGImage);
				CGImageRef p = CGBitmapContextCreateImage(c);
				CGContextRelease(c);
				made = [[UIImage alloc] initWithCGImage:p];
				CGImageRelease(p);
			}
		}
		[pool release];
		dispatch_async(dispatch_get_main_queue(), ^{
			UIImage *put = made ? made : Look(@"CoverFlowPlaceHolder44");
			@synchronized(asked) { if (making == key) making = nil; }
			if (put) { [listCovers setObject:put forKey:key]; [[NSNotificationCenter defaultCenter] postNotificationName:SmallCame object:key]; }
			[made release];
			[key release];
		});
	});
}

/* ---- a row ---- */
@interface Row : UITableViewCell {
@public
	UIImageView *_art;
	int _song;                              /* whose cover; -1 = none */
	BOOL _found;                            /* a row of the search: 56 high */
}
- (void)coverOf:(int)song;
- (void)name:(NSString *)name under:(NSString *)under;
@end
@implementation Row
- (id)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString *)name {
	if ((self = [super initWithStyle:style reuseIdentifier:name])) {
		_song = -1;
		self.textLabel.font = [UIFont boldSystemFontOfSize:18];
		self.detailTextLabel.font = [UIFont systemFontOfSize:14];
		[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(came:) name:SmallCame object:nil];
	}
	return self;
}
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; [_art release]; [super dealloc]; }
- (void)name:(NSString *)name under:(NSString *)under {
	self.textLabel.font = [UIFont boldSystemFontOfSize:[under length] ? 18 : 20];
	self.textLabel.text = name;
	self.detailTextLabel.text = [under length] ? under : nil;
	[self setNeedsLayout];
}
- (void)came:(NSNotification *)n { if (_song >= 0 && [[n object] intValue] == _song) _art.image = ListCover(_song); }
- (void)coverOf:(int)song {
	_song = song;
	if (song >= 0 && !_art) { _art = [[UIImageView alloc] initWithFrame:CGRectZero]; [self.contentView addSubview:_art]; }
	_art.hidden = song < 0;
	if (song < 0) return;
	UIImage *i = ListCover(song);
	_art.image = i ? i : Look(@"CoverFlowPlaceHolder44");
}
- (void)layoutSubviews {
	[super layoutSubviews];
	float h = self.contentView.bounds.size.height, w = self.contentView.bounds.size.width, x = 11;
	if (_song >= 0) {
		_art.frame = CGRectMake(0, 0, floorf((h - 1) / GLASS), h - 1);  /* square on the glass, at the edge as Apple's */
		x = CGRectGetMaxX(_art.frame) + 9;
	} else if (self.imageView.image) {
		CGSize s = self.imageView.image.size;
		self.imageView.frame = CGRectMake(x, floorf((h - s.height) / 2), s.width, s.height);
		x += s.width + 6;
	}
	BOOL two = [self.detailTextLabel.text length] > 0;
	self.textLabel.frame = CGRectMake(x, two ? _found ? 7 : 0 : floorf((h - 24) / 2), w - x - 11, two ? 22 : 24);
	self.detailTextLabel.frame = CGRectMake(x, _found ? 29 : 23, w - x - 11, 18);
}
@end

/* ---- what all pages have: light bar, Now Playing button ---- */
static NowPlaying *nowPage;
static BOOL PageSeen(void) { return nowPage && nowPage.isViewLoaded && nowPage.view.window; }
static void Light(UINavigationBar *bar) {
	bar.barStyle = UIBarStyleDefault;
	bar.shadowImage = Look(@"nav-bar-shadow-silver");
	[bar setBackgroundImage:Look(@"nav-bar-bg-silver") forBarMetrics:UIBarMetricsDefault];
	bar.titleTextAttributes = [NSDictionary dictionaryWithObjectsAndKeys:[UIColor colorWithWhite:0.24f alpha:1], UITextAttributeTextColor,
	                           [UIColor colorWithWhite:1 alpha:0.75f], UITextAttributeTextShadowColor, [NSValue valueWithUIOffset:UIOffsetMake(0, 1)], UITextAttributeTextShadowOffset, nil];
}
static NSDictionary *Dark(void) {
	return [NSDictionary dictionaryWithObjectsAndKeys:[UIColor colorWithWhite:0.3f alpha:1], UITextAttributeTextColor,
	        [UIColor colorWithWhite:1 alpha:0.75f], UITextAttributeTextShadowColor, [NSValue valueWithUIOffset:UIOffsetMake(0, 1)], UITextAttributeTextShadowOffset, nil];
}
@interface Page : UITableViewController {
	BOOL _heard;
}
- (void)play:(NSArray *)tracks at:(int)place;
- (void)shuffle:(NSArray *)tracks;
- (void)marks;
@end
@implementation Page
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; [super dealloc]; }
- (void)viewDidLoad {
	[super viewDidLoad];
	self.tableView.rowHeight = 45;
	UIBarButtonItem *back = [[[UIBarButtonItem alloc] initWithTitle:self.title style:UIBarButtonItemStyleBordered target:nil action:NULL] autorelease];
	[back setBackButtonBackgroundImage:Wide(@"nav-bar-back-button-silver", 14) forState:UIControlStateNormal barMetrics:UIBarMetricsDefault];
	[back setBackButtonBackgroundImage:Wide(@"nav-bar-back-button-pressed-silver", 14) forState:UIControlStateHighlighted barMetrics:UIBarMetricsDefault];
	[back setTitleTextAttributes:Dark() forState:UIControlStateNormal];
	self.navigationItem.backBarButtonItem = back;
	if (!_heard) [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(changed) name:PlayerChanged object:nil];
	_heard = YES;
	[self changed];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	Light(self.navigationController.navigationBar);
	[self changed];
	[self marks];           /* a song that changed behind another page: here the page has no window yet, and changed leaves the rows alone */
}
/* Only the mark of the playing song moves: the seen rows are asked again, no list is built anew. */
- (void)changed {
	if (player && !self.navigationItem.rightBarButtonItem) {
		UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
		b.frame = CGRectMake(0, 0, 62, 30);
		[b setBackgroundImage:Wide(@"nav-bar-now-playing-button-silver", 10) forState:UIControlStateNormal];
		[b setBackgroundImage:Wide(@"nav-bar-now-playing-button-pressed-silver", 10) forState:UIControlStateHighlighted];
		b.titleLabel.font = [UIFont boldSystemFontOfSize:10];
		b.titleLabel.numberOfLines = 2;
		b.titleLabel.textAlignment = NSTextAlignmentCenter;
		b.titleLabel.adjustsFontSizeToFitWidth = YES;
		b.titleLabel.shadowOffset = CGSizeMake(0, 1);
		b.titleEdgeInsets = UIEdgeInsetsMake(0, 4, 0, 12);
		[b setTitle:T(@"NOW_PLAYING_BUTTON_LABEL") forState:UIControlStateNormal];
		[b setTitleColor:[UIColor colorWithWhite:0.3f alpha:1] forState:UIControlStateNormal];
		[b setTitleShadowColor:[UIColor colorWithWhite:1 alpha:0.75f] forState:UIControlStateNormal];
		[b addTarget:self action:@selector(openNow) forControlEvents:UIControlEventTouchUpInside];
		self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithCustomView:b] autorelease];
	}
	if (self.isViewLoaded && self.view.window) [self marks];
}
- (void)marks { for (UITableViewCell *cell in [self.tableView visibleCells]) [self mark:cell]; }
- (void)mark:(UITableViewCell *)cell { (void)cell; }
- (void)openNow {
	if (!nowPage) { nowPage = [[NowPlaying alloc] init]; nowPage.hidesBottomBarWhenPushed = YES; }
	if (self.navigationController.topViewController != self) return;
	UINavigationController *other = nowPage.navigationController;       /* it stands in another tab: taken out there first */
	if (other && other != self.navigationController) [other popViewControllerAnimated:NO];
	[self.navigationController pushViewController:nowPage animated:YES];
}
- (void)play:(NSArray *)tracks at:(int)place {
	int song = [[tracks objectAtIndex:place] intValue];
	if (song == current && player && Queued(tracks)) { if (!player.playing) [engine toggle]; }
	else [engine play:tracks at:place];
	[self openNow];
}
- (void)shuffle:(NSArray *)tracks {
	if (![tracks count]) return;
	SetShuffle(YES);
	[engine play:tracks at:(int)arc4random_uniform([tracks count])];
	[self openNow];
}
@end

@interface ShuffleCell : UITableViewCell        /* the sign stands right behind the word */
@end
@implementation ShuffleCell
- (void)layoutSubviews {
	[super layoutSubviews];
	float h = self.contentView.bounds.size.height, w = ceilf([self.textLabel.text sizeWithFont:self.textLabel.font].width);
	CGSize s = self.imageView.image.size;
	self.textLabel.frame = CGRectMake(10, floorf((h - 24) / 2), w, 24);
	self.imageView.frame = CGRectMake(20 + w, floorf((h - s.height) / 2) + 1, s.width, s.height);
}
@end
static UITableViewCell *ShuffleRow(UITableView *t) {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"shuffle"];
	if (!cell) {
		cell = [[[ShuffleCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"shuffle"] autorelease];
		cell.textLabel.font = [UIFont boldSystemFontOfSize:20];
		cell.textLabel.text = T(@"Shuffle");
		cell.imageView.image = Look(@"shuffle_list_icon");
		cell.imageView.highlightedImage = Look(@"shuffle_list_icon_pressed");
	}
	return cell;
}

static UIImage *Fitted(UIImage *i, int side) {
	float by = side / MAX(i.size.width, i.size.height);
	CGRect r = CGRectMake(0, 0, MAX(1.f, roundf(i.size.width * by)), MAX(1.f, roundf(i.size.height * by)));
	CGContextRef c = Paper((size_t)r.size.width, (size_t)r.size.height);
	if (!c) return i;
	CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
	CGContextDrawImage(c, r, i.CGImage);
	CGImageRef made = CGBitmapContextCreateImage(c);
	CGContextRelease(c);
	i = [UIImage imageWithCGImage:made];
	CGImageRelease(made);
	return i;
}
/* The head of an album, 320 x 116: cover, artist, album, songs and minutes, a Shuffle button for this album. */
@interface AlbumHead : UIView {
	NSArray *_tracks;
	Page *_page;                            /* not retained */
}
- (id)initWithAlbum:(Album *)a page:(Page *)page width:(float)w;
@end
@implementation AlbumHead
+ (Class)layerClass { return [CAGradientLayer class]; }
- (id)initWithAlbum:(Album *)a page:(Page *)page width:(float)w {
	if (!(self = [super initWithFrame:CGRectMake(0, 0, w, 116)])) return nil;
	_tracks = [a->_tracks retain];
	_page = page;
	((CAGradientLayer *)self.layer).colors = [NSArray arrayWithObjects:(id)[UIColor colorWithWhite:0.5961f alpha:1].CGColor, (id)[UIColor colorWithWhite:0.9176f alpha:1].CGColor, nil];
	UIView *line = [[[UIView alloc] initWithFrame:CGRectMake(0, 115, w, 1)] autorelease];
	line.backgroundColor = [UIColor colorWithWhite:0.7412f alpha:1];
	[self addSubview:line];
	UIImageView *art = [[[UIImageView alloc] initWithFrame:CGRectMake(8, 10, 88 / GLASS, 88)] autorelease];
	art.image = Look(@"CoverFlowPlaceHolder44");
	[self addSubview:art];
	NSMutableArray *paths = [NSMutableArray array];
	double length = 0;
	for (NSNumber *n in _tracks) {
		Song *s = [songs objectAtIndex:[n intValue]];
		[paths addObject:s->_path];
		length += s->_length;
	}
	__block UIImageView *hold = [art retain];               /* __block: the block does not keep it, so the last release is never beside the main thread */
	dispatch_async(Beside(), ^{
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		UIImage *i = nil;
		for (NSString *p in paths) if ((i = SmallCover(p, 148))) break;
		if (MAX(i.size.width, i.size.height) > 148) i = Fitted(i, 148);
		[i retain];
		[pool release];
		dispatch_async(dispatch_get_main_queue(), ^{ if (i) hold.image = i; [i release]; [hold release]; });
	});
	int count = (int)[_tracks count], minutes = (int)(length / 60 + 0.5);
	NSString *many = count == 1 ? T(@"ALBUM_HEADER_SONG_COUNT_1") : [NSString stringWithFormat:T(@"ALBUM_HEADER_SONG_COUNT"), count];
	NSString *time = [Media() localizedStringForKey:minutes > 1 ? @"MINUTES_STRING_MINS_FORMAT" : @"MINUTES_STRING_MINS_FORMAT_1" value:@"%d" table:@"MediaPlayer"];
	if (minutes > 1) time = [NSString stringWithFormat:time, minutes];
	NSString *lines[3] = { a->_artist, a->_name, [NSString stringWithFormat:T(@"ALBUM_HEADER_SONG_COUNT_AND_DURATION_COMBINATION_FMT"), many, time] };
	static const float y[3] = { 0, 13, 38 }, high[3] = { 30, 30, 11 }, size[3] = { 12, 15, 9 }, white[3] = { 0.1765f, 0.1765f, 0.4667f };
	for (int i = 0; i < 3; i++) {
		UILabel *l = [[[UILabel alloc] initWithFrame:CGRectMake(112, y[i], w - 117, high[i])] autorelease];
		l.backgroundColor = [UIColor clearColor];
		l.font = [UIFont boldSystemFontOfSize:size[i]];
		l.textColor = [UIColor colorWithWhite:white[i] alpha:1];
		l.shadowColor = [UIColor colorWithWhite:1 alpha:0.5f];
		l.shadowOffset = CGSizeMake(0, 1);
		l.text = lines[i];
		[self addSubview:l];
	}
	if (count > 1) {
		UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
		b.frame = CGRectMake(w - 8 - 49, 116 - 14 - 30, 49, 30);
		[b setBackgroundImage:Wide(@"silver-button", 10) forState:UIControlStateNormal];
		[b setBackgroundImage:Wide(@"silver-button-pressed", 10) forState:UIControlStateHighlighted];
		[b setImage:Look(@"album-header-shuffle") forState:UIControlStateNormal];
		b.accessibilityLabel = T(@"Shuffle");
		[b addTarget:self action:@selector(mix) forControlEvents:UIControlEventTouchUpInside];
		[self addSubview:b];
	}
	return self;
}
- (void)dealloc { [_tracks release]; [super dealloc]; }
- (void)mix { [_page shuffle:_tracks]; }
@end

/* ---- the songs of an album, an artist, a genre, a playlist: one section for each album, its cover above ---- */
@interface TrackPage : Page {
	NSArray *_parts;                        /* Album; for a playlist one, in its own order and without a head */
	NSMutableArray *_all;
	BOOL _plain;
}
- (id)initWithParts:(NSArray *)parts title:(NSString *)title plain:(BOOL)plain;
@end
@implementation TrackPage
- (id)initWithParts:(NSArray *)parts title:(NSString *)title plain:(BOOL)plain {
	if ((self = [super initWithStyle:UITableViewStylePlain])) {
		_parts = [parts retain];
		_plain = plain;
		_all = [[NSMutableArray alloc] init];
		for (Album *a in parts) [_all addObjectsFromArray:a->_tracks];
		self.title = title;
	}
	return self;
}
- (void)dealloc { [_parts release]; [_all release]; [super dealloc]; }
- (void)viewDidLoad {
	[super viewDidLoad];
	if (_plain) return;
	self.tableView.separatorStyle = UITableViewCellSeparatorStyleNone;
	self.tableView.tableFooterView = [[[UIView alloc] init] autorelease];
}
- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)path { (void)t; return path.section ? 45 : 44; }
- (int)songAt:(NSIndexPath *)path { return [[((Album *)[_parts objectAtIndex:path.section - 1])->_tracks objectAtIndex:path.row] intValue]; }
- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { (void)t; return [_parts count] + 1; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section {
	(void)t;
	return section ? (NSInteger)[((Album *)[_parts objectAtIndex:section - 1])->_tracks count] : [_all count] > 1 && (_plain || [_parts count] > 1);       /* one album: the button in its head */
}
- (CGFloat)tableView:(UITableView *)t heightForHeaderInSection:(NSInteger)section { (void)t; return section && !_plain ? 116 : 0; }
- (UIView *)tableView:(UITableView *)t viewForHeaderInSection:(NSInteger)section {
	if (!section || _plain) return nil;
	return [[[AlbumHead alloc] initWithAlbum:[_parts objectAtIndex:section - 1] page:self width:t.bounds.size.width] autorelease];
}
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
	if (!path.section) return ShuffleRow(t);
	int index = [self songAt:path];
	Song *s = [songs objectAtIndex:index];
	UITableViewCell *cell;
	if (_plain) {
		Row *row = (Row *)[t dequeueReusableCellWithIdentifier:@"track"];
		if (!row) row = [[[Row alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"track"] autorelease];
		[row name:s->_title under:[s->_artist length] && [s->_album length] ? [NSString stringWithFormat:@"%@ - %@", s->_artist, s->_album] : s->_artist];
		cell = row;
	} else {
		TrackRow *row = (TrackRow *)[t dequeueReusableCellWithIdentifier:@"track"];
		if (!row) row = [[[TrackRow alloc] initDark:NO name:@"track"] autorelease];
		Album *a = [_parts objectAtIndex:path.section - 1];
		NSString *by = [s->_artist length] && a->_artist && ![s->_artist isEqualToString:a->_artist] ? s->_artist : nil;     /* only where it is another one */
		[row number:[NSString stringWithFormat:@"%d", s->_track > 0 ? s->_track : (int)path.row + 1] name:s->_title by:by time:Clock(s->_length)
		     column:ColumnOf(a, 14) odd:path.row & 1];
		cell = row;
	}
	cell.tag = index;
	[self mark:cell];
	return cell;
}
- (void)mark:(UITableViewCell *)cell {
	BOOL on = cell.tag == current;
	if ([cell isKindOfClass:[TrackRow class]]) [(TrackRow *)cell playing:on];
	else if ([cell isKindOfClass:[Row class]]) {
		cell.imageView.image = on ? Look(@"NowPlayingListItemIcon") : nil;
		cell.imageView.highlightedImage = on ? Look(@"NowPlayingListItemIcon_Sel") : nil;
		[cell setNeedsLayout];
	}
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
	[t deselectRowAtIndexPath:path animated:YES];
	if (!path.section) { [self shuffle:_all]; return; }
	int place = path.row;
	for (int i = 0; i < path.section - 1; i++) place += [((Album *)[_parts objectAtIndex:i])->_tracks count];
	[self play:_all at:place];
}
@end

/* The albums of a group: only its own songs of each, in the order of the tracks. */
static NSArray *PartsOf(Album *group) {
	NSMutableArray *parts = [NSMutableArray array];
	NSSet *own = [NSSet setWithArray:group->_tracks];
	for (Album *a in Albums()) {
		NSMutableArray *in = [NSMutableArray array];
		for (NSNumber *n in a->_tracks) if ([own containsObject:n]) [in addObject:n];
		if (![in count]) continue;
		Album *part = [[[Album alloc] init] autorelease];
		part->_name = [a->_name copy];
		part->_artist = [((Song *)[songs objectAtIndex:[[in objectAtIndex:0] intValue]])->_artist copy];
		part->_tracks = [in retain];
		[parts addObject:part];
	}
	return parts;
}

/* ---- the six lists ---- */
enum { ListPlaylists, ListArtists, ListSongs, ListAlbums, ListGenres, ListComposers };
static NSString *const listKeys[] = { @"NO_CONTEXT_NAVTITLE_PLAYLISTS", @"NO_CONTEXT_NAVTITLE_ARTISTS", @"NO_CONTEXT_NAVTITLE_SONGS", @"NO_CONTEXT_NAVTITLE_ALBUMS",
                                      @"NO_CONTEXT_NAVTITLE_GENRES", @"NO_CONTEXT_NAVTITLE_COMPOSERS" };
static NSString *const listPictures[] = { @"BarPlaylists", @"BarArtists", @"BarSongs", @"BarAlbums", @"BarGenres", @"BarComposers" };

@interface List : Page <UISearchDisplayDelegate, UISearchBarDelegate> {
	int _kind;
	NSMutableArray *_sections;              /* arrays of Song or Album; playlists: one */
	NSArray *_found[3];                     /* artists, albums, songs */
	UISearchDisplayController *_search;
	BOOL _waits;                            /* the songs are still being read */
}
- (id)initWithKind:(int)kind;
@end
@implementation List
- (id)initWithKind:(int)kind {
	if ((self = [super initWithStyle:UITableViewStylePlain])) {
		_kind = kind;
		self.title = T(listKeys[kind]);
		self.tabBarItem = [[[UITabBarItem alloc] initWithTitle:self.title image:Look(listPictures[kind]) tag:kind] autorelease];
		UIImage *on = Look([listPictures[kind] stringByAppendingString:@"Selected"]);
		if (on) [self.tabBarItem setFinishedSelectedImage:on withFinishedUnselectedImage:Look(listPictures[kind])];
	}
	return self;
}
- (void)dealloc { for (int i = 0; i < 3; i++) [_found[i] release]; [_sections release]; [_search release]; [super dealloc]; }
- (void)viewDidLoad {
	[super viewDidLoad];
	_sections = [[NSMutableArray alloc] init];
	if (!reading) { [self build]; return; }
	_waits = YES;
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(build) name:SongsCame object:nil];
	UIView *room = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, self.view.bounds.size.width, 260)] autorelease];
	UIActivityIndicatorView *turns = [[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray] autorelease];
	turns.center = CGPointMake(room.bounds.size.width / 2, 150);
	[turns performSelector:@selector(startAnimating) withObject:nil afterDelay:0.4];        /* nothing flickers when it goes quickly */
	[room addSubview:turns];
	self.tableView.tableFooterView = room;
	self.tableView.separatorStyle = UITableViewCellSeparatorStyleNone;
}
- (void)build {
	if (_waits) {
		_waits = NO;
		[[NSNotificationCenter defaultCenter] removeObserver:self name:SongsCame object:nil];
		self.tableView.tableFooterView = nil;
		self.tableView.separatorStyle = UITableViewCellSeparatorStyleSingleLine;
	}
	[self fill];
	[self.tableView reloadData];
	if (self.tableView.tableHeaderView) self.tableView.contentOffset = CGPointMake(0, 44);  /* the field is above the list, as Apple's */
}
- (void)fill {
	NSArray *all = _kind == ListSongs ? (NSArray *)songs : _kind == ListAlbums ? Albums() : _kind == ListPlaylists ? Playlists()
	             : Groups(_kind == ListArtists ? ByArtist : _kind == ListGenres ? ByGenre : ByComposer);
	if (_kind == ListPlaylists) [_sections addObject:all];
	else if (_kind == ListSongs && songSections) [_sections addObjectsFromArray:songSections];
	else {
		UILocalizedIndexedCollation *by = [UILocalizedIndexedCollation currentCollation];
		for (int i = 0; i < (int)[[by sectionTitles] count]; i++) [_sections addObject:[NSMutableArray array]];
		for (id o in all) [[_sections objectAtIndex:[by sectionForObject:o collationStringSelector:@selector(name)]] addObject:o];
		for (int i = 0; i < (int)[_sections count]; i++)
			[_sections replaceObjectAtIndex:i withObject:[by sortedArrayFromArray:[_sections objectAtIndex:i] collationStringSelector:@selector(name)]];
	}
	if (![all count]) {                     /* it says so */
		UILabel *l = [[[UILabel alloc] initWithFrame:CGRectMake(20, 0, self.view.bounds.size.width - 40, 260)] autorelease];
		l.numberOfLines = 0;
		l.textAlignment = NSTextAlignmentCenter;
		l.font = [UIFont boldSystemFontOfSize:17];
		l.textColor = [UIColor grayColor];
		l.text = _kind == ListPlaylists ? Own(@"No Playlists\n\nAn .m3u file in the Music folder is shown here.", @"\u6ca1\u6709\u64ad\u653e\u5217\u8868\n\nMusic \u6587\u4ef6\u5939\u91cc\u7684 .m3u \u6587\u4ef6\u4f1a\u663e\u793a\u5728\u8fd9\u91cc\u3002",
		                                      @"\u6c92\u6709\u64ad\u653e\u5217\u8868\n\nMusic \u6a94\u6848\u593e\u88e1\u7684 .m3u \u6a94\u6848\u6703\u986f\u793a\u5728\u9019\u88e1\u3002", @"\u30d7\u30ec\u30a4\u30ea\u30b9\u30c8\u306a\u3057\n\nMusic \u30d5\u30a9\u30eb\u30c0\u306e .m3u \u30d5\u30a1\u30a4\u30eb\u304c\u3053\u3053\u306b\u8868\u793a\u3055\u308c\u307e\u3059\u3002")
		       : _kind == ListSongs || ![songs count] ? Own(@"No Songs", @"\u6ca1\u6709\u6b4c\u66f2", @"\u6c92\u6709\u6b4c\u66f2", @"\u66f2\u306a\u3057")
		       : Own(@"The songs do not say it.", @"\u6b4c\u66f2\u91cc\u6ca1\u6709\u8fd9\u9879\u8d44\u6599\u3002", @"\u6b4c\u66f2\u88e1\u6c92\u6709\u9019\u9805\u8cc7\u6599\u3002", @"\u66f2\u306b\u3053\u306e\u60c5\u5831\u304c\u3042\u308a\u307e\u305b\u3093\u3002");
		self.tableView.tableFooterView = l;
		self.tableView.separatorStyle = UITableViewCellSeparatorStyleNone;
		return;
	}
	if (_kind == ListPlaylists) { self.tableView.tableFooterView = [[[UIView alloc] init] autorelease]; return; }
	UISearchBar *bar = [[[UISearchBar alloc] initWithFrame:CGRectMake(0, 0, self.view.bounds.size.width, 44)] autorelease];
	bar.placeholder = T(@"SEARCH_BAR_PLACEHOLDER");
	bar.backgroundImage = Wide(@"search-bg", 2);
	self.tableView.tableHeaderView = bar;
	_search = [[UISearchDisplayController alloc] initWithSearchBar:bar contentsController:self];
	_search.delegate = self;
	_search.searchResultsDataSource = self;
	_search.searchResultsDelegate = self;
}
- (BOOL)asks:(UITableView *)t { return t != self.tableView; }
- (void)marks {
	[super marks];
	if (_search.active) for (UITableViewCell *cell in [_search.searchResultsTableView visibleCells]) [self mark:cell];
}

/* ---- search ---- */
- (BOOL)searchDisplayController:(UISearchDisplayController *)c shouldReloadTableForSearchString:(NSString *)text {
	(void)c;
	NSStringCompareOptions how = NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch | NSWidthInsensitiveSearch;
	NSArray *from[3] = { Groups(ByArtist), Albums(), songs };
	for (int i = 0; i < 3; i++) {
		NSMutableArray *hit = [[NSMutableArray alloc] init];
		if ([text length]) for (id o in from[i]) if ([[(Album *)o name] rangeOfString:text options:how].length) [hit addObject:o];
		[_found[i] release];
		_found[i] = hit;
	}
	return YES;
}
- (void)searchDisplayController:(UISearchDisplayController *)c didLoadSearchResultsTableView:(UITableView *)t { (void)c; t.rowHeight = 56; }

/* ---- the table: section 0 = Shuffle (Songs only), then the letters ---- */
- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)path { return [self asks:t] ? 56 : path.section ? 45 : 44; }
- (BOOL)letters { return _kind != ListPlaylists && [songs count] >= 12; }
- (id)thingIn:(UITableView *)t at:(NSIndexPath *)path {
	return [[self asks:t] ? _found[path.section] : (NSArray *)[_sections objectAtIndex:path.section - 1] objectAtIndex:path.row];
}
- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { return [self asks:t] ? 3 : [_sections count] ? (NSInteger)[_sections count] + 1 : 0; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section {
	if ([self asks:t]) return [_found[section] count];
	return section ? (NSInteger)[[_sections objectAtIndex:section - 1] count] : _kind == ListSongs && [songs count] > 1;
}
- (NSString *)tableView:(UITableView *)t titleForHeaderInSection:(NSInteger)section {
	static NSString *const one[] = { @"ARTIST", @"ALBUM", @"SONG" };
	if ([self asks:t]) {
		int n = [_found[section] count];
		return n ? [NSString stringWithFormat:T([NSString stringWithFormat:@"SEARCH_RESULT_SECTION_TITLE_%@%@", one[section], n == 1 ? @"" : @"S"]),
		            [NSString stringWithFormat:@"%d", n]] : nil;
	}
	if (!section || _kind == ListPlaylists || ![[_sections objectAtIndex:section - 1] count]) return nil;
	return [[[UILocalizedIndexedCollation currentCollation] sectionTitles] objectAtIndex:section - 1];
}
- (NSArray *)sectionIndexTitlesForTableView:(UITableView *)t {
	if ([self asks:t] || ![self letters]) return nil;
	return [[NSArray arrayWithObject:UITableViewIndexSearch] arrayByAddingObjectsFromArray:[[UILocalizedIndexedCollation currentCollation] sectionIndexTitles]];
}
- (NSInteger)tableView:(UITableView *)t sectionForSectionIndexTitle:(NSString *)title atIndex:(NSInteger)index {
	(void)title;
	if (!index) { [t setContentOffset:CGPointZero animated:NO]; return NSNotFound; }
	return [[UILocalizedIndexedCollation currentCollation] sectionForSectionIndexTitleAtIndex:index - 1] + 1;
}
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
	if (![self asks:t] && !path.section) return ShuffleRow(t);
	Row *cell = (Row *)[t dequeueReusableCellWithIdentifier:@"row"];
	if (!cell) cell = [[[Row alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"row"] autorelease];
	id o = [self thingIn:t at:path];
	cell->_found = [self asks:t];
	if ([o isKindOfClass:[Song class]]) {
		Song *s = o;
		[cell name:s->_title under:[s->_artist length] && [s->_album length] ? [NSString stringWithFormat:@"%@ - %@", s->_artist, s->_album]
		                           : [s->_artist length] ? s->_artist : s->_album];
		cell.tag = [songs indexOfObjectIdenticalTo:s];
		[cell coverOf:-1];
		cell.accessoryType = UITableViewCellAccessoryNone;
	} else {                                        /* Apple: a second line only for albums; arrows only where no letters stand at the edge */
		Album *a = o;
		BOOL album = [self asks:t] ? path.section == 1 : _kind == ListAlbums;
		[cell name:a->_name under:album ? a->_artist : nil];
		cell.tag = -1;
		[cell coverOf:album ? [[a->_tracks objectAtIndex:0] intValue] : -1];
		cell.accessoryType = [self asks:t] || [self letters] ? UITableViewCellAccessoryNone : UITableViewCellAccessoryDisclosureIndicator;
	}
	[self mark:cell];
	return cell;
}
- (void)mark:(UITableViewCell *)cell {
	if (![cell isKindOfClass:[Row class]] || _kind != ListSongs) return;
	UIImage *i = cell.tag >= 0 && cell.tag == current ? Look(@"NowPlayingListItemIcon") : nil;
	if (cell.imageView.image != i) {
		cell.imageView.image = i;
		cell.imageView.highlightedImage = i ? Look(@"NowPlayingListItemIcon_Sel") : nil;
		[cell setNeedsLayout];
	}
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
	[t deselectRowAtIndexPath:path animated:YES];
	if (![self asks:t] && !path.section) { [self shuffle:Everything()]; return; }
	id o = [self thingIn:t at:path];
	if ([o isKindOfClass:[Song class]]) { [self play:Everything() at:[songs indexOfObjectIdenticalTo:o]]; return; }
	Album *a = o;
	BOOL album = [self asks:t] ? path.section == 1 : _kind == ListAlbums, plain = _kind == ListPlaylists;
	TrackPage *page = [[[TrackPage alloc] initWithParts:album || plain ? [NSArray arrayWithObject:a] : PartsOf(a) title:a->_name plain:plain] autorelease];
	[self.navigationController pushViewController:page animated:YES];
}
@end

/* ---- the tabs; with more than five UIKit makes "More" and its page itself, in the language of the phone ---- */
@interface Tabs : UITabBarController
@end
@implementation Tabs
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end
static UIViewController *MakeTabs(void) {
	static const int order[] = { ListPlaylists, ListArtists, ListSongs, ListAlbums, ListGenres, ListComposers };
	NSMutableArray *pages = [NSMutableArray array];
	for (int i = 0; i < 6; i++) {
		List *list = [[[List alloc] initWithKind:order[i]] autorelease];
		UINavigationController *nav = [[[Upright alloc] initWithRootViewController:list] autorelease];
		Light(nav.navigationBar);
		[pages addObject:nav];
	}
	Tabs *tabs = [[[Tabs alloc] init] autorelease];
	tabs.viewControllers = pages;
	tabs.customizableViewControllers = nil;
	tabs.tabBar.backgroundImage = Look(@"tab-bar-bg-silver");
	tabs.tabBar.selectionIndicatorImage = Look(@"tab-bar-selection-silver");
	tabs.tabBar.shadowImage = Look(@"tab-bar-shadow-silver");
	Light(tabs.moreNavigationController.navigationBar);
	tabs.selectedIndex = 2;                 /* Songs, what the player showed until now */
	return tabs;
}

@interface MusicDelegate : UIResponder <UIApplicationDelegate> {
	UIWindow *_window;
}
@end
@implementation MusicDelegate
/* music://leo-song/<file name>, from the search page of the phone: that song begins and Now Playing opens. A name that is not there: only the app. */
- (void)startAsked {
	NSString *name = [songAsked autorelease];
	songAsked = nil;
	for (int i = 0; name && i < (int)[songs count]; i++) {
		if (![[PathOf(i) lastPathComponent] isEqualToString:name]) continue;
		UINavigationController *nav = (UINavigationController *)((UITabBarController *)_window.rootViewController).selectedViewController;
		id page = [nav isKindOfClass:[UINavigationController class]] ? nav.topViewController : nil;
		if ([page isKindOfClass:[Page class]]) [page play:Everything() at:i];
		else [engine play:Everything() at:i];
		return;
	}
}
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
	(void)options;
	application.statusBarStyle = UIStatusBarStyleBlackOpaque;
	engine = [[Engine alloc] init];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(held) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(tell) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(lowMemory) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(remember) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(routeChanged:) name:AVAudioSessionRouteChangeNotification object:nil];
	/* As Apple's Music says it to mediaserverd: without it no app may begin a song in the background unless it was the last one to play. */
	NSError *refused = nil;
	[[NSClassFromString(@"AVSystemController") sharedAVSystemController] setAttribute:[NSNumber numberWithBool:YES]
	                                                                          forKey:@"AVSystemController_IAmTheiPodAppAttribute" error:&refused];
	if (refused) NSLog(@"HD2Music is not the iPod app: %@", refused);
	[application beginReceivingRemoteControlEvents];
	songs = [[NSArray alloc] init];
	(void)Beside();
	(void)Late();
	dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{ [self read]; });
	shuffled = [[NSUserDefaults standardUserDefaults] boolForKey:@"HD2Shuffle"];
	again = [[NSUserDefaults standardUserDefaults] integerForKey:@"HD2Repeat"] % 3;
	_window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
	_window.rootViewController = MakeTabs();
	[_window makeKeyAndVisible];
#ifdef MEASURE
	(void)[[Meter alloc] init];
#endif
	flow = [[Flow alloc] init];
	[flow watch];
	return YES;
}
/* Beside the main thread: the page is there at once, however many songs there are. */
- (void)read {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	double began = CACurrentMediaTime();
	NSFileManager *files = [[[NSFileManager alloc] init] autorelease];
	NSArray *places = [NSArray arrayWithObjects:[[NSBundle mainBundle] bundlePath], @"/private/var/mobile/Media/Music", nil];
	NSArray *kinds = [NSArray arrayWithObjects:@"mp3", @"m4a", @"aac", @"wav", @"caf", @"aif", @"aiff", nil];
	id old = [(id)CFPreferencesCopyAppValue(CFSTR("Songs"), INDEX) autorelease];
	if (![old isKindOfClass:[NSDictionary class]]) old = nil;
	NSMutableDictionary *index = [NSMutableDictionary dictionary];
	NSMutableArray *all = [NSMutableArray array];
	int fresh = 0;
	for (NSString *place in places)
		for (NSString *name in [files contentsOfDirectoryAtPath:place error:NULL]) {
			if (![kinds containsObject:[[name pathExtension] lowercaseString]]) continue;
			NSAutoreleasePool *little = [[NSAutoreleasePool alloc] init];
			NSString *path = [place stringByAppendingPathComponent:name];
			NSDictionary *about = [files attributesOfItemAtPath:path error:NULL];
			NSNumber *size = [NSNumber numberWithUnsignedLongLong:[about fileSize]], *date = [NSNumber numberWithDouble:floor([[about fileModificationDate] timeIntervalSince1970])];
			NSArray *row = [old objectForKey:path];
			Song *s = FromIndex(path, row, size, date);
			if (!s) { s = SongAt(path); row = IndexRow(s, size, date); fresh++; }
			[all addObject:s];
			[index setObject:row forKey:path];
			[little release];
		}
	[all sortUsingComparator:^NSComparisonResult(id x, id y) { return [((Song *)x)->_title localizedStandardCompare:((Song *)y)->_title]; }];
	UILocalizedIndexedCollation *by = [UILocalizedIndexedCollation currentCollation];
	NSMutableArray *letters = [NSMutableArray array];
	for (int i = 0; i < (int)[[by sectionTitles] count]; i++) [letters addObject:[NSMutableArray array]];
	for (id o in all) [[letters objectAtIndex:[by sectionForObject:o collationStringSelector:@selector(name)]] addObject:o];
	for (int i = 0; i < (int)[letters count]; i++)
		[letters replaceObjectAtIndex:i withObject:[by sortedArrayFromArray:[letters objectAtIndex:i] collationStringSelector:@selector(name)]];
	NSLog(@"HD2Music read %d songs, %d of them new, in %d ms", (int)[all count], fresh, (int)((CACurrentMediaTime() - began) * 1000));
	NSArray *made = [all copy], *sorted = [letters copy];
	dispatch_async(dispatch_get_main_queue(), ^{
		[songs release];
		songs = made;
		songSections = sorted;
		reading = NO;
		[[NSNotificationCenter defaultCenter] postNotificationName:SongsCame object:nil];
		if (songAsked) { wanted = NO; [self startAsked]; }
		if (wanted) { wanted = NO; [engine begin]; }
	});
	if (fresh || [index count] != [old count]) {            /* only a list of names, nothing of the songs is touched */
		CFPreferencesSetAppValue(CFSTR("Songs"), (CFDictionaryRef)index, INDEX);
		CFPreferencesAppSynchronize(INDEX);
	}
	[pool release];
}
- (void)remoteControlReceivedWithEvent:(UIEvent *)event { [engine obey:event]; }
- (BOOL)application:(UIApplication *)application openURL:(NSURL *)url sourceApplication:(NSString *)from annotation:(id)note {
	(void)application; (void)from; (void)note;
	NSLog(@"HD2Music opens %@", url);
	if ([[url scheme] isEqualToString:@"music"] && [[url host] caseInsensitiveCompare:@"leo-song"] == NSOrderedSame) {
		[songAsked release];
		songAsked = [[[url path] lastPathComponent] copy];
		if (!reading) [self startAsked];
		return YES;
	}
	if (PlayNow(url) && (reading || [songs count])) {
		/* Between SpringBoard's own hold on a starting app and mediaremoted's there is a gap: the app counts as suspended for a
		   moment and mediaserverd stops the song that has just begun. Our own hold goes over it. */
		[engine hold];
		[engine begin];
		[engine performSelector:@selector(letGo) withObject:nil afterDelay:10];
	}
	return YES;
}
- (void)applicationDidEnterBackground:(UIApplication *)application { (void)application; [engine remember]; }
- (void)applicationWillTerminate:(UIApplication *)application { (void)application; [engine remember]; [[NSUserDefaults standardUserDefaults] synchronize]; [engine askLong:NO]; }
- (UIWindow *)window { return _window; }
- (void)setWindow:(UIWindow *)window { (void)window; }
@end

int main(int argc, char **argv) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	int r = UIApplicationMain(argc, argv, nil, @"MusicDelegate");
	[pool release];
	return r;
}
