"""build.py [test | smooth]   the one Music~iphone for all: switches\\nowplaying\\src\\music.m + bgplay\\edits.py + EDITS below + flow.m + lyrics\\lyrics.m, lrc.c
-> landscape\\src\\music.m -> landscape\\out\\Music~iphone (test: out\\Music~test, with lines in the log). music\\build_music.py does the work."""
import ctypes
import hashlib
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parent
TEST = 'test' in sys.argv
SMOOTH = 'smooth' in sys.argv         # with the edits of smooth.py -> out\\Music~smooth, not yet seen running
WORDS = (W / 'lyrics/lyrics.m').is_file() and (W / 'lyrics/lyrics.h').is_file()
sys.path.insert(0, str(W / 'bgplay'))
import edits  # noqa: E402

EDITS = [
    ('#import <MediaPlayer/MediaPlayer.h>\n',
     '#import <MediaPlayer/MediaPlayer.h>\n#import <QuartzCore/QuartzCore.h>\n#import <ImageIO/ImageIO.h>\n' + ('#import "lyrics.h"\n' if WORDS else '')),
    ('	NSString *_path, *_title, *_artist;\n', '	NSString *_path, *_title, *_artist, *_album;\n	int _track;\n'),
    ('[_artist release]; [super dealloc]; }\n@end\n\nstatic Song', '[_artist release]; [_album release]; [super dealloc]; }\n@end\n\nstatic Song'),
    ('			s->_artist = [[(NSDictionary *)info objectForKey:@"artist"] copy];\n',
     '			s->_artist = [[(NSDictionary *)info objectForKey:@"artist"] copy];\n'
     '			s->_album = [[(NSDictionary *)info objectForKey:@"album"] copy];\n'
     '			s->_track = [[(NSDictionary *)info objectForKey:@"track number"] intValue];\n'),
    # the picture as it stands in the file, of MP3 and now of M4A too
    ('/* Cover picture of an ID3v2.3/2.4 tag. */\nstatic UIImage *CoverOf(NSString *path) {\n',
     '''static unsigned Big(const unsigned char *b) { return (unsigned)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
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
'''),
    ("	if (n < 20 || b[0] != 'I' ||", "	if (n >= 20 && memcmp(b + 4, \"ftyp\", 4) == 0) return AtomCover(b, n);\n	if (n < 20 || b[0] != 'I' ||"),
    ('return [UIImage imageWithData:[NSData dataWithBytes:p length:size - i]];', 'return [NSData dataWithBytes:p length:size - i];'),
    ('static NSString *Clock(double seconds) {\n',
     'static UIImage *CoverOf(NSString *path) { NSData *d = CoverData(path); return d ? [UIImage imageWithData:d] : nil; }\nstatic NSString *Clock(double seconds) {\n'),
    ('/* ---- Now Playing ---- */\n', (H / 'flow.m').read_text(encoding='utf-8') + '\n/* ---- Now Playing ---- */\n'),
    # Now Playing: square cover; it turns over to the album (button) or to the words (tap)
    ('	UIImageView *_cover;\n', '	UIImageView *_cover;\n	UIView *_flip, *_sides[3];\n	int _side;\n	Tracks *_tracks;\n	UIButton *_turn;\n'
     + ('	HD2LyricsView *_words;\n' if WORDS else '')),
    ('''	_cover = [[UIImageView alloc] initWithFrame:CGRectMake(0, 0, w, h)];
	_cover.contentMode = UIViewContentModeScaleAspectFit;
	_cover.autoresizingMask = UIViewAutoresizingFlexibleHeight;
	[v addSubview:_cover];
''', '''	_flip = [[UIView alloc] initWithFrame:CGRectMake(0, 0, w, h)];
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
''' + ('''	_words = [[HD2LyricsView alloc] initWithFrame:clear];
	[_sides[2] addSubview:_words];
	[_sides[2] addGestureRecognizer:[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(words)] autorelease]];
''' if WORDS else '') + '''	_turn = [[UIButton buttonWithType:UIButtonTypeCustom] retain];
	_turn.frame = CGRectMake(0, 0, 34, 31);
	[_turn addTarget:self action:@selector(album) forControlEvents:UIControlEventTouchUpInside];
	self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithCustomView:_turn] autorelease];
'''),
    ('- (void)show {\n	if (current < 0) return;\n', '''/* The button: a list, or the small cover while the list is seen. */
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
	[UIView transitionFromView:from toView:to duration:0.5
	                   options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft completion:NULL];
	[UIView transitionWithView:_turn duration:0.5 options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft
	                animations:^{ [self sign]; } completion:NULL];
}
- (void)album {
	if (_side != 1 && current >= 0) [_tracks setAlbum:[Albums() objectAtIndex:AlbumOf(current)]];
	[self turnTo:_side == 1 ? 0 : 1];
}
- (void)words {
''' + ('''	if (_side == 2) { [self turnTo:0]; return; }
	[_words setTime:player.currentTime playing:player.playing];
	[self turnTo:2];
''' if WORDS else '') + '''}
- (void)show {
	if (current < 0) return;
'''),
    ('''		UIImage *image = CoverOf(s->_path);
		_cover.image = image ? image : NoteCover();
''', '''		UIImage *image = SmallCover(s->_path, 480);
		if (!image) image = NoteCover();
		_cover.image = image;
		float w = _flip.bounds.size.width, by = w / MAX(image.size.width, image.size.height);
		_cover.bounds = CGRectMake(0, 0, image.size.width * by, image.size.height * by * GLASS);     /* square on the glass */
		_cover.center = CGPointMake(w / 2, 54 + (_flip.bounds.size.height - 150) / 2);
		[_tracks setAlbum:[Albums() objectAtIndex:AlbumOf(current)]];
''' + ('		[_words setSong:s->_path];\n		[_words setCover:image];\n' if WORDS else '') + '		[self sign];\n'),
] + ([('	_left.text = [@"-" stringByAppendingString:Clock(length - at)];\n',
      '	_left.text = [@"-" stringByAppendingString:Clock(length - at)];\n	if (_side == 2) [_words setTime:at playing:player.playing];\n')] if WORDS else []) + [
    ('[[[UINavigationController alloc] initWithRootViewController:list] autorelease]', '[[[Upright alloc] initWithRootViewController:list] autorelease]'),
    ('	[_window makeKeyAndVisible];\n', '	[_window makeKeyAndVisible];\n	flow = [[Flow alloc] init];\n	[flow watch];\n'),
]

