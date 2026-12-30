/* ================ Processor ================
 * Three modes and one row a number (kern.leofreq, boot word leo_freq=1). The page writes only its file; leo-wifi-dhcp (plain.c) hands it to the kernel.
 * 1113 MHz and the other risky steps: warning, 20 seconds on trial, then the question whether to keep it. Only "keep" writes the value, so
 * after a freeze in the trial the phone starts with the old one. What was kept is never changed by itself. Own code.
 * Until something was kept once (FreqOn = 1) the clock stays as it always was; the first choice of all, whatever it is, gets 20 seconds with
 * the whole set (Try..., the daemon ends it), later ones only for a risky step. A kept setting begins 90 s after a start. */
#include "leo_freq.h"

enum { KindFreq = 95 };
enum { FreqMode, FreqMin, FreqMax, FreqDark, FreqUp, FreqDown, FreqNow, FreqEnd };
enum { FreqAlertTry = 951, FreqAlertKeep, FreqAlertFailed };
static NSString *const freqNames[FreqEnd] = { @"FreqMode", @"FreqMin", @"FreqMax", @"FreqDark", @"FreqUp", @"FreqDown", @"" };
/* balanced, smoothest, longest battery: min, max, dark, up %, down ms. plain.c has the first row too */
static const int freqModes[3][FreqEnd] = { { 0, 10, 26, 10, 70, 200 }, { 1, 20, 26, 10, 50, 1000 }, { 2, 10, 20, 10, 85, 50 } };

static BOOL FreqAsk(struct leo_freq_state *s) { return Ask("kern.leofreq", s, sizeof *s, LEO_FREQ_VERSION) && s->have; }
static int FreqValue(int key) {
	long long n = Number(freqNames[key]);
	return n < 0 || n > 3000 || (key >= FreqMin && key <= FreqDark && !leo_freq_good((unsigned)n)) ? freqModes[0][key] : (int)n;
}
static NSString *const freqTryNames[FreqEnd] = { @"", @"TryMin", @"TryMax", @"TryDark", @"TryUp", @"TryDown", @"" };
static BOOL FreqIsOn(void) { return Number(@"FreqOn") == 1; }
static NSString *FreqTitle(int key, int n) {
	if (key == FreqUp) return [NSString stringWithFormat:@"%d%%", n];
	if (key == FreqDown) return [NSString stringWithFormat:@"%d ms", n];
	return [NSString stringWithFormat:@"%u MHz", leo_freq_khz((unsigned)n) / 1000];
}

