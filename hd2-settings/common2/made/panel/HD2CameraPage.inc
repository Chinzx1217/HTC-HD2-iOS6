/* ================ Camera ================
 * Included by HD2SettingsController.m behind HD2Page. Shown only when the kernel has kern.leocamtest and was started with leo_camera=1.
 * The page only names a step; the kernel does it, writes it down on the memory card first, and switches the camera off again.
 * Opening the page starts nothing. Leaving it, the background or a dark screen ends the step that runs. The test picture is shown on
 * a tap, never stored, and wiped when the page is left. */
#include "hd2s_keep.h"
#include "hd2s_camera.h"

enum { KindCamera = 90 };       /* key: a step, LEO_CS_APP = the row of the Camera app */
#define CAM_LIBRARY "/usr/lib/leo-camera.dylib"

static BOOL HD2CameraAsk(struct leo_camtest_state *s) { return Ask("kern.leocamtest", s, sizeof *s, LEO_CAMTEST_VERSION) && s->have; }
static BOOL HD2CameraThere(void) { struct leo_camtest_state s; return HD2CameraAsk(&s); }
static BOOL HD2CameraTell(unsigned key, unsigned value) {
	struct leo_camtest_set set = { LEO_CAMTEST_VERSION, key, value };
	return !sysctlbyname("kern.leocamtest", NULL, NULL, &set, sizeof set);
}

/* the test picture over the whole screen until it is tapped */
@interface HD2CameraView : UIView
@end
@implementation HD2CameraView
- (void)hd2Show:(UIImage *)picture words:(NSString *)words {
	CGRect all = self.bounds;
	self.backgroundColor = [UIColor blackColor];
	self.exclusiveTouch = YES;
	UIImageView *view = [[[UIImageView alloc] initWithFrame:CGRectMake(0, 20, all.size.width, all.size.height - 48)] autorelease];
	view.contentMode = UIViewContentModeScaleAspectFit;
	view.image = picture;
	[self addSubview:view];
	UILabel *label = [[[UILabel alloc] initWithFrame:CGRectMake(0, all.size.height - 28, all.size.width, 24)] autorelease];
	label.backgroundColor = [UIColor clearColor];
	label.textColor = [UIColor whiteColor];
	label.textAlignment = NSTextAlignmentCenter;
	label.font = [UIFont systemFontOfSize:14];
	label.text = words;
	[self addSubview:label];
}
- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)touches;
	(void)event;
	[self removeFromSuperview];
}
@end

@interface HD2CameraController : HD2Page <UIAlertViewDelegate> {
	struct leo_camtest_state _hd2Cam;
	NSTimer *_hd2CamFast;
	UIAlertView *_hd2CamAlert;
	UIImage *_hd2CamPicture;
	HD2CameraView *_hd2CamView;
	BOOL _hd2CamOpen, _hd2CamChain, _hd2CamFirst, _hd2CamSure, _hd2CamWaits, _hd2CamRefused;    /* waits: the background thread is at work */
	int _hd2CamRun;                                /* number of this test: an answer for an older one is dropped */
}
@end

@implementation HD2CameraController

static NSString *const camSteps[LEO_CS_END] = { nil, @"CAM_CHIP", @"CAM_POWER", @"CAM_SIGNAL", @"CAM_SHOT", @"CAM_APP" };

- (void)hd2Read { (void)HD2CameraAsk(&_hd2Cam); }       /* the other pages' numbers are not needed here */
- (id)hd2Now:(PSSpecifier *)row {
	static NSString *const words[CAM_W_END] = { @"CELL_WAITS", @"CAM_RUNS", @"CAM_GOOD", @"CAM_FAILED", @"CAM_LEFT", @"CAM_STOPPED" };
	if ([[row propertyForKey:KIND] intValue] != KindCamera) return [super hd2Now:row];
	unsigned step = (unsigned)[[row propertyForKey:KEY] intValue];
	if (step != LEO_CS_APP) return [self hd2Text:words[hd2s_camera_word(&_hd2Cam, step)]];
	return [self hd2Text:access(CAM_LIBRARY, F_OK) ? @"CAM_NO_APP" : _hd2Cam.open ? @"CAM_OPEN" : @"CAM_LOCKED"];
}
- (NSString *)hd2CamWhy {
	static NSString *const why[LEO_CW_END] = { nil, @"CAM_NO_CHIP", @"CAM_NO_CLOCK", @"CAM_NO_ANSWER", @"CAM_NO_SENSOR", @"CAM_NO_SIGNAL", @"CAM_NO_PICTURE", @"CAM_BROKEN", @"CAM_MEMORY", @"CAM_RESTART" };
	if (_hd2Cam.restart) return [self hd2Text:@"CAM_RESTART"];
	if (_hd2Cam.card == LEO_CARD_NO) return [self hd2Text:@"CAM_CARD"];
	if (_hd2CamRefused) return [self hd2Text:@"CAM_NOT_STARTED"];
	return _hd2Cam.why && _hd2Cam.why < LEO_CW_END ? [self hd2Text:why[_hd2Cam.why]] : nil;
}
- (void)hd2Fill:(NSMutableArray *)list {
	if (!_hd2Cam.have) return;
	NSString *note = [self hd2Text:@"CAM_NOTE"];
	if (_hd2Cam.stopped && _hd2Cam.stopped < LEO_CS_END)
		note = [NSString stringWithFormat:@"%@\n%@", [NSString stringWithFormat:[self hd2Text:@"CAM_STOPPED_NOTE"], [self hd2Text:camSteps[_hd2Cam.stopped]]], note];
	[list addObject:[self hd2Group:nil footer:note]];
	[list addObject:[self hd2Button:_hd2CamChain ? @"CAM_TESTING" : _hd2Cam.result || _hd2Cam.stopped ? @"CAM_AGAIN" : @"CAM_START" action:@selector(hd2CamStart:)
	                        enabled:!_hd2CamChain && hd2s_camera_ready(&_hd2Cam)]];
	[list addObject:[self hd2Group:@"CAM_STEPS" footer:[self hd2CamWhy]]];
	for (int step = LEO_CS_ID; step <= LEO_CS_RAW; ++step) [list addObject:[self hd2Row:camSteps[step] cell:@"PSTitleValueCell" kind:KindCamera key:step enabled:YES]];
	if (_hd2CamPicture) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CAM_SHOW_NOTE"]]];
		[list addObject:[self hd2Button:@"CAM_SHOW" action:@selector(hd2CamShow:) enabled:YES]];
	}
	NSString *until = @"CAM_UNTIL_RESTART";
