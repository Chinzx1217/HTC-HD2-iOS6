/* The page "Hardware Check" and the page of each part. Included by HD2SettingsController.m behind the pages it knows.
 *
 * Parts of the first group are judged by hd2s_check.c from what the kernel says. Parts of the second group need the user: they do
 * something for a few seconds and ask. The answer is kept in the preferences file with its time.
 * What costs power runs only while a page is open and ends by itself: sensors after 30 s and the compass after 120 s in the kernel,
 * lights and tones after seconds. The mobile radio is only asked. Nothing here writes a log; the Wi-Fi address is shown, not kept. */
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/QuartzCore.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "hd2s_check.h"

extern int IORegistryEntrySetCFProperties(unsigned int, CFTypeRef);
extern CFMutableDictionaryRef IOServiceNameMatching(const char *);
@interface PSListController (HD2Check)
- (PSSpecifier *)specifier;
@end

enum { KindPart = 30 };
static BOOL radioLocked;           /* the modem question was sent after a tap and the kernel did not take it */
enum { HcColours = HD2S_PARTS, HcTouch, HcKeys, HcKeyLight, HcVibration, HcLed, HcTorch, HcSpeaker, HcEar, HcHeadphones, HcMic, HcEnd };
static NSString *const partNames[HcEnd] = { @"HC_BATTERY", @"WIFI", @"HC_SIGNAL", @"GPS", @"HC_MOTION", @"COMPASS", @"HC_LIGHT", @"HC_NEAR", @"HC_BLUETOOTH", @"BY_GPU", @"MEMORY", @"HC_CARD",
	@"HC_COLOURS", @"HC_TOUCH", @"HC_KEYS", @"KEYS", @"VIBRATION", @"HC_LED", @"WIN_TORCH", @"HC_SPEAKER", @"HC_EAR", @"HC_HEADPHONES", @"HC_MIC" };
#define TEXT @"hd2Text"
#define COLOUR @"hd2Colour"
#define BUTTONS @"hd2Buttons"
#define DASH @"\u2013"
#define TICK @"\u2713"
#define MIC_FILE @"/private/var/tmp/leo-check.caf"

static UIColor *StateColour(int state) {
	if (state == HD2S_WORKS) return [UIColor colorWithRed:0.13f green:0.53f blue:0.16f alpha:1];
	if (state == HD2S_FAILS) return [UIColor colorWithRed:0.77f green:0.12f blue:0.12f alpha:1];
	return [UIColor grayColor];
}

/* a row with an arrow and a coloured word at its right */
@interface HD2CheckCell : PSTableCell {
	UILabel *_hd2Value;
}
@end
@implementation HD2CheckCell
- (void)refreshCellContentsWithSpecifier:(PSSpecifier *)specifier {
	[super refreshCellContentsWithSpecifier:specifier];
	if (!_hd2Value) {
		_hd2Value = [[UILabel alloc] initWithFrame:CGRectZero];
		_hd2Value.backgroundColor = [UIColor clearColor];
		_hd2Value.font = [UIFont systemFontOfSize:16];
		_hd2Value.highlightedTextColor = [UIColor whiteColor];
		_hd2Value.textAlignment = NSTextAlignmentRight;
		_hd2Value.adjustsFontSizeToFitWidth = YES;
		[_hd2Value setMinimumFontSize:11];
		[self.contentView addSubview:_hd2Value];
	}
	_hd2Value.text = [specifier propertyForKey:TEXT];
	_hd2Value.textColor = StateColour([[specifier propertyForKey:COLOUR] intValue]);
	if (_hd2Value.text) [specifier setProperty:_hd2Value.text forKey:SHOWN];
	[self setNeedsLayout];
}
- (void)layoutSubviews {
	[super layoutSubviews];
	CGRect all = self.contentView.bounds;
	float name = [self.textLabel.text sizeWithFont:self.textLabel.font].width + self.textLabel.frame.origin.x + 8, width = all.size.width - name - 8;
	_hd2Value.frame = CGRectMake(name, 0, width > 0 ? width : 0, all.size.height);
}
- (void)dealloc {
	[_hd2Value release];
	[super dealloc];
}
@end

/* one to three buttons side by side: (title, colour 0 blue 1 green 2 red, tag, enabled) each. They call hd2Press: of the page */
@interface HD2ButtonsCell : PSTableCell {
	NSArray *_hd2Made;
}
@end
@implementation HD2ButtonsCell
- (void)refreshCellContentsWithSpecifier:(PSSpecifier *)specifier {
	[super refreshCellContentsWithSpecifier:specifier];
	self.selectionStyle = UITableViewCellSelectionStyleNone;
	self.backgroundView = [[[UIView alloc] initWithFrame:CGRectZero] autorelease];
	for (UIView *old in _hd2Made) [old removeFromSuperview];
	NSMutableArray *made = [NSMutableArray array];
	for (NSArray *one in [specifier propertyForKey:BUTTONS]) {
		static const float colours[3][3] = { { 0.20f, 0.33f, 0.55f }, { 0.18f, 0.58f, 0.24f }, { 0.78f, 0.16f, 0.15f } };
		const float *c = colours[[[one objectAtIndex:1] intValue] % 3];
		UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
		b.tag = [[one objectAtIndex:2] intValue];
		b.enabled = [[one objectAtIndex:3] boolValue];
		b.alpha = b.enabled ? 1 : 0.45f;
		b.backgroundColor = [UIColor colorWithRed:c[0] green:c[1] blue:c[2] alpha:1];
		b.layer.cornerRadius = 8;
		b.titleLabel.font = [UIFont boldSystemFontOfSize:17];
		b.titleLabel.adjustsFontSizeToFitWidth = YES;
		b.showsTouchWhenHighlighted = YES;
		[b setTitle:[one objectAtIndex:0] forState:UIControlStateNormal];
		[b addTarget:nil action:@selector(hd2Press:) forControlEvents:UIControlEventTouchUpInside];   /* up the responder chain, as on the Wi-Fi page */
		[self.contentView addSubview:b];
		[made addObject:b];
	}
	[_hd2Made release];
	_hd2Made = [made retain];
	[self setNeedsLayout];
}
- (void)layoutSubviews {
	[super layoutSubviews];
	CGRect all = self.contentView.bounds;
	int n = (int)[_hd2Made count], i = 0;
	float gap = 8, width = n ? (all.size.width - gap * (n - 1)) / n : 0;
	for (UIView *b in _hd2Made) b.frame = CGRectMake((width + gap) * i++, 0, width, all.size.height);
}
- (void)dealloc {
	[_hd2Made release];
	[super dealloc];
}
@end