if SMOOTH:
    import smooth
    EDITS += smooth.EDITS
SRC = 'music-smooth.m' if SMOOTH else 'music.m'
t = edits.apply((W / 'switches/nowplaying/src/music.m').read_bytes().decode('utf-8').replace('\r\n', '\n'))
for old, new in EDITS:
    if t.count(old) != 1:
        raise SystemExit('landscape: this place is there %d times: %r' % (t.count(old), old[:90]))
    t = t.replace(old, new)
(H / 'src').mkdir(exist_ok=True)
(H / 'src' / SRC).write_bytes(t.encode('utf-8'))

# build_music.py with more than one source file; its file is not changed
path = W / 'music/build_music.py'
b = path.read_text(encoding='utf-8')
more = [W / 'lyrics/lyrics.m', W / 'lyrics/lrc.c'] if WORDS else []
for old, new in (
        ("HERE = Path(__file__).resolve().parent\n", "HERE = Path(%r)\nMORE = [Path(x) for x in %r]\n" % (str(H), [str(x) for x in more])),
        ("str(HERE.parent / 'wifi-panel' / 'tools')", repr(str(W / 'wifi-panel/tools'))),
        ("    exports, cache_selectors = wb.load_index()\n", """    objs = [obj]
    for src in MORE:
        o = out / (src.stem + '.o')
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
                '-isysroot', wb.SDK_HEADERS, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness', '-Wno-availability',
                '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', *(['-fno-objc-arc', '-fobjc-exceptions'] if src.suffix == '.m' else ['-std=gnu11', '-D_FORTIFY_SOURCE=0']),
                *FLAGS, '-ffile-prefix-map=%s=.' % src.parent,'-c', src, '-o', o], log)
        objs.append(o)
    exports, cache_selectors = wb.load_index()
"""),
        ("wb.undefined([obj], log)", "wb.undefined(objs, log)"),
        ("'-o', unsigned, obj] + libs", "'-o', unsigned] + objs + libs"),
        ("'-fobjc-exceptions', '-c',", "'-fobjc-exceptions', '-I', %r, *%r, '-c'," % (str(W / 'lyrics'), ['-DFLOWLOG'] if TEST else []))):
    assert b.count(old) == 1, old
    b = b.replace(old, new)
g = {'FLAGS': ['-DFLOWLOG'] if TEST else [], '__name__': 'landscape','__file__': str(path)}
exec(compile(b, str(path), 'exec'), g)
name = 'Music~smooth' if SMOOTH else 'Music~test' if TEST else 'Music~iphone'
g['build'](SRC, name, 200000, 'org.htcleo.music')
print('lyrics', 'in' if WORDS else 'NOT in', hashlib.sha256((H / 'out' / name).read_bytes()).hexdigest())