#if HD2S_KEEP_CAMERA
	if (_hd2Cam.keeps) until = @"CAM_KEPT";            /* the kernel keeps it, and only if it was built with the same constant */
#endif
	[list addObject:[self hd2Group:nil footer:[self hd2Text:until]]];
	[list addObject:[self hd2Row:@"CAM_APP" cell:@"PSTitleValueCell" kind:KindCamera key:LEO_CS_APP enabled:YES]];
}

/* ---- the test ---- */
- (void)hd2CamDrop {                                    /* picture and its view */
	[_hd2CamView removeFromSuperview];
	[_hd2CamView release];
	_hd2CamView = nil;
	[_hd2CamPicture release];
	_hd2CamPicture = nil;
}
- (void)hd2CamEnd {
	if (!_hd2CamChain) return;
	_hd2CamChain = _hd2CamWaits = NO;
	++_hd2CamRun;
	[_hd2CamFast invalidate];
	_hd2CamFast = nil;
	[[UIApplication sharedApplication] setIdleTimerDisabled:NO];
}
- (void)hd2CamStart:(PSSpecifier *)row {
	(void)row;
	[self hd2Read];
	if (_hd2CamChain || !_hd2CamOpen || !hd2s_camera_ready(&_hd2Cam)) return;
	[self hd2CamDrop];
	_hd2CamChain = _hd2CamFirst = YES;
	_hd2CamSure = _hd2CamWaits = _hd2CamRefused = NO;
	++_hd2CamRun;
	[[UIApplication sharedApplication] setIdleTimerDisabled:YES];
	_hd2CamFast = [NSTimer scheduledTimerWithTimeInterval:0.3 target:self selector:@selector(hd2CamTick:) userInfo:nil repeats:YES];
	[self hd2CamTick:nil];
}
/* writing the step down takes the memory card a moment: not on the main thread */
- (void)hd2CamSend:(NSArray *)what {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	BOOL good = HD2CameraTell(LEO_CK_START, [[what objectAtIndex:0] unsignedIntValue]);
	[self performSelectorOnMainThread:@selector(hd2CamSent:) withObject:[NSArray arrayWithObjects:[NSNumber numberWithBool:good], [what objectAtIndex:1], nil] waitUntilDone:NO];
	[pool release];
}
- (void)hd2CamSent:(NSArray *)answer {
	if (!_hd2CamChain || [[answer objectAtIndex:1] intValue] != _hd2CamRun) {       /* the page was left meanwhile: the wish to stop may have come first */
		[self hd2CamQuiet];
		return;
	}
	_hd2CamWaits = NO;
	_hd2CamFirst = NO;
	if (![[answer objectAtIndex:0] boolValue]) {
		_hd2CamRefused = YES;
		[self hd2CamEnd];
	}
	[self hd2Look:nil];
}
- (void)hd2CamFetch:(NSNumber *)run {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSMutableData *raw = [NSMutableData dataWithLength:LEO_CAMTEST_PART * LEO_CAMTEST_PARTS];
	UIImage *picture = nil;
	unsigned part = 0;
	for (; raw && part < LEO_CAMTEST_PARTS; ++part) {
		struct leo_camtest_set set = { LEO_CAMTEST_VERSION, LEO_CK_PICTURE, part };
		size_t n = LEO_CAMTEST_PART;
		if (sysctlbyname("kern.leocamtest", (char *)[raw mutableBytes] + part * LEO_CAMTEST_PART, &n, &set, sizeof set) || n != LEO_CAMTEST_PART) break;
	}
	struct leo_camtest_state s;
	if (part == LEO_CAMTEST_PARTS && HD2CameraAsk(&s) && s.sum && hd2s_camera_sum([raw bytes], (unsigned)[raw length]) == s.sum) {
		NSMutableData *file = [NSMutableData dataWithLength:CAM_BMP_BYTES];
		if (file) hd2s_camera_picture([raw bytes], [file mutableBytes]);
		if (file) picture = [UIImage imageWithData:file];
	}
	[self performSelectorOnMainThread:@selector(hd2CamFetched:) withObject:[NSArray arrayWithObjects:run, picture, nil] waitUntilDone:NO];
	[pool release];
}
- (void)hd2CamFetched:(NSArray *)answer {
	if (!_hd2CamChain || [[answer objectAtIndex:0] intValue] != _hd2CamRun) return;
	[self hd2CamDrop];
	if ([answer count] > 1) _hd2CamPicture = [[answer objectAtIndex:1] retain];
	[self hd2CamEnd];
	[self hd2Look:nil];
}
- (void)hd2CamTick:(NSTimer *)timer {
	(void)timer;
	unsigned value = 0, step = _hd2Cam.step, result = _hd2Cam.result;
	if (!_hd2CamChain || _hd2CamWaits || _hd2CamAlert) return;
	[self hd2Read];
	int next = hd2s_camera_next(&_hd2Cam, _hd2CamFirst, _hd2CamSure, &value);
	NSNumber *run = [NSNumber numberWithInt:_hd2CamRun];
	if (next == CAM_DO_START) {
		_hd2CamWaits = YES;
		[self performSelectorInBackground:@selector(hd2CamSend:) withObject:[NSArray arrayWithObjects:[NSNumber numberWithUnsignedInt:value], run, nil]];
	} else if (next == CAM_DO_PICTURE) {
		_hd2CamWaits = YES;
		[self performSelectorInBackground:@selector(hd2CamFetch:) withObject:run];
	} else if (next == CAM_DO_ASK) {
		NSString *text = [self hd2Text:@"CAM_ASK"];
		if (value == _hd2Cam.stopped) text = [NSString stringWithFormat:@"%@\n%@", [NSString stringWithFormat:[self hd2Text:@"CAM_STOPPED_NOTE"], [self hd2Text:camSteps[value]]], text];
		_hd2CamAlert = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"CAM_ASK_TITLE"] message:text delegate:self cancelButtonTitle:[self hd2Text:@"CAM_CANCEL"]
		                                otherButtonTitles:[self hd2Text:@"CAM_GO_ON"], nil];
		[_hd2CamAlert show];
	} else if (next != CAM_DO_WAIT) [self hd2CamEnd];
	if (step != _hd2Cam.step || result != _hd2Cam.result || !timer || !_hd2CamChain) [self hd2Look:nil];
}
- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)button {
	if (alert != _hd2CamAlert) return;
	[_hd2CamAlert autorelease];
	_hd2CamAlert = nil;
	if (button == [alert cancelButtonIndex]) [self hd2CamEnd];
	else _hd2CamSure = YES;
	[self hd2Look:nil];
}
- (void)hd2CamShow:(PSSpecifier *)row {
	(void)row;
	UIWindow *window = self.view.window;
	if (!window || !_hd2CamPicture) return;
	[_hd2CamView removeFromSuperview];
	[_hd2CamView release];
	_hd2CamView = [[HD2CameraView alloc] initWithFrame:window.bounds];
	[_hd2CamView hd2Show:_hd2CamPicture words:[self hd2Text:@"CAM_TAP"]];
	[window addSubview:_hd2CamView];
}