/* ---- tests that need the whole screen ---- */
enum { TouchRows = 12, TouchColumns = 8 };
@interface HD2FullView : UIView {
@public
	int _hd2Step;                                  /* colours: which one */
	unsigned char _hd2Cells[TouchRows][TouchColumns];
	int _hd2Left, _hd2Fingers;                     /* touch: squares not touched yet, most fingers at once */
	double _hd2Last;
	BOOL _hd2Paints;
	NSString *_hd2Words;
}
@end
@implementation HD2FullView
- (void)hd2Begin:(NSString *)words {                   /* nil = colours */
	_hd2Paints = words != nil;
	_hd2Words = [words copy];
	_hd2Left = TouchRows * TouchColumns;
	_hd2Last = Clock();
	self.multipleTouchEnabled = YES;
	self.exclusiveTouch = YES;
	self.backgroundColor = words ? [UIColor whiteColor] : [UIColor redColor];
}
- (BOOL)hd2Done { return _hd2Paints ? !_hd2Left && _hd2Fingers > 1 : _hd2Step > 4; }
- (void)drawRect:(CGRect)rect {
	(void)rect;
	if (!_hd2Paints) return;
	float w = self.bounds.size.width / TouchColumns, h = self.bounds.size.height / TouchRows;
	for (int y = 0; y < TouchRows; ++y) for (int x = 0; x < TouchColumns; ++x) {
		[(_hd2Cells[y][x] ? [UIColor colorWithRed:0.35f green:0.75f blue:0.4f alpha:1] : [UIColor colorWithWhite:0.9f alpha:1]) set];
		UIRectFill(CGRectMake(x * w + 1, y * h + 1, w - 2, h - 2));
	}
	[[UIColor blackColor] set];
	[_hd2Words drawInRect:CGRectMake(24, self.bounds.size.height / 2 - 50, self.bounds.size.width - 48, 100) withFont:[UIFont boldSystemFontOfSize:17]
	        lineBreakMode:NSLineBreakByWordWrapping alignment:NSTextAlignmentCenter];
}
- (void)hd2At:(CGPoint)p {
	int x = (int)(p.x * TouchColumns / self.bounds.size.width), y = (int)(p.y * TouchRows / self.bounds.size.height);
	if (p.x < 0 || p.y < 0 || x >= TouchColumns || y >= TouchRows || _hd2Cells[y][x]) return;
	_hd2Cells[y][x] = 1;
	--_hd2Left;
	[self setNeedsDisplay];
}
- (void)hd2Take:(UIEvent *)event {
	int down = 0;
	_hd2Last = Clock();
	for (UITouch *t in [event allTouches]) {
		if (t.phase == UITouchPhaseEnded || t.phase == UITouchPhaseCancelled) continue;
		++down;
		CGPoint b = [t locationInView:self], a = t.phase == UITouchPhaseBegan ? b : [t previousLocationInView:self];
		for (int i = 0; i <= 8; ++i) [self hd2At:CGPointMake(a.x + (b.x - a.x) * i / 8, a.y + (b.y - a.y) * i / 8)];
	}
	if (down > _hd2Fingers) _hd2Fingers = down;
}
- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)touches;
	if (_hd2Paints) { [self hd2Take:event]; return; }
	_hd2Last = Clock();
	++_hd2Step;
	self.backgroundColor = _hd2Step == 1 ? [UIColor greenColor] : _hd2Step == 2 ? [UIColor blueColor] : _hd2Step == 3 ? [UIColor whiteColor] : [UIColor blackColor];
}
- (void)touchesMoved:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)touches;
	if (_hd2Paints) [self hd2Take:event];
}
- (void)dealloc {
	[_hd2Words release];
	[super dealloc];
}
@end

/* two seconds of 1000 Hz as a WAV file; sides: 1 left, 2 right, 3 both */
static NSData *Tone(int sides) {
	enum { RATE = 44100, FRAMES = 2 * RATE, FADE = 2000 };
	NSMutableData *data = [NSMutableData dataWithLength:44 + FRAMES * 4];
	unsigned char *p = [data mutableBytes];
	const unsigned head[11] = { 0x46464952, 36 + FRAMES * 4, 0x45564157, 0x20746d66, 16, 0x00020001, RATE, RATE * 4, 0x00100004, 0x61746164, FRAMES * 4 };
	double now = 0, before = -0.14199426, twice = 2 * 0.98986748;          /* -sin and cos of one step */
	short *out = (short *)(p + 44);
	memcpy(p, head, sizeof head);
	for (int i = 0; i < FRAMES; ++i) {
		double next = twice * now - before, loud = i < FADE ? (double)i / FADE : FRAMES - i < FADE ? (double)(FRAMES - i) / FADE : 1;
		short v = (short)(now * loud * 12000);
		before = now;
		now = next;
		out[2 * i] = sides & 1 ? v : 0;
		out[2 * i + 1] = sides & 2 ? v : 0;
	}
	return data;
}
/* loaded only when a sound test is used */
static Class Sound(NSString *name) {
	(void)dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", RTLD_LAZY);
	return NSClassFromString(name);
}
static void Category(NSString *name) {
	AVAudioSession *s = [Sound(@"AVAudioSession") sharedInstance];
	if (name) [s setCategory:name error:NULL];
	[s setActive:name != nil error:NULL];
}
/* 0 = done; the driver refuses when the battery is low */
static int Torch(int level) {
	unsigned int service = IOServiceGetMatchingService(0, IOServiceNameMatching("leo-torch"));
	if (!service) return -1;
	int r = IORegistryEntrySetCFProperties(service, (CFDictionaryRef)[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:level] forKey:@"level"]);
	IOObjectRelease(service);
	return r;
}
static long long Property(unsigned int service, CFStringRef name, long long none) {
	long long n = none;
	CFTypeRef v = IORegistryEntryCreateCFProperty(service, name, NULL, 0);
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) (void)CFNumberGetValue(v, kCFNumberSInt64Type, &n);
	else if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) n = CFBooleanGetValue(v) != 0;
	if (v) CFRelease(v);
	return n;
}
static NSString *Address(void) {
	struct ifaddrs *list = NULL;
	NSString *found = DASH;
	if (getifaddrs(&list)) return found;
	for (struct ifaddrs *i = list; i; i = i->ifa_next) {
		char text[INET_ADDRSTRLEN];
		if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
		if (inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr, text, sizeof text)) { found = [NSString stringWithUTF8String:text]; break; }
	}
	freeifaddrs(list);
	return found;
}
static NSString *ResultName(int part) { return [NSString stringWithFormat:@"Hc%d", part]; }      /* seconds since 1970, times 4, plus 1 works or 2 does not */

