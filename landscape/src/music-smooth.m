/* Music for the HD2: Songs list and Now Playing in the iOS 6 look.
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

@interface NSObject (Celestial)
+ (id)sharedAVSystemController;
- (BOOL)setAttribute:(id)value forKey:(NSString *)key error:(NSError **)error;
@end

@interface Song : NSObject {
@public
	NSString *_path, *_title, *_artist, *_album;
	int _track;
	double _length;
}
@end
@implementation Song
- (void)dealloc { [_path release]; [_title release]; [_artist release]; [_album release]; [super dealloc]; }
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
			CFRelease(info);
		}
		size = sizeof(s->_length);
		AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &s->_length);
		AudioFileClose(file);
	}
	if (![s->_title length]) { [s->_title release]; s->_title = [[[path lastPathComponent] stringByDeletingPathExtension] copy]; }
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
static UIImage *cover;                  /* of song artworkOf, 480 pixels; nil and coverCame = it has none */
static BOOL coverCame;
static NSString *const CoverCame = @"HD2CoverCame";
static dispatch_queue_t Beside(void) {
	static dispatch_queue_t line;
	if (!line) line = dispatch_queue_create("org.htcleo.beside", NULL);
	return line;
}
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
	if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive) dispatch_async(Beside(), ^{ [d synchronize]; });
	else [d synchronize];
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
		[cover release];
		artwork = nil;
		cover = nil;
		coverCame = NO;
		int index = current;
		NSString *path = s->_path;
		dispatch_async(Beside(), ^{
			NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
			UIImage *image = artworkOf == index ? [SmallCover(path, 480) retain] : nil;
			MPMediaItemArtwork *small = [ArtworkOf(image) retain];
			[pool release];
			dispatch_async(dispatch_get_main_queue(), ^{
				if (artworkOf != index || coverCame) { [image release]; [small release]; return; }
				cover = image;
				artwork = small;
				coverCame = YES;
				[[NSNotificationCenter defaultCenter] postNotificationName:CoverCame object:nil];
				if (small) [self tell];
			});
		});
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

static void Draw(CALayer *l) {
	if (l.hidden) return;
	[l layoutIfNeeded];
	[l displayIfNeeded];
	for (CALayer *k in [NSArray arrayWithArray:l.sublayers]) Draw(k);
}
static void AsPicture(UIView *v, BOOL on) { v.layer.rasterizationScale = [UIScreen mainScreen].scale; v.layer.shouldRasterize = on; }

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
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ready) object:nil];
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
	_back.backgroundColor = [UIColor colorWithRed:0.24f green:0.27f blue:0.32f alpha:1];
	_backName = [self label:CGRectMake(10, 4, CARD - 20, 19) size:15 color:[UIColor whiteColor] in:_back];
	_backArtist = [self label:CGRectMake(10, 22, CARD - 20, 17) size:12 color:[UIColor colorWithWhite:0.8f alpha:1] in:_back];
	_tracks = [[[Tracks alloc] initWithFrame:CGRectMake(1, 43, CARD - 2, CARD - 44)] autorelease];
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
	if (_busy || !_window || (_open < 0 && (_scroll.dragging || _scroll.decelerating))) return;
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

/* The list itself stays upright, as Apple's does: on its side the phone shows Cover Flow. */
@interface Upright : UINavigationController
@end
@implementation Upright
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end

/* ---- Now Playing ---- */
@interface NowPlaying : UIViewController {
	UIImageView *_cover;
	UIView *_flip, *_sides[3];
	int _side;
	Tracks *_tracks;
	UIButton *_turn;
	HD2LyricsView *_words;
	UILabel *_artist, *_title, *_count, *_past, *_left;
	UISlider *_place;
	UIButton *_play;
	NSTimer *_timer;
	int _shown, _pictured;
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
	CGRect clear = CGRectMake(0, 54, w, h - 150);              /* what the bars leave free */
	_tracks = [[Tracks alloc] initWithFrame:clear];
	[_sides[1] addSubview:_tracks];
	_words = [[HD2LyricsView alloc] initWithFrame:clear];
	[_sides[2] addSubview:_words];
	[_sides[2] addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(words)] autorelease]];
	_turn = [[UIButton buttonWithType:UIButtonTypeCustom] retain];
	_turn.frame = CGRectMake(0, 0, 34, 31);
	[_turn addTarget:self action:@selector(album) forControlEvents:UIControlEventTouchUpInside];
	self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithCustomView:_turn] autorelease];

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
	_shown = _pictured = -1;
}
/* The button: a list, or the small cover while the list is seen. */
- (void)sign {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(34, 31), NO, 0);
	CGContextRef c = UIGraphicsGetCurrentContext();
	CGRect box = CGRectMake(1, 1, 32, 29);
	[[UIBezierPath bezierPathWithRoundedRect:box cornerRadius:4] addClip];
	if (_side == 1) [_cover.image drawInRect:box];
	else {
		[[UIColor colorWithWhite:0.12f alpha:1] set];
		CGContextFillRect(c, box);
		[[UIColor whiteColor] set];
		for (int i = 0; i < 3; i++) { CGContextFillRect(c, CGRectMake(7, 8 + 6 * i, 3, 2)); CGContextFillRect(c, CGRectMake(12, 8 + 6 * i, 15, 2)); }
	}
	[[UIColor colorWithWhite:0.6f alpha:1] set];
	[[UIBezierPath bezierPathWithRoundedRect:box cornerRadius:4] stroke];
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
		_title.text = s->_title;
		_artist.text = s->_artist;
		_count.text = [NSString stringWithFormat:@"%d of %d", current + 1, (int)[songs count]];
	}
	[_play setImage:Sign(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal];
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
	_cover.center = CGPointMake(w / 2, 54 + (_flip.bounds.size.height - 150) / 2);
	[_words setCover:image];
	[self sign];
	[self performSelector:@selector(ready) withObject:nil afterDelay:0.3];
}
- (void)ready { for (int i = 1; i < 3; i++) if (i != _side) Draw(_sides[i].layer); }
- (void)tick {
	if ([UIApplication sharedApplication].applicationState == UIApplicationStateBackground) return;
	double length = player.duration;
	double at = _dragging ? _place.value * length : player.currentTime;
	if (!_dragging) _place.value = length > 0 ? at / length : 0;
	_past.text = Clock(at);
	_left.text = [@"-" stringByAppendingString:Clock(length - at)];
	if (_side == 2) [_words setTime:at playing:player.playing];
}
- (void)hold { _dragging = YES; }
- (void)seek { player.currentTime = _place.value * player.duration; _dragging = NO; [self tick]; [engine tell]; }
- (void)toggle { [engine toggle]; }
- (void)next { [engine next]; }
- (void)previous { [engine previous]; [self tick]; }
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(show) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(picture) name:CoverCame object:nil];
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
	UINavigationController *nav = [[[Upright alloc] initWithRootViewController:list] autorelease];
	nav.navigationBar.barStyle = UIBarStyleBlack;
	_window.rootViewController = nav;
	[_window makeKeyAndVisible];
	flow = [[Flow alloc] init];
	[flow watch];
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