/* ---- everything off: the page is left, or Settings goes to the background ---- */
- (void)hd2CamQuiet {
	(void)HD2CameraTell(LEO_CK_STOP, 0);            /* a step that runs ends, and wipes the picture itself */
	(void)HD2CameraTell(LEO_CK_FORGET, 0);
}
- (void)hd2CamRest {
	BOOL ran = _hd2CamChain || _hd2CamPicture || _hd2Cam.sum;
	[self hd2CamEnd];
	if (_hd2CamAlert) {
		_hd2CamAlert.delegate = nil;
		[_hd2CamAlert dismissWithClickedButtonIndex:[_hd2CamAlert cancelButtonIndex] animated:NO];
		[_hd2CamAlert release];
		_hd2CamAlert = nil;
	}
	[self hd2CamDrop];
	if (ran) [self hd2CamQuiet];
}
- (void)hd2CamAway:(NSNotification *)note { (void)note; [self hd2CamRest]; }
- (void)hd2Stop {
	[[NSNotificationCenter defaultCenter] removeObserver:self name:UIApplicationDidEnterBackgroundNotification object:nil];
	_hd2CamOpen = NO;
	[self hd2CamRest];
	[super hd2Stop];
}
- (void)viewWillAppear:(BOOL)animated {
	if (!_hd2CamOpen) [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(hd2CamAway:) name:UIApplicationDidEnterBackgroundNotification object:nil];
	_hd2CamOpen = YES;
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CAM_TITLE"]];
}
@end
