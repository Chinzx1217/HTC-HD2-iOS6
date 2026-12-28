"""EDITS for build.py smooth: the old player with one cover decode for each song beside the main thread, no clock behind another app"""
# smoother (28 Dec): one cover decode for each song, beside the main thread; the note of the last song too; no clock behind another app
EDITS = [
    # the back side is laid out and drawn before the flip; both sides are one picture each while they turn
    ('/* ---- the track list of one album ---- */\n', '''static void Draw(CALayer *l) {
	if (l.hidden) return;
	[l layoutIfNeeded];
	[l displayIfNeeded];
	for (CALayer *k in [NSArray arrayWithArray:l.sublayers]) Draw(k);
}
static void AsPicture(UIView *v, BOOL on) { v.layer.rasterizationScale = [UIScreen mainScreen].scale; v.layer.shouldRasterize = on; }

/* ---- the track list of one album ---- */
'''),
    ('	if (mid != _said) {\n		_said = mid;\n', '	if (mid != _said) {\n		_said = mid;\n'
     '		[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ready) object:nil];\n		[self performSelector:@selector(ready) withObject:nil afterDelay:0.3];\n'),
    ('- (void)close {\n	_shown = _busy = NO;\n', '- (void)close {\n	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(ready) object:nil];\n	_shown = _busy = NO;\n'),
    ('- (void)flip {\n	if (_busy', '''- (void)fillBack {
	Album *a = [Albums() objectAtIndex:_open < 0 ? [self nearest] : _open];
	if (!_card) { [self makeCard]; _card.hidden = YES; }
	_backName.text = a->_name;
	_backArtist.text = a->_artist;
	[_tracks setAlbum:a];
	Draw(_back.layer);
}
- (void)ready { if (_window && !_busy && _open < 0 && !_scroll.dragging && !_scroll.decelerating) [self fillBack]; }
- (void)flip {
	if (_busy'''),
    ('''		if (!_card) [self makeCard];
		Album *a = [Albums() objectAtIndex:_open];
		_backName.text = a->_name;
		_backArtist.text = a->_artist;
		[_tracks setAlbum:a];
''', '		[self fillBack];\n'),
    ('		_card.transform = small;\n		_card.hidden = NO;\n', '		_card.transform = small;\n		_card.hidden = NO;\n		AsPicture(_front, YES);\n		AsPicture(_back, YES);\n'),
    ('completion:^(BOOL done) { (void)done; if (_window == mine) _busy = NO; }];\n', 'completion:^(BOOL done) { (void)done; if (_window == mine) { _busy = NO; AsPicture(_front, NO); AsPicture(_back, NO); } }];\n'),
    ('	[UIView animateWithDuration:0.5 animations:^{ _card.transform = small; _dark.alpha = 0; }];\n',
     '	AsPicture(_front, YES);\n	AsPicture(_back, YES);\n	[UIView animateWithDuration:0.5 animations:^{ _card.transform = small; _dark.alpha = 0; }];\n'),
    ('		[self arrange];\n		_busy = NO;\n', '		AsPicture(_front, NO);\n		AsPicture(_back, NO);\n		[self arrange];\n		_busy = NO;\n'),
    ('''	                   options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft completion:NULL];
	[UIView transitionWithView:_turn''', '''	                   options:side ? UIViewAnimationOptionTransitionFlipFromRight : UIViewAnimationOptionTransitionFlipFromLeft
	                completion:^(BOOL done) { (void)done; AsPicture(from, NO); AsPicture(to, NO); }];
	[UIView transitionWithView:_turn'''),
    ('	UIView *from = _sides[_side], *to = _sides[side];\n	_side = side;\n',
     '	UIView *from = _sides[_side], *to = _sides[side];\n	_side = side;\n	Draw(to.layer);\n	AsPicture(from, YES);\n	AsPicture(to, YES);\n'),
    ('static MPMediaItemArtwork *ArtworkOf(NSString *path) {\n	UIImage *image = CoverOf(path);\n',
     'static UIImage *SmallCover(NSString *path, int side);\nstatic MPMediaItemArtwork *ArtworkOf(UIImage *image) {\n'),
    ('static UIImage *CoverOf(NSString *path) { NSData *d = CoverData(path); return d ? [UIImage imageWithData:d] : nil; }\n', ''),
    ('static int artworkOf = -1;\n', 'static int artworkOf = -1;\nstatic UIImage *cover;                  /* of song artworkOf, 480 pixels; nil and coverCame = it has none */\n'
     'static BOOL coverCame;\nstatic NSString *const CoverCame = @"HD2CoverCame";\n'
     'static dispatch_queue_t Beside(void) {\n	static dispatch_queue_t line;\n	if (!line) line = dispatch_queue_create("org.htcleo.beside", NULL);\n	return line;\n}\n'),
    ('	[d synchronize];\n}\n', '	if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive) dispatch_async(Beside(), ^{ [d synchronize]; });\n'
     '	else [d synchronize];\n}\n'),
    ('		[artwork release];\n		artwork = [ArtworkOf(s->_path) retain];\n', '''		[artwork release];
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
'''),
    ('	int _shown;\n	BOOL _dragging;\n', '	int _shown, _pictured;\n	BOOL _dragging;\n'),
    ('	_shown = -1;\n}\n', '	_shown = _pictured = -1;\n}\n'),
    ('''		UIImage *image = SmallCover(s->_path, 480);
		if (!image) image = NoteCover();
		_cover.image = image;
		float w = _flip.bounds.size.width, by = w / MAX(image.size.width, image.size.height);
		_cover.bounds = CGRectMake(0, 0, image.size.width * by, image.size.height * by * GLASS);     /* square on the glass */
		_cover.center = CGPointMake(w / 2, 54 + (_flip.bounds.size.height - 150) / 2);
''', ''),
    ('		[_words setCover:image];\n', ''),
    ('	[_play setImage:Sign(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal];\n	[self tick];\n}\n',
     '''	[_play setImage:Sign(player.playing ? SignPause : SignPlay) forState:UIControlStateNormal];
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
'''),
    ('- (void)tick {\n', '- (void)tick {\n	if ([UIApplication sharedApplication].applicationState == UIApplicationStateBackground) return;\n'),
    ('selector:@selector(show) name:PlayerChanged object:nil];\n',
     'selector:@selector(show) name:PlayerChanged object:nil];\n	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(picture) name:CoverCame object:nil];\n'),
]
