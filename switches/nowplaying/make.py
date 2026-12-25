"""make.py   light\\stereo\\music\\src\\music.m + "tells iOS what plays, and obeys back / play / next of the tray, the lock screen and a headset"
-> nowplaying\\src\\music.m -> nowplaying\\out\\Music~iphone   (music\\build_music.py does the building; nothing is written elsewhere)"""
import ctypes
import hashlib
import os
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parents[1]
SOURCE = W / 'light/stereo/music/src/music.m'
raw = SOURCE.read_bytes()
eol = '\r\n' if b'\r\n' in raw else '\n'
t = raw.decode('utf-8').replace('\r\n', '\n')
SENT = '\t[[NSNotificationCenter defaultCenter] postNotificationName:PlayerChanged object:nil];\n'
EDITS = [
    # the picture goes to iOS once per song, not larger than the lock screen shows it
    ('/* ---- the player, one for the app ---- */\n',
     '''static MPMediaItemArtwork *ArtworkOf(NSString *path) {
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
'''),
    ('@implementation Engine\n- (void)open:(int)index {\n',
     '''static MPMediaItemArtwork *artwork;
static int artworkOf = -1;
@implementation Engine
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
	if (event.type != UIEventTypeRemoteControl || !player) return;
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
'''),
    ('	player.delegate = self;\n	BOOL ok = [player play];\n',
     '	player.delegate = self;\n	[[UIApplication sharedApplication] beginReceivingRemoteControlEvents];\n	BOOL ok = [player play];\n'),
    ('	if (player.currentTime > 3 || [songs count] < 2) player.currentTime = 0;\n',
     '	if (player.currentTime > 3 || [songs count] < 2) { player.currentTime = 0; [self tell]; }\n'),
    ('- (void)seek { player.currentTime = _place.value * player.duration; _dragging = NO; [self tick]; }\n',
     '- (void)seek { player.currentTime = _place.value * player.duration; _dragging = NO; [self tick]; [engine tell]; }\n'),
    ('	engine = [[Engine alloc] init];\n',
     '	engine = [[Engine alloc] init];\n	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(tell) name:PlayerChanged object:nil];\n'),
    ('- (UIWindow *)window { return _window; }\n',
     '- (void)remoteControlReceivedWithEvent:(UIEvent *)event { [engine obey:event]; }\n- (UIWindow *)window { return _window; }\n'),
]
assert t.count(SENT) >= 4
for a, b in EDITS:
    assert t.count(a) == 1, a
    t = t.replace(a, b)
(H / 'src').mkdir(exist_ok=True)
(H / 'src/music.m').write_bytes(t.replace('\n', eol).encode('utf-8'))
sys.path.insert(0, str(W / 'music'))
import build_music as bm  # noqa: E402
bm.HERE = H
bm.build('music.m', 'Music~iphone', 106496, 'org.htcleo.music')
print(hashlib.sha256((H / 'out/Music~iphone').read_bytes()).hexdigest())