/* ================ what list and part pages share ================ */
@interface HD2CheckBase : HD2Page {
	struct hd2s_values _hd2Values;
	double _hd2Began, _hd2Looked, _hd2AskedAt, _hd2SensorsAt;
	BOOL _hd2Open, _hd2Runs, _hd2WantsRadio, _hd2RadioNow;
	double _hd2RadioAt;                             /* when the question went out, 0 = no answer awaited */
	int _hd2ChargeKnown, _hd2Charges;
}
@end

@implementation HD2CheckBase

- (BOOL)hd2Needs:(int)part { (void)part; return YES; }
- (BOOL)hd2NeedsChips { return [self hd2Needs:HD2S_MOTION] || [self hd2Needs:HD2S_COMPASS]; }

/* leo-wifi-dhcp looks once a second and sees only the last request of that second */
- (void)hd2Ask:(unsigned)what {
	static int token = -1;
	static uint64_t number;
	if (token < 0 && notify_register_check(LEO_ASK_NAME, &token)) { token = -1; return; }
	(void)notify_set_state(token, ++number << 4 | what);
	(void)notify_post(LEO_ASK_NAME);
	_hd2AskedAt = Clock();
}
- (void)hd2ReadChips:(BOOL)on {
	(void)Change(@"Measure", on, &_hd2Test);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (void)hd2Start {
	_hd2Began = _hd2Looked = _hd2SensorsAt = Clock();
	_hd2Values.near_seen = 0;
	_hd2Runs = YES;
	_hd2WantsRadio = _hd2RadioNow && [self hd2Needs:HD2S_SIGNAL];   /* never by itself */
	if ([self hd2NeedsChips]) [self hd2ReadChips:YES];
	[self hd2Ask:LEO_ASK_LOOK];                    /* also makes the headphone contact readable */
}
/* everything off: the page is left, or Settings goes to the background */
- (void)hd2Rest {
	if (!_hd2Runs) return;
	_hd2Runs = NO;
	[self hd2Ask:LEO_ASK_END];
	if ([self hd2NeedsChips]) [self hd2ReadChips:NO];
}
- (void)hd2Away:(NSNotification *)note { (void)note; [self hd2Rest]; }
- (void)hd2Stop {
	[[NSNotificationCenter defaultCenter] removeObserver:self name:UIApplicationDidEnterBackgroundNotification object:nil];
	_hd2Open = NO;
	[self hd2Rest];
	[super hd2Stop];
}
- (void)viewWillAppear:(BOOL)animated {
	[self hd2Read];                                /* Change needs the kernel's numbers */
	if (!_hd2Open) [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(hd2Away:) name:UIApplicationDidEnterBackgroundNotification object:nil];
	_hd2Open = YES;
	[self hd2Start];
	[super viewWillAppear:animated];
}

- (void)hd2Read {
	struct hd2s_values *v = &_hd2Values;
	int near_ = v->near_seen;
	[super hd2Read];
	memset(v, 0, sizeof *v);
	v->has_gl = _hd2Supported; v->gl = _hd2State;
	v->has_test = _hd2HasTest; v->test = _hd2Test;
	v->has_check = _hd2HasCheck; v->check = _hd2Check;
	v->has_gps = Ask("kern.leogps", &v->gps, sizeof v->gps, LEO_GPS_VERSION);
	ReadMemory(&v->memory);
	v->has_memory = v->memory.total != 0;
	v->waited = _hd2Runs ? (int)(Clock() - _hd2Began) : -1;
	v->near_seen = _hd2HasCheck ? hd2s_near_seen(near_, &_hd2Check) : near_;
	_hd2ChargeKnown = _hd2Charges = 0;
	unsigned int service = IOServiceGetMatchingService(0, IOServiceMatching("IOS6LeoBatteryTelemetry"));
	if (service) {
		long long ma = Property(service, CFSTR("CurrentMilliamps"), 1 << 30);
		v->mv = (int)Property(service, CFSTR("VoltageMillivolts"), 0);
		v->has_battery = v->mv != 0 && Property(service, CFSTR("ReadingValid"), 0) == 1;     /* the last attempt, not an old value */
		v->has_ma = ma != 1 << 30;
		v->ma = v->has_ma ? (int)ma : 0;
		v->percent = (int)Property(service, CFSTR("EstimatedPercentHundredths"), -1);
		v->has_percent = v->percent >= 0 && Property(service, CFSTR("CapacityEstimateValid"), 0) == 1;
		_hd2ChargeKnown = Property(service, CFSTR("ChargingObservationKnown"), 0) == 1;
		_hd2Charges = Property(service, CFSTR("ChargingObserved"), 0) == 1;
		IOObjectRelease(service);
	}
	service = IOServiceGetMatchingService(0, IOServiceMatching("IOS6LeoWiFiController"));
	if (service) {
		CFTypeRef d = IORegistryEntryCreateCFProperty(service, CFSTR("HD2WiFiStatus"), NULL, 0);
		IOObjectRelease(service);
		if (d && CFGetTypeID(d) == CFDictionaryGetTypeID()) {
			int state = [[(NSDictionary *)d objectForKey:@"State"] intValue];     /* 0 off, 1 starting, 2 idle, 3 joining, 4 connected, 5 fault */
			v->has_wifi = state != 5;
			v->wifi_connected = state == 4;
			v->rssi = v->wifi_connected ? (int)[[(NSDictionary *)d objectForKey:@"RSSI"] longLongValue] : 0;
		}
		if (d) CFRelease(d);
	}
}
- (void)hd2Look:(NSTimer *)timer {
	double now = Clock();
	if ([[UIApplication sharedApplication] applicationState] == UIApplicationStateBackground) return;
	if (_hd2Open && (!_hd2Runs || now - _hd2Looked > 5)) [self hd2Start];  /* back from the background: the parts need their time again */
	_hd2Looked = now;
	if (_hd2Runs && ([self hd2Needs:HD2S_LIGHT] || [self hd2Needs:HD2S_NEAR]) && now - _hd2SensorsAt > 24) {                            /* the kernel ends them after 30 seconds */
		_hd2SensorsAt = now;
		[self hd2Ask:LEO_ASK_LOOK];
	} else if (_hd2Runs && _hd2WantsRadio && now - _hd2AskedAt > 1.5) {
		_hd2WantsRadio = NO;
		if (_hd2RadioNow || (_hd2Check.radio_ask != LEO_RUN_NOW && (_hd2Check.radio_ask != LEO_RUN_DONE || _hd2Check.radio_age > 60))) { [self hd2Ask:LEO_ASK_RADIO]; _hd2RadioAt = now; }
		_hd2RadioNow = NO;
	}
	if (_hd2Runs && _hd2HasTest && _hd2Test.left && _hd2Test.left < 10 && [self hd2NeedsChips]) [self hd2ReadChips:YES];
	if (_hd2RadioAt > 0 && now - _hd2RadioAt > 5) {     /* leo-wifi-dhcp hands it on within a second; a kernel that takes it says so at once */
		radioLocked = _hd2HasCheck && _hd2Check.radio_ask == LEO_RUN_NEVER;
		_hd2RadioAt = 0;
	}
	[super hd2Look:timer];
}

- (long long)hd2Answer:(int)part {
	long long n = Number(ResultName(part));
	return n > 0 && (n & 3) && (n & 3) != 3 ? n : 0;
}
- (struct hd2s_verdict)hd2Verdict:(int)part {
	struct hd2s_verdict v = { HD2S_UNTESTED, "HC_UNTESTED" }, good = { HD2S_WORKS, "HC_WORKS" }, bad = { HD2S_FAILS, "HC_FAILS" };
	if (part == HD2S_SIGNAL && radioLocked && _hd2Check.radio_ask == LEO_RUN_NEVER) { v.text = [@"HC_LOCKED" UTF8String]; return v; }
	if (part < HD2S_PARTS) return hd2s_verdict(part, &_hd2Values);
	if (part == HcKeys && _hd2HasCheck) {                                  /* each key was pressed since the phone started: that is proof */
		int all = 1;
		for (int k = 0; k < LEO_KEY_COUNT; ++k) if (k != LEO_KEY_UNUSED && !_hd2Check.keys[k]) all = 0;
		if (all) return good;
	}
	long long n = [self hd2Answer:part];
	return !n ? v : (n & 3) == 1 ? good : bad;
}
/* word and colour of a row; the word is what is compared */
- (NSString *)hd2Mark:(PSSpecifier *)row part:(int)part more:(BOOL)more {
	struct hd2s_verdict v = [self hd2Verdict:part];
	NSString *text = [self hd2Text:[NSString stringWithUTF8String:v.text]];
	if (more && part == HD2S_BATTERY && v.state == HD2S_WORKS && _hd2Values.has_percent) text = [NSString stringWithFormat:@"%d%%  %@", _hd2Values.percent / 100, text];
	if (more && part == HD2S_WIFI && v.state == HD2S_WORKS) text = [NSString stringWithFormat:@"%@  %@", [self hd2Text:@"HC_CONNECTED"], text];
	[row setProperty:text forKey:TEXT];
	[row setProperty:[NSNumber numberWithInt:v.state] forKey:COLOUR];
	return text;
}
@end

/* ================ one part ================ */
enum { PressStart = 1, PressSecond, PressThird, PressYes, PressNo };
enum { TestIdle, TestRuns, TestAsks };
enum { RowState = 100, RowLast, RowLevel };

@interface HD2PartController : HD2CheckBase {
	int _hd2Phase, _hd2Level;
	BOOL _hd2Problem;
	double _hd2Until;
	NSTimer *_hd2Fast;
	AVAudioPlayer *_hd2Player;
	AVAudioRecorder *_hd2Recorder;
	HD2FullView *_hd2Full;
}
@end

@implementation HD2PartController

- (int)hd2Part { return [[[self specifier] propertyForKey:KEY] intValue]; }
- (BOOL)hd2Needs:(int)part { return [self hd2Part] == part; }
- (PSSpecifier *)hd2Line:(NSString *)text key:(int)key { return [self hd2Row:text cell:@"PSTitleValueCell" kind:KindPart key:key enabled:YES]; }
/* the state, with its colour */
- (PSSpecifier *)hd2StateLine:(NSString *)text {
	PSSpecifier *row = [self hd2Row:text cell:@"PSTitleValueCell" kind:0 key:RowState enabled:YES];
	[row setProperty:[HD2CheckCell class] forKey:@"cellClass"];
	[row setProperty:[NSNumber numberWithInt:KindPart] forKey:KIND];
	[row setProperty:[self hd2Mark:row part:[self hd2Part] more:NO] forKey:SHOWN];
	return row;
}
- (PSSpecifier *)hd2Buttons:(NSArray *)buttons {
	PSSpecifier *row = [self hd2Row:@"" cell:@"PSTitleValueCell" kind:0 key:0 enabled:YES];
	NSMutableString *shape = [NSMutableString string];
	for (NSArray *b in buttons) [shape appendFormat:@"%@%@", [b objectAtIndex:0], [b objectAtIndex:3]];
	[row setProperty:[HD2ButtonsCell class] forKey:@"cellClass"];
	[row setProperty:buttons forKey:BUTTONS];
	[row setProperty:shape forKey:FOOTER];                                 /* only for the comparison of rows; Preferences reads a footer from groups */
	return row;
}
- (NSArray *)hd2Name:(NSString *)text colour:(int)colour tag:(int)tag enabled:(BOOL)enabled {
	return [NSArray arrayWithObjects:[self hd2Text:text], [NSNumber numberWithInt:colour], [NSNumber numberWithInt:tag], [NSNumber numberWithBool:enabled], nil];
}

/* nil = it can be tried; else the text that says why not */
- (NSString *)hd2Missing:(int)part {
	unsigned have = _hd2HasCheck ? _hd2Check.have : 0;
	long long light = Number(KeyName(LEO_KEYS_LIGHT));
	BOOL there = YES;
	switch (part) {
	case HcKeys: there = have >> LEO_CH_KEYS & 1; break;
	case HcKeyLight:
		there = _hd2HasKeys && (_hd2Keys.have >> LEO_KEYS_PREVIEW & 1);
		if (there && !(light < 0 ? (long long)_hd2Keys.defaults[LEO_KEYS_LIGHT] : light)) return @"HC_SWITCH_OFF";
		break;
	case HcVibration:
		there = [self hd2Has:LEO_HD2_VIB];
		if (there && !Wanted(LEO_HD2_VIB)) return @"HC_SWITCH_OFF";
		break;
	case HcLed: there = have >> LEO_CH_LED & 1; break;
	case HcSpeaker:
		there = have >> LEO_CH_AUDIO & 1;
		if (there && _hd2Check.jack == LEO_JACK_IN) return @"HC_UNPLUG";
		break;
	case HcEar: case HcHeadphones: there = have >> LEO_CH_AUDIO & 1; break;
	case HcMic: there = have >> LEO_CH_MIC & 1; break;
	}
	return there ? nil : @"HC_NO_TEST";
}
- (void)hd2FillTest:(NSMutableArray *)list part:(int)part {
	static NSString *const hows[] = { @"HC_HOW_COLOURS", @"HC_HOW_TOUCH", @"HC_HOW_KEYS", @"HC_HOW_KEYLIGHT", @"HC_HOW_VIBRATION", @"HC_HOW_LED", @"HC_HOW_TORCH", @"HC_HOW_SPEAKER", @"HC_HOW_EAR", @"HC_HOW_HEADPHONES", @"HC_HOW_MIC" };
	static NSString *const asks[] = { @"HC_ASK_COLOURS", @"HC_ASK_TOUCH", @"HC_ASK_KEYS", @"HC_ASK_LIGHT", @"HC_ASK_VIBRATION", @"HC_ASK_LIGHT", @"HC_ASK_LIGHT", @"HC_ASK_SOUND", @"HC_ASK_SOUND", @"HC_ASK_SIDES", @"HC_ASK_MIC" };
	NSString *missing = [self hd2Missing:part], *how = [self hd2Text:missing ? missing : hows[part - HcColours]];
	BOOL runs = _hd2Phase == TestRuns, ready = !missing && !runs, sound = part >= HcSpeaker;
	if (_hd2Problem) how = [NSString stringWithFormat:@"%@\n%@", [self hd2Text:part == HcTorch ? @"HC_TORCH_NO" : @"HC_NOT_STARTED"], how];
	[list addObject:[self hd2Group:nil footer:how]];
	if (part == HcKeys) {
		static NSString *const names[LEO_KEY_COUNT] = { @"HC_KEY_HOME", @"HC_KEY_POWER", @"HC_KEY_UP", @"HC_KEY_DOWN", nil, @"HC_KEY_GREEN", @"HC_KEY_BACK", @"WINDOWS_KEY" };
		for (int k = 0; !missing && k < LEO_KEY_COUNT; ++k) if (names[k]) [list addObject:[self hd2Line:names[k] key:k]];
	} else {
		if (part == HcMic && runs) [list addObject:[self hd2Line:_hd2Recorder ? @"HC_LEVEL" : @"HC_PLAYS" key:RowLevel]];
		if (part == HcHeadphones && !missing) [list addObject:[self hd2Line:@"HC_PLUGGED" key:0]];
		NSArray *buttons;
		if (part == HcLed)
			buttons = [NSArray arrayWithObjects:[self hd2Name:@"HC_GREEN" colour:0 tag:PressStart enabled:ready], [self hd2Name:@"HC_AMBER" colour:0 tag:PressSecond enabled:ready],
			           [self hd2Name:@"HC_BLINK" colour:0 tag:PressThird enabled:ready], nil];
		else if (part == HcHeadphones) {
			ready = ready && _hd2Check.jack != LEO_JACK_OUT;
			buttons = [NSArray arrayWithObjects:[self hd2Name:@"HC_LEFT" colour:0 tag:PressStart enabled:ready], [self hd2Name:@"HC_RIGHT" colour:0 tag:PressSecond enabled:ready], nil];
		} else
			buttons = [NSArray arrayWithObject:[self hd2Name:runs ? @"HC_RUNS" : part == HcMic ? @"HC_RECORD" : sound ? @"HC_PLAY" : @"CAL_START" colour:0 tag:PressStart enabled:ready]];
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[self hd2Buttons:buttons]];
	}
	if (_hd2Phase == TestAsks || (part == HcKeys && !missing && [self hd2Verdict:part].state != HD2S_WORKS)) {
		NSArray *no = [self hd2Name:part == HcKeys ? @"HC_KEY_DEAD" : sound ? @"HC_NO_SOUND" : @"HC_NO" colour:2 tag:PressNo enabled:YES];
		NSArray *yes = [self hd2Name:sound ? @"HC_YES_SOUND" : @"HC_YES" colour:1 tag:PressYes enabled:YES];
		[list addObject:[self hd2Group:asks[part - HcColours] footer:nil]];
		[list addObject:[self hd2Buttons:part == HcKeys ? [NSArray arrayWithObject:no] : [NSArray arrayWithObjects:yes, no, nil]]];
	}
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_LEAVE_NOTE"]]];
	[list addObject:[self hd2StateLine:@"HC_RESULT"]];
	[list addObject:[self hd2Line:@"HC_LAST" key:RowLast]];
}
- (void)hd2Fill:(NSMutableArray *)list {
	static NSString *const notes[HD2S_PARTS] = { @"HC_NOTE_BATTERY", nil, @"HC_NOTE_SIGNAL", @"HC_NOTE_GPS", @"HC_NOTE_MOTION", @"HC_NOTE_COMPASS", @"HC_NOTE_LIGHT", @"HC_NOTE_NEAR", @"HC_NOTE_BLUETOOTH", @"HC_NOTE_GPU", @"MEM_NOTE", @"HC_NOTE_CARD" };
	static NSString *const rows[HD2S_PARTS][7] = {
		{ @"HC_PERCENT", @"HC_VOLTS", @"HC_AMPS", @"HC_WATTS", @"HC_CHARGES", @"HC_TEMPERATURE" }, { @"HC_CONNECTION", @"STRENGTH", @"HC_ADDRESS" }, { @"HC_RADIO", @"STRENGTH" },
		{ @"GPS_RECEIVER", @"GPS_LISTED", @"GPS_HEARD", @"GPS_USED", @"GPS_BEST" }, { @"HC_AXIS_X", @"HC_AXIS_Y", @"HC_AXIS_Z" }, { @"HC_AXIS_X", @"HC_AXIS_Y", @"HC_AXIS_Z" },
		{ @"HC_READING", @"HC_LUX" }, { @"CAL_NOW", @"HC_SEEN_NEAR", @"HC_SEEN_FAR" }, { @"HC_CHIP", @"HC_FIRMWARE", @"HC_RECEIVED", @"HC_SENT" }, { @"RENDERER" },
		{ @"MEM_TOTAL", @"MEM_USED", @"MEM_FREE" }, { @"HC_READS", @"HC_ERRORS", @"HC_REPEATS", @"HC_SPACE" } };
	int part = [self hd2Part];
	if (part >= HD2S_PARTS) { [self hd2FillTest:list part:part]; return; }
	NSString *note = part == HD2S_SIGNAL && radioLocked && _hd2Check.radio_ask == LEO_RUN_NEVER ? @"HC_LOCKED_NOTE" : notes[part];
	[list addObject:[self hd2Group:nil footer:note ? [self hd2Text:note] : nil]];
	[list addObject:[self hd2StateLine:@"HC_STATE"]];
	for (int i = 0; i < 7 && rows[part][i]; ++i) [list addObject:[self hd2Line:rows[part][i] key:i]];
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Button:@"HC_AGAIN" action:@selector(hd2Again:) enabled:YES]];
}
- (void)hd2Again:(PSSpecifier *)row {
	(void)row;
	_hd2RadioNow = YES;
	[self hd2Start];
	[self hd2Look:nil];
}