@interface HD2FreqController : HD2Page <UIAlertViewDelegate> {
	struct leo_freq_state _hd2Freq;
	BOOL _hd2HasFreq, _hd2FreqAsking, _hd2FreqFirst, _hd2FreqSeen;      /* first: the whole set is on trial; seen: it ran */
	int _hd2FreqSet[FreqEnd];
	int _hd2FreqKey, _hd2FreqStep, _hd2FreqLooks;   /* the row and the step on trial, 0 = none */
	unsigned _hd2FreqTrials;
}
@end
@implementation HD2FreqController
- (void)hd2Read {
	[super hd2Read];
	_hd2HasFreq = FreqAsk(&_hd2Freq);
}
- (void)hd2FreqAlert:(int)tag title:(NSString *)title text:(NSString *)text no:(NSString *)no yes:(NSString *)yes {
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:title message:text delegate:self cancelButtonTitle:[self hd2Text:no]
	                                      otherButtonTitles:yes ? [self hd2Text:yes] : nil, nil];
	[alert setTag:tag];
	_hd2FreqAsking = YES;
	[alert show];
	[alert release];
}
- (void)hd2FreqPut:(int)key value:(int)n {
	Put(freqNames[key], n);
	if (key != FreqMode) Put(freqNames[FreqMode], 3);       /* own numbers */
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (void)hd2FreqUseMode:(int)mode {
	for (int i = FreqMode; i <= FreqDown; ++i) Put(freqNames[i], freqModes[mode][i]);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindFreq) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue];
	if (key == FreqNow) return _hd2Freq.trying ? [NSString stringWithFormat:[self hd2Text:@"FREQ_TRYING"], leo_freq_khz(_hd2Freq.trying) / 1000, _hd2Freq.left]
		: _hd2Freq.now ?FreqTitle(FreqMin, (int)_hd2Freq.now) : @"-";
	if (!FreqIsOn()) {                              /* nothing in use: 998 MHz all the time */
		if (key == FreqMode) return [NSNumber numberWithInt:-1];
		if (key >= FreqMin && key <= FreqDark) return [NSNumber numberWithInt:LEO_F_998];
	}
	return [NSNumber numberWithInt:FreqValue(key)];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	int key = [[row propertyForKey:KEY] intValue], n = [value intValue];
	if ([[row propertyForKey:KIND] intValue] != KindFreq) { [super hd2Set:value specifier:row]; return; }
	if (!FreqIsOn()) {
		if (key != FreqMode || (n >= 0 && n < 3)) {
			for (int i = FreqMode; i <= FreqDown; ++i) _hd2FreqSet[i] = freqModes[key == FreqMode ? n : 0][i];
			if (key != FreqMode) { _hd2FreqSet[FreqMode] = 3; _hd2FreqSet[key] = n; }
			_hd2FreqFirst = YES;
			_hd2FreqSeen = NO;
			_hd2FreqStep = _hd2FreqSet[FreqMax];
			[self performSelector:@selector(hd2FreqWarn) withObject:nil afterDelay:0.6];
		}
	} else if (key == FreqMode) { if (n >= 0 && n < 3) [self hd2FreqUseMode:n]; }
	else if (key >= FreqMin && key <= FreqDark && leo_freq_risky((unsigned)n) && n != FreqValue(key)) {
		_hd2FreqFirst = NO;
		_hd2FreqKey = key;
		_hd2FreqStep = n;
		/* the list page is just closing: a moment later the warning stands on this page */
		[self performSelector:@selector(hd2FreqWarn) withObject:nil afterDelay:0.6];
	} else [self hd2FreqPut:key value:n];
	[super hd2Set:value specifier:row];
}
- (void)hd2FreqWarn {
	if (!_hd2FreqStep || _hd2FreqAsking) return;
	if (_hd2FreqFirst && _hd2FreqStep <= LEO_F_998)
		[self hd2FreqAlert:FreqAlertTry title:[self hd2Text:@"FREQ_TITLE"] text:[self hd2Text:@"FREQ_WARN_FIRST"] no:@"FREQ_CANCEL" yes:@"FREQ_TRY"];
	else [self hd2FreqAlert:FreqAlertTry title:FreqTitle(FreqMax, _hd2FreqStep) text:[self hd2Text:_hd2FreqStep > LEO_F_998 ? @"FREQ_WARN" : @"FREQ_WARN_LOW"] no:@"FREQ_CANCEL" yes:@"FREQ_TRY"];
}
- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)button {
	const BOOL yes = button != [alert cancelButtonIndex];
	const int tag = (int)[alert tag];
	_hd2FreqAsking = NO;
	if (tag == FreqAlertTry && yes && _hd2FreqStep) {
		long long last = Number(@"FreqTry");
		_hd2FreqTrials = _hd2Freq.trials;
		_hd2FreqLooks = 1;
		Put(@"FreqTry", ((last < 0 ? 0 : last >> 5 & 0xffffff) + 1) << 5 | (_hd2FreqFirst ? 0 : _hd2FreqStep));     /* a new number each time; 0 = the set below */
		if (_hd2FreqFirst) for (int i = FreqMin; i <= FreqDown; ++i) Put(freqTryNames[i], _hd2FreqSet[i]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
	} else {
		if (tag == FreqAlertKeep && yes && _hd2FreqStep && _hd2FreqFirst) {
			for (int i = FreqMode; i <= FreqDown; ++i) Put(freqNames[i], _hd2FreqSet[i]);
			Put(@"FreqOn", 1);
			CFPreferencesAppSynchronize(HD2S_DOMAIN);
		} else if (tag == FreqAlertKeep && yes && _hd2FreqStep) [self hd2FreqPut:_hd2FreqKey value:_hd2FreqStep];
		_hd2FreqStep = _hd2FreqLooks = 0;
	}
	[self hd2Soon];
}
- (void)hd2Look:(NSTimer *)timer {
	[super hd2Look:timer];
	if (!_hd2FreqLooks || !_hd2FreqStep || _hd2FreqAsking) return;
	const BOOL runs = _hd2FreqFirst ? _hd2Freq.on != 0 : _hd2Freq.trying != 0;
	if (runs) _hd2FreqSeen = YES;
	if (!_hd2Freq.failed && (_hd2FreqFirst ? _hd2FreqSeen && !runs : _hd2Freq.trials != _hd2FreqTrials && (int)_hd2Freq.tried == _hd2FreqStep)) {
		_hd2FreqLooks = 0;
		[self hd2FreqAlert:FreqAlertKeep title:_hd2FreqFirst && _hd2FreqStep <= LEO_F_998 ? [self hd2Text:@"FREQ_TITLE"] : FreqTitle(FreqMax, _hd2FreqStep) text:[self hd2Text:@"FREQ_KEEP_ASK"] no:@"FREQ_CANCEL" yes:@"FREQ_KEEP"];
	} else if (!runs && ++_hd2FreqLooks > 16) {      /* half a minute and it never began or never ended */
		_hd2FreqLooks = _hd2FreqStep = 0;
		[self hd2FreqAlert:FreqAlertFailed title:[self hd2Text:@"FREQ_TITLE"] text:[self hd2Text:@"FREQ_NOT_NOW"] no:@"WHY_OK" yes:nil];
	}
}
- (void)hd2FreqReset:(id)sender { (void)sender; Put(@"FreqOn", 0); [self hd2FreqUseMode:0]; [self hd2Soon]; }      /* as a phone nobody touched */

- (PSSpecifier *)hd2FreqRow:(NSString *)text key:(int)key from:(int)low to:(int)high {
	NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
	static const int ups[] = { 50, 60, 70, 80, 85, 90 }, downs[] = { 50, 100, 200, 500, 1000, 2000 };
	if (key == FreqUp || key == FreqDown) for (int i = 0; i < 6; ++i) {
		int n = key == FreqUp ? ups[i] : downs[i];
		[values addObject:[NSNumber numberWithInt:n]]; [titles addObject:FreqTitle(key, n)];
	} else for (int n = low; n <= high; ++n) if (leo_freq_good((unsigned)n) && (n != LEO_F_MODEM || FreqIsOn())) {
		[values addObject:[NSNumber numberWithInt:n]]; [titles addObject:FreqTitle(key, n)];
	}
	return [self hd2List:text kind:KindFreq key:key values:values titles:titles enabled:!_hd2FreqLooks];
}
- (void)hd2Fill:(NSMutableArray *)list {
	if (!_hd2HasFreq) { [list addObject:[self hd2Group:nil footer:[self hd2Text:@"FREQ_NONE"]]]; return; }
	NSMutableArray *modes = [NSMutableArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], nil];
	NSMutableArray *names = [NSMutableArray arrayWithObjects:[self hd2Text:@"FREQ_BALANCED"], [self hd2Text:@"FREQ_SMOOTHEST"], [self hd2Text:@"FREQ_LONGEST"], nil];
	if (!FreqIsOn()) { [modes addObject:[NSNumber numberWithInt:-1]]; [names addObject:[self hd2Text:@"FREQ_NOT_ON"]]; }
	else if (FreqValue(FreqMode) == 3) { [modes addObject:[NSNumber numberWithInt:3]]; [names addObject:[self hd2Text:@"FREQ_OWN"]]; }
	int min = FreqValue(FreqMin), max = FreqValue(FreqMax), dark = FreqValue(FreqDark);
	[list addObject:[self hd2Group:nil footer:[self hd2Text:_hd2FreqLooks && _hd2FreqFirst ? @"FREQ_TRIAL_RUNS" : FreqIsOn() ? @"FREQ_MODE_NOTE" : @"FREQ_OFF_NOTE"]]];
	[list addObject:[self hd2List:@"FREQ_MODE" kind:KindFreq key:FreqMode values:modes titles:names enabled:!_hd2FreqLooks]];
	[list addObject:[self hd2Row:@"FREQ_NOW" cell:@"PSTitleValueCell" kind:KindFreq key:FreqNow enabled:YES]];
	[list addObject:[self hd2Group:@"FREQ_EXPERT" footer:[self hd2Text:@"FREQ_NOTE"]]];
	/* each list ends where the other row stands: lowest is never above highest */
	[list addObject:[self hd2FreqRow:@"FREQ_MIN" key:FreqMin from:LEO_F_BUS to:max < LEO_F_998 ? max : LEO_F_998]];
	[list addObject:[self hd2FreqRow:@"FREQ_MAX" key:FreqMax from:min > dark ? (min > LEO_F_384 ? min : LEO_F_384) : dark > LEO_F_384 ? dark : LEO_F_384 to:LEO_F_1113]];
	[list addObject:[self hd2FreqRow:@"FREQ_DARK" key:FreqDark from:LEO_F_BUS to:max < LEO_F_998 ? max : LEO_F_998]];
	[list addObject:[self hd2FreqRow:@"FREQ_UP" key:FreqUp from:0 to:0]];
	[list addObject:[self hd2FreqRow:@"FREQ_DOWN" key:FreqDown from:0 to:0]];
	if ([self hd2Tests:LEO_T_STANDBY])
		[list addObject:[self hd2List:@"STANDBY" kind:KindTest key:LEO_T_STANDBY
		                       values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], [NSNumber numberWithInt:3], nil]
		                       titles:[NSArray arrayWithObjects:[self hd2Text:@"OFF"], [self hd2Text:@"LOW"], [self hd2Text:@"MEDIUM"], [self hd2Text:@"HIGH"], nil] enabled:YES]];
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Button:@"FREQ_RESET" action:@selector(hd2FreqReset:) enabled:!_hd2FreqLooks]];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"FREQ_TITLE"]];
}
- (void)dealloc {
	[NSObject cancelPreviousPerformRequestsWithTarget:self];
	[super dealloc];
}
@end
