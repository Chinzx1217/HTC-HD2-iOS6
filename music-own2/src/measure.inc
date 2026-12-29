/* Only in the measuring build (-DMEASURE), never on the phone: a line over the status bar.
 * now: pictures in the last second and its longest gap. all: longest gap since the start and how many gaps were over 50 and over 100 ms. */
static __attribute__((unused)) int unpackCount, unpackLast, unpackMost;         /* ms, set by Unpacked() */
static AVAudioPlayer *player;
@interface Meter : NSObject { UIWindow *_window; UILabel *_text; double _last, _since; int _frames, _gap, _most, _over50, _over100; }
@end
@implementation Meter
- (id)init {
	if ((self = [super init])) {
		_window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 320, 20)];
		_window.windowLevel = UIWindowLevelStatusBar + 50;
		_window.userInteractionEnabled = NO;
		_text = [[UILabel alloc] initWithFrame:_window.bounds];
		_text.font = [UIFont boldSystemFontOfSize:10];
		_text.textColor = [UIColor yellowColor];
		_text.backgroundColor = [UIColor blackColor];
		[_window addSubview:_text];
		_window.hidden = NO;
		[[CADisplayLink displayLinkWithTarget:self selector:@selector(beat:)] addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
		[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(again) name:UIApplicationDidBecomeActiveNotification object:nil];
	}
	return self;
}
- (void)again { _last = 0; }                    /* the time in the background is no gap */
- (void)beat:(CADisplayLink *)link {
	(void)link;
	double now = CACurrentMediaTime();
	if (_last <= 0) { _last = _since = now; return; }
	int gap = (int)((now - _last) * 1000);
	_last = now;
	_frames++;
	_gap = MAX(_gap, gap);
	_most = MAX(_most, gap);
	_over50 += gap > 50;
	_over100 += gap > 100;
	if (now - _since < 1) return;
	_text.text = [NSString stringWithFormat:@"now %d/s %d ms  all %d >50:%d >100:%d cover n%d %d max%d", (int)(_frames / (now - _since) + 0.5), _gap, _most, _over50, _over100, unpackCount, unpackLast, unpackMost];
	NSLog(@"HD2Measure %@ playing=%d", _text.text, player.playing);
	_since = now;
	_frames = _gap = 0;
}
@end