/* ---- the numbers ---- */
static NSString *Count(unsigned n) { return [NSString stringWithFormat:@"%u", n]; }
- (NSString *)hd2Value:(int)key of:(int)part {
	const struct hd2s_values *v = &_hd2Values;
	const struct leo_check_state *c = &v->check;
	BOOL answered = c->radio_ask == LEO_RUN_DONE;
	int mw = hd2s_milliwatts(v->mv, v->ma);
	switch (part) {
	case HD2S_BATTERY:
		if (key == 0) return v->has_percent ? [NSString stringWithFormat:@"%d%%", v->percent / 100] : DASH;
		if (key == 1) return v->has_battery ? [NSString stringWithFormat:@"%d.%02d V", v->mv / 1000, v->mv % 1000 / 10] : DASH;
		if (key == 2) return v->has_ma ? [NSString stringWithFormat:@"%d mA", v->ma] : DASH;
		if (key == 3) return v->has_ma && v->has_battery ? [NSString stringWithFormat:@"%d.%02d W", mw / 1000, mw % 1000 / 10] : DASH;
		if (key == 4) return _hd2ChargeKnown ? [self hd2Text:_hd2Charges ? @"HC_CHARGING" : @"HC_NOT_CHARGING"] : DASH;
		return [self hd2Text:@"HC_NO_DATA"];                           /* the kernel's temperature is not calibrated */
	case HD2S_WIFI:
		if (key == 0) return [self hd2Text:v->wifi_connected ? @"HC_CONNECTED" : @"HC_NOT_CONNECTED"];
		if (key == 1) return v->rssi < 0 ? [NSString stringWithFormat:@"%d dBm", v->rssi] : DASH;
		return v->wifi_connected ? Address() : DASH;
	case HD2S_SIGNAL:
		if (key == 0) return answered && c->radio ? [self hd2Text:c->radio == LEO_RADIO_ON ? @"HC_ON" : @"GPS_IS_OFF"] : DASH;
		return answered && c->signal < 0 ? [NSString stringWithFormat:@"%d dBm", c->signal] : DASH;
	case HD2S_GPS:
		if (key == 0) return [self hd2Text:v->gps.state == LEO_GPS_FIX ? @"GPS_FOUND" : v->gps.state == LEO_GPS_SEARCHING ? @"GPS_SEARCHES" : [NSString stringWithUTF8String:hd2s_verdict(part, v).text]];
		if (v->gps.state != LEO_GPS_FIX && v->gps.state != LEO_GPS_SEARCHING) return DASH;
		if (key == 4) return v->gps.best ? [NSString stringWithFormat:@"%u dB", v->gps.best] : DASH;
		return Count(key == 1 ? v->gps.listed : key == 2 ? v->gps.heard : v->gps.state == LEO_GPS_FIX ? v->gps.used : 0);
	case HD2S_MOTION: return v->test.acc_ms >= 0 && v->test.acc_ms <= HD2S_FRESH_MS ? [NSString stringWithFormat:@"%.2f g", v->test.acc[key % 3] / 256.0] : DASH;
	case HD2S_COMPASS: return v->test.sample && v->test.raw_ms >= 0 && v->test.raw_ms <= HD2S_FRESH_MS ? [NSString stringWithFormat:@"%d", (int)v->test.raw[key % 3]] : DASH;
	case HD2S_LIGHT:
		if (c->sensor[0].raw < 0 || !c->sensor[0].have) return DASH;
		return key == 0 ? Count((unsigned)c->sensor[0].raw) : c->sensor[0].lux >= 0 ? [NSString stringWithFormat:@"%d lx", (int)c->sensor[0].lux] : DASH;
	case HD2S_NEAR:
		if (key == 0) return c->sensor[1].raw < 0 || !c->sensor[1].have ? DASH : [self hd2Text:c->sensor[1].raw ? @"HC_IS_NEAR" : @"HC_IS_FAR"];
		return v->near_seen & key ? TICK : DASH;                       /* 1 near, 2 far */
	case HD2S_BLUETOOTH:
		if (!(c->have >> LEO_CH_BT & 1)) return DASH;
		if (key == 0) return [self hd2Text:c->bt_power ? @"HC_ON" : @"GPS_IS_OFF"];
		if (key == 1) return [self hd2Text:c->bt_patch == LEO_BT_PATCH_LOADED ? @"HC_LOADED" : c->bt_patch == LEO_BT_PATCH_FAILED ? @"HC_FAILS" : @"HC_NOT_YET"];
		return [NSString stringWithFormat:@"%u B", key == 2 ? c->bt_rx : c->bt_tx];
	case HD2S_GPU: return [self hd2Text:[NSString stringWithUTF8String:hd2s_renderer(&_hd2State, _hd2Supported)]];
	case HD2S_MEMORY: return v->has_memory ? [NSString stringWithFormat:@"%d MB", key == 0 ? v->memory.total : key == 1 ? v->memory.used : v->memory.free] : DASH;
	case HD2S_CARD:
		if (key == 3) {
			long long space = [[[[NSFileManager defaultManager] attributesOfFileSystemForPath:@"/private/var" error:NULL] objectForKey:NSFileSystemFreeSize] longLongValue];
			return space > 0 ? [NSString stringWithFormat:@"%lld MB", space >> 20] : DASH;
		}
		return c->have >> LEO_CH_CARD & 1 ? Count(key == 0 ? c->card_reads : key == 1 ? c->card_failed : c->card_restarts) : DASH;
	}
	return DASH;
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindPart) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue], part = [self hd2Part];
	if (key == RowState) return [self hd2Mark:row part:part more:NO];
	if (key == RowLast) {
		long long n = [self hd2Answer:part];
		return n ? [NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSince1970:(double)(n >> 2)] dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterShortStyle] : DASH;
	}
	if (key == RowLevel) {
		NSMutableString *bar = [NSMutableString string];
		for (int i = 0; i < 10; ++i) [bar appendString:i < _hd2Level ? @"\u25CF" : @"\u25CB"];
		return bar;
	}
	if (part == HcKeys) return _hd2Check.keys[key & 7] ? TICK : [self hd2Text:@"HC_PRESS_IT"];
	if (part == HcHeadphones) return _hd2Check.jack == LEO_JACK_UNKNOWN ? DASH : [self hd2Text:_hd2Check.jack == LEO_JACK_IN ? @"HC_YES" : @"HC_NO"];
	return [self hd2Value:key of:part];
}

/* ---- the tests ---- */
- (void)hd2EndTest {
	int part = [self hd2Part];
	[_hd2Fast invalidate];
	_hd2Fast = nil;
	if (_hd2Phase == TestRuns && part == HcTorch) (void)Torch(0);
	if (_hd2Phase == TestRuns && part == HcLed) [self hd2Ask:LEO_ASK_LED];
	if (_hd2Player || _hd2Recorder) {
		[_hd2Player stop];
		[_hd2Recorder stop];
		[_hd2Player release];
		[_hd2Recorder release];
		_hd2Player = nil;
		_hd2Recorder = nil;
		Category(nil);
		if (part == HcMic) (void)[[NSFileManager defaultManager] removeItemAtPath:MIC_FILE error:NULL];
	}
	if (_hd2Full) {
		[_hd2Full removeFromSuperview];
		[_hd2Full release];
		_hd2Full = nil;
		[[UIApplication sharedApplication] setStatusBarHidden:NO withAnimation:UIStatusBarAnimationNone];
	}
	_hd2Level = 0;
	_hd2Phase = TestIdle;
}
- (void)hd2Store:(BOOL)works {
	Put(ResultName([self hd2Part]), (long long)[[NSDate date] timeIntervalSince1970] * 4 + (works ? 1 : 2));
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (BOOL)hd2Play:(NSData *)tone {                       /* nil = what the microphone recorded */
	Category(@"AVAudioSessionCategoryPlayback");
	_hd2Player = tone ? [[Sound(@"AVAudioPlayer") alloc] initWithData:tone error:NULL] : [[Sound(@"AVAudioPlayer") alloc] initWithContentsOfURL:[NSURL fileURLWithPath:MIC_FILE] error:NULL];
	return [_hd2Player play];
}
- (BOOL)hd2Record {
	NSDictionary *how = [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:0x6c70636d /* lpcm */], @"AVFormatIDKey", [NSNumber numberWithDouble:16000], @"AVSampleRateKey",
	                     [NSNumber numberWithInt:1], @"AVNumberOfChannelsKey", [NSNumber numberWithInt:16], @"AVLinearPCMBitDepthKey", nil];
	Category(@"AVAudioSessionCategoryRecord");
	_hd2Recorder = [[Sound(@"AVAudioRecorder") alloc] initWithURL:[NSURL fileURLWithPath:MIC_FILE] settings:how error:NULL];
	[_hd2Recorder setMeteringEnabled:YES];
	return [_hd2Recorder record];
}
- (void)hd2Press:(UIButton *)button {
	int part = [self hd2Part], tag = (int)button.tag;
	if (part < HD2S_PARTS) return;
	if (tag == PressYes || tag == PressNo) {
		[self hd2EndTest];
		[self hd2Store:tag == PressYes];
		[self hd2Look:nil];
		return;
	}
	if (_hd2Phase == TestRuns || [self hd2Missing:part]) return;
	[self hd2EndTest];
	double length = 2;
	BOOL good = YES;
	switch (part) {
	case HcColours: case HcTouch: {
		UIWindow *window = self.view.window;
		if (!window) return;
		_hd2Full = [[HD2FullView alloc] initWithFrame:window.bounds];
		[_hd2Full hd2Begin:part == HcTouch ? [self hd2Text:@"HC_PAINT"] : nil];
		[[UIApplication sharedApplication] setStatusBarHidden:YES withAnimation:UIStatusBarAnimationNone];
		[window addSubview:_hd2Full];
		length = 180;
		break;
	}
	case HcKeyLight: {
		long long n = Number(@"KeyPreview");
		Put(@"KeyPreview", (n < 0 ? 0 : n % 1000000) + 1);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		length = 4;
		break;
	}
	case HcVibration: Buzz(); length = 1; break;
	case HcLed: [self hd2Ask:LEO_ASK_LED + (unsigned)(tag - PressStart + 1)]; length = 5; break;
	case HcTorch: good = !Torch(1); length = 3; break;
	case HcSpeaker: good = [self hd2Play:Tone(3)]; break;
	case HcEar: [self hd2Ask:LEO_ASK_EAR]; length = 4; break;
	case HcHeadphones: good = [self hd2Play:Tone(tag == PressStart ? 1 : 2)]; break;
	case HcMic: good = [self hd2Record]; length = 3; break;
	}
	if (good) {
		_hd2Phase = TestRuns;
		_hd2Until = Clock() + length;
		_hd2Fast = [NSTimer scheduledTimerWithTimeInterval:0.2 target:self selector:@selector(hd2Tick:) userInfo:nil repeats:YES];
	} else [self hd2EndTest];
	_hd2Problem = !good;
	[self hd2Look:nil];
}
/* five times a second while a test runs */
- (void)hd2Tick:(NSTimer *)timer {
	(void)timer;
	int part = [self hd2Part], level = 0;
	double now = Clock();
	if (_hd2Phase != TestRuns) return;
	BOOL done = _hd2Full && [_hd2Full hd2Done], over = now >= _hd2Until || done || (_hd2Full && now - _hd2Full->_hd2Last > 15);
	if (over && _hd2Recorder) {                                            /* recorded: play it back */
		[_hd2Recorder stop];
		[_hd2Recorder release];
		_hd2Recorder = nil;
		_hd2Level = 0;
		_hd2Until = now + 3.5;
		if (![self hd2Play:nil]) { [self hd2EndTest]; _hd2Problem = YES; }
		[self hd2Look:nil];
		return;
	}
	if (over) {
		[self hd2EndTest];
		[self hd2Read];
		if (part == HcTouch && done) [self hd2Store:YES];              /* every square and two fingers arrived: nothing to ask */
		else if (part == HcEar && _hd2Check.ear != LEO_RUN_DONE) _hd2Problem = YES;
		else _hd2Phase = TestAsks;
		[self hd2Look:nil];
		return;
	}
	if (_hd2Recorder) {
		[_hd2Recorder updateMeters];
		level = (int)(([_hd2Recorder averagePowerForChannel:0] + 50) / 4);
		level = level < 0 ? 0 : level > 10 ? 10 : level;
	}
	if (level != _hd2Level) {
		_hd2Level = level;
		[self hd2Look:nil];
	}
}
- (void)hd2Rest {
	[self hd2EndTest];
	[super hd2Rest];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:partNames[[self hd2Part]]]];
}
@end

/* ================ the list ================ */
@interface HD2CheckController : HD2CheckBase
@end
@implementation HD2CheckController
- (void)hd2Fill:(NSMutableArray *)list {
	for (int part = 0; part < HcEnd; ++part) {
		if (part == 0) [list addObject:[self hd2Group:@"HC_BY_ITSELF" footer:[self hd2Text:@"HC_GYRO_NOTE"]]];
		if (part == HD2S_PARTS) [list addObject:[self hd2Group:@"HC_WITH_YOU" footer:[self hd2Text:@"HC_CAMERA_NOTE"]]];
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:partNames[part]] target:self set:NULL get:NULL detail:[HD2PartController class]
		                                                    cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil];
		[row setProperty:[HD2CheckCell class] forKey:@"cellClass"];
		[row setProperty:[NSNumber numberWithInt:KindPart] forKey:KIND];
		[row setProperty:[NSNumber numberWithInt:part] forKey:KEY];
		[row setProperty:[self hd2Mark:row part:part more:YES] forKey:SHOWN];
		[list addObject:row];
	}
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindPart) return [super hd2Now:row];
	return [self hd2Mark:row part:[[row propertyForKey:KEY] intValue] more:YES];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"HC_TITLE"]];
}
@end
