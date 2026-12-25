/* The page "HTC HD2" in Settings and its pages "Key Lights" and "Calibrate": switches for this phone's own parts, Apple's cells only.
 *
 * It writes nothing but its preferences file, as the normal user, and asks for one sample vibration. leo-wifi-dhcp (root)
 * sees the change within a second and hands it to the kernel, which checks it again. What is shown comes from the read-only
 * side of sysctl kern.leohd2, leotest, leokeys and leokeyvib, from the battery service and from the memory counters, asked when a page opens and every
 * two seconds while it is open, never else. A row that this kernel cannot do is not shown.
 *
 * About PSListController (own array of specifiers, setSpecifiers: may come back in here) see HD2WiFiController.m.
 */
#import "../../../../wifi-panel/src/Preferences.h"
#include <sys/types.h>
#include <sys/sysctl.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <stdio.h>
#include "hd2s_model.h"
#include "hd2s_more.h"
#include "leo_winkey.h"
#include "winkey_choice.h"
#include <notify.h>
#include <unistd.h>
#include "hd2s_fit.h"
#include "hd2s_memory.h"
#include "leo_ram.h"
#include "hd2s_gps.h"
#include "hd2s_risky.h"
#include "hd2s_storage.h"
#include "hd2s_keep.h"
#include "hd2s_flicker.h"
#include <sys/param.h>
#include <sys/mount.h>

@interface PSListController (HD2Used)
- (void)reloadSpecifier:(PSSpecifier *)specifier;
@end
@interface PSSpecifier (HD2Used)
- (void)setValues:(NSArray *)values titles:(NSArray *)titles;
- (void)setButtonAction:(SEL)action;
@end
@interface PSListItemsController : PSListController
@end

extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern unsigned int IOServiceGetMatchingService(unsigned int, CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(unsigned int, CFStringRef, CFAllocatorRef, unsigned int);
extern int IOObjectRelease(unsigned int);

#define HD2S_DOMAIN CFSTR("org.htcleo.hd2settings")
#define SECONDS 2.0
#define KIND @"hd2Kind"
#define KEY @"hd2Key"
#define SHOWN @"hd2Shown"
#define ENABLED @"enabled"
#define FOOTER @"footerText"
enum { KindRenderer = 1, KindKernel, KindVoltage, KindCurrent, KindSwitch, KindTest, KindNumber, KindVibration, KindStrength, KindRam, KindGps = 12, KindRisky = 14 };
enum { Off = -1 };      /* a number that is not in the file */

/* ---- hold Home for Voice Control ---- */
enum { KindHomeVoice = 13 };
/* our library in SpringBoard says that it can, and launchd may start Apple's speech server */
static BOOL HomeVoiceThere(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check(VOICE_NOTIFY, &token)) { token = -1; return NO; }
	return !notify_get_state(token, &state) && state == 1 && !access("/System/Library/LaunchDaemons/com.apple.voiced.plist", F_OK);
}
/* on until somebody switches it off, as in SpringBoard */
static BOOL HomeVoice(void) {
	Boolean there = false, on = CFPreferencesGetAppBooleanValue(CFSTR(VOICE_KEY), HD2S_DOMAIN, &there);
	return there ? on != 0 : YES;
}

/* ---- the file ---- */
static long long Number(NSString *name) {
	long long n = Off;
	CFTypeRef v = CFPreferencesCopyAppValue((CFStringRef)name, HD2S_DOMAIN);
	if (v && CFGetTypeID(v) == CFNumberGetTypeID() && !CFNumberIsFloatType(v)) (void)CFNumberGetValue(v, kCFNumberSInt64Type, &n);
	if (v) CFRelease(v);
	return n;
}
static void Put(NSString *name, long long n) {
	CFPreferencesSetAppValue((CFStringRef)name, (CFPropertyListRef)[NSNumber numberWithLongLong:n], HD2S_DOMAIN);
}
static NSString *SwitchName(int key) {
	switch (key) {
	case LEO_HD2_VIB: return @"Vibration";
	case LEO_HD2_BACK: return @"BackKey";
	case LEO_HD2_LED: return @"Light";
	}
	return @"";
}
/* everything of this kind is on until somebody switches it off */
static BOOL Wanted(int key) {
	Boolean there = false, on = CFPreferencesGetAppBooleanValue((CFStringRef)SwitchName(key), HD2S_DOMAIN, &there);
	return there ? on != 0 : YES;
}
static NSString *TestName(int key) {
	switch (key) {
	case LEO_R_GPU: return @"RiskGPU";
	case LEO_R_SPEED: return @"RiskSpeed";
	case LEO_R_TOUCH: return @"RiskTouch";
	}
	return [NSString stringWithFormat:@"Test%d", key];
}
static NSString *KeyName(int key) { return [NSString stringWithFormat:@"Key%d", key]; }
static BOOL Ask(const char *node, void *state, size_t size, unsigned version) {
	size_t n = size;
	if (!sysctlbyname(node, state, &n, NULL, 0) && n == size && *(unsigned *)state == version) return YES;
	memset(state, 0, size);
	return NO;
}

/* a test feature or the calibration to a new level; returns the number of this change, 0 = none left */
static unsigned Change(NSString *name, unsigned level, const struct leo_test_state *t) {
	long long asked[LEO_R_END];
	asked[0] = Number(@"Measure");
	for (int k = 1; k < LEO_R_END; ++k) asked[k] = LEO_R_ALL >> k & 1 ? Number(TestName(k)) : Off;
	unsigned next = hd2s_ask(asked, LEO_R_END, t, level);
	if (next) Put(name, next);
	return next >> 4;
}

/* ================ what the pages share ================ */
@interface HD2Page : PSListController {
	NSArray *_hd2Specifiers, *_hd2Before;     /* before: a list page that is just closing still knows its old row */
	NSString *_hd2Shape;
	BOOL _hd2Publishing;
	NSTimer *_hd2Timer;
	struct leo_hd2_state _hd2State;
	struct leo_test_state _hd2Test;
	struct leo_keys_state _hd2Keys;
	struct leo_keyvib_state _hd2Vib;
	BOOL _hd2Supported, _hd2HasTest, _hd2HasKeys, _hd2HasVib;
	struct leo_winkey_state _hd2Windows;
	BOOL _hd2HomeVoice;
	struct leo_check_state _hd2Check;
	BOOL _hd2HasCheck;
}
- (void)hd2Read;
- (void)hd2Fill:(NSMutableArray *)list;
- (id)hd2Now:(PSSpecifier *)row;
- (void)hd2Look:(NSTimer *)timer;
- (void)hd2Stop;
- (id)hd2Get:(PSSpecifier *)row;
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row;
@end

@implementation HD2Page

- (NSString *)hd2Text:(NSString *)key {
	return [[NSBundle bundleForClass:[HD2Page class]] localizedStringForKey:key value:@"" table:@"HD2Settings"];
}
- (BOOL)hd2Has:(int)key { return _hd2Supported && (_hd2State.have >> key & 1); }
- (BOOL)hd2Tests:(int)key { return _hd2HasTest && (_hd2Test.have >> key & 1); }

- (void)hd2Read {
	_hd2Supported = Ask("kern.leohd2", &_hd2State, sizeof _hd2State, LEO_HD2_VERSION);
	_hd2HasTest = Ask("kern.leotest", &_hd2Test, sizeof _hd2Test, LEO_TEST_VERSION);
	_hd2HasKeys = Ask("kern.leokeys", &_hd2Keys, sizeof _hd2Keys, LEO_KEYS_VERSION) && _hd2Keys.have >> LEO_KEYS_LIGHT & 1;
	_hd2HasVib = Ask("kern.leokeyvib", &_hd2Vib, sizeof _hd2Vib, LEO_KEYVIB_VERSION) && _hd2Vib.have;
	(void)Ask("kern.leowinkey", &_hd2Windows, sizeof _hd2Windows, LEO_WINKEY_VERSION);
	_hd2HomeVoice = HomeVoiceThere();
	_hd2HasCheck = Ask("kern.leocheck", &_hd2Check, sizeof _hd2Check, LEO_CHECK_VERSION);
	hd2s_picture(&_hd2Test, &_hd2State, _hd2Supported);
}
- (void)hd2Fill:(NSMutableArray *)list { (void)list; }
- (int)hd2Risky:(int)key { return (int)hd2s_risky(Number(TestName(key)), (unsigned)key, &_hd2State, &_hd2Test, &_hd2Check); }

/* ---- rows ---- */
- (PSSpecifier *)hd2Group:(NSString *)text footer:(NSString *)footer {
	PSSpecifier *group = text ? [PSSpecifier groupSpecifierWithName:[self hd2Text:text]] : [PSSpecifier emptyGroupSpecifier];
	if (footer) [group setProperty:footer forKey:FOOTER];
	return group;
}
- (PSSpecifier *)hd2Row:(NSString *)text cell:(NSString *)cell kind:(int)kind key:(int)key enabled:(BOOL)enabled {
	BOOL list = [cell isEqualToString:@"PSLinkListCell"], change = (kind >= KindSwitch && kind < 20) || list || [cell isEqualToString:@"PSSwitchCell"];
	PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:text] target:self
	                                                     set:change ? @selector(hd2Set:specifier:) : NULL get:kind ? @selector(hd2Get:) : NULL
	                                                  detail:list ? [PSListItemsController class] : Nil
	                                                    cell:[PSTableCell cellTypeFromString:cell] edit:Nil];
	[row setProperty:[NSNumber numberWithInt:kind] forKey:KIND];
	[row setProperty:[NSNumber numberWithInt:key] forKey:KEY];
	if (!enabled) [row setProperty:[NSNumber numberWithBool:NO] forKey:ENABLED];
	return row;
}
- (PSSpecifier *)hd2Switch:(NSString *)text kind:(int)kind key:(int)key enabled:(BOOL)enabled {
	return [self hd2Row:text cell:@"PSSwitchCell" kind:kind key:key enabled:enabled];
}
- (PSSpecifier *)hd2List:(NSString *)text kind:(int)kind key:(int)key values:(NSArray *)values titles:(NSArray *)titles enabled:(BOOL)enabled {
	PSSpecifier *row = [self hd2Row:text cell:@"PSLinkListCell" kind:kind key:key enabled:enabled];
	[row setValues:values titles:titles];
	return row;
}
- (PSSpecifier *)hd2Button:(NSString *)text action:(SEL)action enabled:(BOOL)enabled {
	PSSpecifier *row = [self hd2Row:text cell:@"PSButtonCell" kind:0 key:0 enabled:enabled];
	[row setButtonAction:action];
	return row;
}

/* names, footers and grey rows in one text: only when it changes the rows are made again */
static NSString *Shape(NSArray *rows) {
	NSMutableString *s = [NSMutableString string];
	for (PSSpecifier *row in rows) [s appendFormat:@"%@|%@|%@\n", [row name], [row propertyForKey:ENABLED], [row propertyForKey:FOOTER]];
	return s;
}
- (NSArray *)hd2Build {
	NSMutableArray *list = [NSMutableArray array];
	[self hd2Fill:list];
	return list;
}
- (void)hd2Keep:(NSArray *)rows {
	[_hd2Before release];
	_hd2Before = _hd2Specifiers;
	_hd2Specifiers = [rows retain];
	[_hd2Shape release];
	_hd2Shape = [Shape(rows) copy];
}
- (id)specifiers {
	if (!_hd2Specifiers) {
		[self hd2Read];
		[self hd2Keep:[self hd2Build]];
	}
	if (!_hd2Publishing) { _hd2Publishing = YES; [super setSpecifiers:_hd2Specifiers]; _hd2Publishing = NO; }
	return _hd2Specifiers;
}

/* ---- values ---- */
- (id)hd2Now:(PSSpecifier *)row {
	int key = [[row propertyForKey:KEY] intValue];
	long long n;
	switch ([[row propertyForKey:KIND] intValue]) {
	case KindSwitch: return [NSNumber numberWithBool:Wanted(key)];
	case KindHomeVoice: return [NSNumber numberWithBool:HomeVoice()];
	case KindRisky: return [NSNumber numberWithInt:[self hd2Risky:key]];
	case KindTest: return [NSNumber numberWithInt:(int)hd2s_level(Number(TestName(key)), &_hd2Test, (unsigned)key)];
	case KindVibration: return [NSNumber numberWithBool:Number(@"KeyVib") > 0];
	case KindStrength: n = Number(@"KeyVibLevel"); return [NSNumber numberWithInt:n > 0 && n < LEO_KEYVIB_LEVELS ? (int)n : 2];
	}
	return nil;
}
- (id)hd2Get:(PSSpecifier *)row {
	id now = [self hd2Now:row];
	if (now) [row setProperty:now forKey:SHOWN];
	return now;
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	int key = [[row propertyForKey:KEY] intValue], n = [value intValue];
	switch ([[row propertyForKey:KIND] intValue]) {
	case KindSwitch:
		CFPreferencesSetAppValue((CFStringRef)SwitchName(key), n ? kCFBooleanTrue : kCFBooleanFalse, HD2S_DOMAIN);
		break;
	case KindRisky:
	case KindTest: (void)Change(TestName(key), (unsigned)n, &_hd2Test); break;
	case KindHomeVoice:
		CFPreferencesSetAppValue(CFSTR(VOICE_KEY), n ? kCFBooleanTrue : kCFBooleanFalse, HD2S_DOMAIN);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		(void)notify_post(VOICE_NOTIFY);
		break;
	case KindNumber: Put(KeyName(key), n); break;
	case KindVibration: Put(@"KeyVib", n ? [[self hd2Now:[self hd2Row:@"STRENGTH" cell:@"PSLinkListCell" kind:KindStrength key:0 enabled:YES]] intValue] : 0); break;
	case KindStrength:
		Put(@"KeyVibLevel", n);
		if (Number(@"KeyVib") > 0) Put(@"KeyVib", n);
		break;
	}
	CFPreferencesSetAppValue(CFSTR("GPU"), NULL, HD2S_DOMAIN);     /* of an older page */
	CFPreferencesSetAppValue(CFSTR("Speed"), NULL, HD2S_DOMAIN);
	CFPreferencesSetAppValue(CFSTR("Asked"), NULL, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	id now = [self hd2Now:row];
	if (now) [row setProperty:now forKey:SHOWN];
	[self hd2Soon];
}
/* let a switch finish sliding before the rows are made again */
- (void)hd2Soon {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Look:) object:nil];
	[self performSelector:@selector(hd2Look:) withObject:nil afterDelay:0.4];
}

/* ---- while the page is open ---- */
- (void)hd2Look:(NSTimer *)timer {
	(void)timer;
	if (!_hd2Specifiers) return;
	[self hd2Read];
	NSArray *rows = [self hd2Build];
	if (![Shape(rows) isEqualToString:_hd2Shape]) {
		[self hd2Keep:rows];
		[self reloadSpecifiers];
		return;
	}
	for (PSSpecifier *row in _hd2Specifiers) {
		id now = [self hd2Now:row], shown = [row propertyForKey:SHOWN];
		if (now && shown && ![now isEqual:shown]) [self reloadSpecifier:row];
	}
}
- (void)hd2Stop {
	[_hd2Timer invalidate];
	_hd2Timer = nil;                       /* the run loop owned it */
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Look:) object:nil];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self hd2Look:nil];
	if (!_hd2Timer)
		_hd2Timer = [NSTimer scheduledTimerWithTimeInterval:SECONDS target:self selector:@selector(hd2Look:) userInfo:nil repeats:YES];
}
- (void)viewWillDisappear:(BOOL)animated {
	[self hd2Stop];                        /* the timer retains self: never leave it running */
	[super viewWillDisappear:animated];
}
- (void)dealloc {
	[self hd2Stop];
	[_hd2Before release];
	[_hd2Specifiers release];
	[_hd2Shape release];
	[super dealloc];
}
@end

/* ================ Key Lights ================ */
@interface HD2KeysController : HD2Page
@end

@implementation HD2KeysController

- (int)hd2Value:(int)key {
	long long n = Number(KeyName(key));
	return n < 0 || n > 100000 ? (int)_hd2Keys.defaults[key] : (int)n;
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindNumber) return [super hd2Now:row];
	return [NSNumber numberWithInt:[self hd2Value:[[row propertyForKey:KEY] intValue]]];
}
- (PSSpecifier *)hd2Times:(NSString *)text key:(int)key of:(const int *)times count:(int)count enabled:(BOOL)enabled {
	NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
	for (int i = 0; i < count; ++i) {
		int t = times[i];
		[values addObject:[NSNumber numberWithInt:t]];
		if (key == LEO_KEYS_TIMEOUT) [titles addObject:t == LEO_KEYS_SCREEN ? [self hd2Text:@"ALWAYS"] : [NSString stringWithFormat:[self hd2Text:@"WHOLE_SECONDS"], t]];
		else [titles addObject:t ? [NSString stringWithFormat:[self hd2Text:@"PART_SECONDS"], t / 1000, t % 1000 / 100] : [self hd2Text:@"AT_ONCE"]];
	}
	return [self hd2List:text kind:KindNumber key:key values:values titles:titles enabled:enabled];
}
- (void)hd2Fill:(NSMutableArray *)list {
	static const int timeouts[] = { 5, 10, 15, 20, 30, 60, LEO_KEYS_SCREEN }, fades[] = { 0, 200, 300, 600, 1000, 2000 }, breaths[] = { 1500, 2000, 3000, 5000, 8000 };
	static NSString *const animations[] = { @"ANIM_NONE", @"ANIM_FADE", @"ANIM_BREATH", @"ANIM_BLINK", @"ANIM_FLASH" };
	if (!_hd2HasKeys) return;
	BOOL on = [self hd2Value:LEO_KEYS_LIGHT] != 0;
	int anim = [self hd2Value:LEO_KEYS_ANIM];
	unsigned have = _hd2Keys.have;
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Switch:@"KEYS" kind:KindNumber key:LEO_KEYS_LIGHT enabled:YES]];
	if (have >> LEO_KEYS_TIMEOUT & 1) [list addObject:[self hd2Times:@"TIMEOUT" key:LEO_KEYS_TIMEOUT of:timeouts count:7 enabled:on]];
	if (have >> LEO_KEYS_ANIM & 1) {
		NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
		for (int i = 0; i < LEO_ANIM_END; ++i) { [values addObject:[NSNumber numberWithInt:i]]; [titles addObject:[self hd2Text:animations[i]]]; }
		[list addObject:[self hd2Group:@"EFFECT" footer:nil]];
		[list addObject:[self hd2List:@"ANIMATION" kind:KindNumber key:LEO_KEYS_ANIM values:values titles:titles enabled:on]];
		if (anim == LEO_ANIM_FADE) {
			[list addObject:[self hd2Times:@"FADE_IN" key:LEO_KEYS_FADE_IN of:fades count:6 enabled:on]];
			[list addObject:[self hd2Times:@"FADE_OUT" key:LEO_KEYS_FADE_OUT of:fades count:6 enabled:on]];
		}
		if (anim == LEO_ANIM_BREATH) [list addObject:[self hd2Times:@"BREATH" key:LEO_KEYS_BREATH of:breaths count:5 enabled:on]];
		if (have >> LEO_KEYS_PREVIEW & 1) [list addObject:[self hd2Button:@"PREVIEW" action:@selector(hd2Preview:) enabled:on]];
	}
	if (have >> LEO_KEYS_MISSED & 1) {
		BOOL led = !(have & LEO_KEYS_LED_OFF);
		[list addObject:[self hd2Group:nil footer:[self hd2Text:led ? @"MISSED_NOTE" : @"MISSED_NEEDS"]]];
		[list addObject:[self hd2Switch:@"MISSED" kind:KindNumber key:LEO_KEYS_MISSED enabled:on && led]];
		if (anim != LEO_ANIM_BREATH && [self hd2Value:LEO_KEYS_MISSED]) [list addObject:[self hd2Times:@"BREATH" key:LEO_KEYS_BREATH of:breaths count:5 enabled:on && led]];
	}
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Button:@"DEFAULTS" action:@selector(hd2Defaults:) enabled:YES]];
}
- (void)hd2Preview:(PSSpecifier *)row {
	(void)row;
	long long n = Number(@"KeyPreview");
	Put(@"KeyPreview", (n < 0 ? 0 : n % 1000000) + 1);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (void)hd2Defaults:(PSSpecifier *)row {
	(void)row;
	for (int key = LEO_KEYS_LIGHT; key <= LEO_KEYS_MISSED; ++key) CFPreferencesSetAppValue((CFStringRef)KeyName(key), NULL, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[self hd2Soon];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"KEYS"]];
}
@end

/* ================ Compass calibration ================ */
enum { KindCalibration = 20 };
enum { CalCount = HD2S_SIDES, CalNow };
enum { CalIdle, CalRuns, CalSaves, CalGood, CalTurned, CalBad, CalLate, CalRefused, CalUndone };
#define CAL_SECONDS 300
#define CAL_LOG "/private/var/tmp/leo-compass.txt"

@interface HD2CompassController : HD2Page {
	struct hd2s_run _hd2Run;
	NSTimer *_hd2Fast;
	int _hd2Phase, _hd2Map;
	enum hd2s_say _hd2Say;
	unsigned _hd2Number;                   /* of the change that must be carried out */
	double _hd2Began, _hd2Asked;
}
@end

static double Clock(void) { return [[NSProcessInfo processInfo] systemUptime]; }
/* somebody who holds the screen down cannot see it: one vibration for each position */
static void Buzz(void) {
	static void (*play)(unsigned);
	if (!play) {
		void *lib = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_LAZY);
		if (lib) play = (void (*)(unsigned))dlsym(lib, "AudioServicesPlaySystemSound");
	}
	if (play) play(4095);
}

@implementation HD2CompassController

- (void)hd2Fill:(NSMutableArray *)list {
	static NSString *const sides[] = { @"SIDE_UP", @"SIDE_DOWN", @"SIDE_UPRIGHT", @"SIDE_HEAD", @"SIDE_LEFT", @"SIDE_RIGHT" };
	static NSString *const notes[] = { @"CAL_NOTE", @"CAL_RUNS", @"CAL_SAVES", @"CAL_GOOD", @"CAL_TURNED", @"CAL_BAD", @"CAL_LATE", @"CAL_REFUSED", @"CAL_UNDONE" };
	BOOL runs = _hd2Phase == CalRuns, crashed = _hd2Phase == CalIdle && (_hd2Test.stopped >> LEO_T_BIAS & 1);
	NSString *note = [self hd2Text:notes[_hd2Phase]];
	if (crashed) note = [NSString stringWithFormat:@"%@\n%@", [self hd2Text:@"CAL_CRASHED"], note];
	[list addObject:[self hd2Group:nil footer:note]];
	[list addObject:[self hd2Button:runs ? @"CAL_STOP" : @"CAL_START" action:@selector(hd2StartStop:) enabled:_hd2Phase != CalSaves && [self hd2Tests:LEO_T_BIAS]]];
	if (runs) {
		[list addObject:[self hd2Row:@"CAL_NOW" cell:@"PSTitleValueCell" kind:KindCalibration key:CalNow enabled:YES]];
		[list addObject:[self hd2Row:@"CAL_COUNT" cell:@"PSTitleValueCell" kind:KindCalibration key:CalCount enabled:YES]];
		[list addObject:[self hd2Group:@"CAL_SIDES" footer:nil]];
		for (int i = 0; i < HD2S_SIDES; ++i) [list addObject:[self hd2Row:sides[i] cell:@"PSTitleValueCell" kind:KindCalibration key:i enabled:YES]];
		return;
	}
	if (Number(@"CalBefore") > 0) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CAL_UNDO_NOTE"]]];
		[list addObject:[self hd2Button:@"CAL_UNDO" action:@selector(hd2Undo:) enabled:_hd2Phase != CalSaves]];
	}
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindCalibration) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue];
	if (key == CalCount) return [NSString stringWithFormat:@"%d / %d", _hd2Run.count, _hd2Run.count > HD2S_WANTED ? _hd2Run.count : HD2S_WANTED];
	if (key == CalNow) {
		static NSString *const says[] = { @"SAY_NO_VALUES", @"SAY_NEAR_METAL", @"SAY_MOVES", @"SAY_STAY", @"SAY_NEXT" };
		return [self hd2Text:says[_hd2Say]];
	}
	if (_hd2Run.sides >> key & 1) return @"\u2713";
	return hd2s_side(&_hd2Run) == key ? [self hd2Text:@"SIDE_NEXT"] : @"\u2013";
}

- (void)hd2Phase:(int)phase {
	if (_hd2Phase == CalRuns && phase != CalRuns) {
		[_hd2Fast invalidate];
		_hd2Fast = nil;
		(void)Change(@"Measure", 0, &_hd2Test);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[[UIApplication sharedApplication] setIdleTimerDisabled:NO];
	}
	_hd2Phase = phase;
}
- (void)hd2StartStop:(PSSpecifier *)row {
	(void)row;
	if (_hd2Phase == CalRuns) [self hd2Phase:CalIdle];
	else if (_hd2Phase != CalSaves) {
		memset(&_hd2Run, 0, sizeof _hd2Run);
		_hd2Say = HD2S_MOVES;
		_hd2Phase = CalRuns;
		_hd2Began = _hd2Asked = Clock();
		_hd2Run.last = (long long)(_hd2Began * 1000) + 3000;   /* the chips need a moment to wake up */
		(void)Change(@"Measure", 1, &_hd2Test);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[[UIApplication sharedApplication] setIdleTimerDisabled:YES];
		_hd2Fast = [NSTimer scheduledTimerWithTimeInterval:0.1 target:self selector:@selector(hd2Measure:) userInfo:nil repeats:YES];
	}
	[self hd2Look:nil];
}

/* the positions of the last run and what came out, for somebody who wants to look into it */
- (void)hd2Write:(const struct hd2s_result *)r {
	FILE *f = fopen(CAL_LOG, "w");
	if (!f) return;
	fprintf(f, "map in use %u, count %d, sides %02x\n", _hd2Test.map, _hd2Run.count, (unsigned)_hd2Run.sides);
	for (int i = 0; i < _hd2Run.count; ++i) {
		const struct hd2s_hold *h = &_hd2Run.hold[i];
		fprintf(f, "gravity %.4f %.4f %.4f raw %.2f %.2f %.2f dac %d,%d,%d\n", h->g[0], h->g[1], h->g[2], h->r[0], h->r[1], h->r[2], h->dac[0], h->dac[1], h->dac[2]);
	}
	fprintf(f, "%s map=%d misfit=%.2f second=%.2f field=%.1f even=%.3f used=%d positions=%d bias=%d,%d,%d@%d,%d,%d\n", r->clear ? "CLEAR" : "NOT CLEAR", r->map, r->misfit,
	        r->second, r->strength, r->even, r->used, r->positions, r->bias[0], r->bias[1], r->bias[2], r->dac[0], r->dac[1], r->dac[2]);
	(void)fclose(f);
}
- (void)hd2Save:(const struct hd2s_result *)r {
	short bias[3], dac[3];
	for (int i = 0; i < 3; ++i) { bias[i] = (short)r->bias[i]; dac[i] = (short)r->dac[i]; }
	_hd2Map = hd2s_new_map(r->map, (int)_hd2Test.map);
	[self hd2Phase:CalSaves];
	if (!leo_test_bias_good(bias, dac)) { [self hd2Phase:CalBad]; return; }
	/* what counts now, for "Use Values Before" */
	Put(@"CalLevel", hd2s_level(Number(TestName(LEO_T_BIAS)), &_hd2Test, LEO_T_BIAS));
	Put(@"CalBias", Number(@"BiasValue"));
	Put(@"CalMap", Number(@"CompassMap"));
	Put(@"CalBefore", 1);
	Put(@"BiasValue", leo_test_pack(bias, dac));
	if (_hd2Map) Put(@"CompassMap", _hd2Map);
	_hd2Number = Change(TestName(LEO_T_BIAS), 1, &_hd2Test);
	_hd2Asked = Clock();
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (void)hd2Undo:(PSSpecifier *)row {
	(void)row;
	if (_hd2Phase == CalSaves || Number(@"CalBefore") <= 0) return;
	long long bias = Number(@"CalBias"), map = Number(@"CalMap");
	int level = Number(@"CalLevel") > 0 && bias >= 0;
	CFPreferencesSetAppValue(CFSTR("CompassMap"), map > 0 ? (CFPropertyListRef)[NSNumber numberWithLongLong:map] : NULL, HD2S_DOMAIN);
	if (bias >= 0) Put(@"BiasValue", bias);
	else CFPreferencesSetAppValue(CFSTR("BiasValue"), NULL, HD2S_DOMAIN);
	(void)Change(TestName(LEO_T_BIAS), (unsigned)level, &_hd2Test);
	CFPreferencesSetAppValue(CFSTR("CalBefore"), NULL, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[self hd2Phase:CalUndone];
	[self hd2Look:nil];
}

/* ten times a second while it runs */
- (void)hd2Measure:(NSTimer *)timer {
	(void)timer;
	if (_hd2Phase != CalRuns) return;
	double now = Clock();
	int fresh = 0, before = _hd2Say;
	_hd2HasTest = Ask("kern.leotest", &_hd2Test, sizeof _hd2Test, LEO_TEST_VERSION);
	if (!_hd2HasTest) { [self hd2Phase:CalRefused]; [self hd2Look:nil]; return; }
	_hd2Say = hd2s_feed(&_hd2Run, &_hd2Test, (long long)(now * 1000), &fresh);
	if (_hd2Test.left < 20 && now - _hd2Asked > 5) {               /* the kernel stops by itself after two minutes: again */
		_hd2Asked = now;
		(void)Change(@"Measure", 1, &_hd2Test);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
	}
	if (fresh) {
		Buzz();
		if (hd2s_ready(&_hd2Run)) {
			struct hd2s_result r;
			hd2s_solve(_hd2Run.hold, _hd2Run.count, &r);
			if (r.clear || _hd2Run.count >= 2 * HD2S_WANTED) {
				[self hd2Write:&r];
				if (r.clear) [self hd2Save:&r];
				else [self hd2Phase:CalBad];
			}
		}
	}
	if (_hd2Phase == CalRuns && now - _hd2Began > CAL_SECONDS) [self hd2Phase:CalLate];
	if (fresh || before != (int)_hd2Say || _hd2Phase != CalRuns) [self hd2Look:nil];
}
- (void)hd2Look:(NSTimer *)timer {
	if (_hd2Phase == CalSaves) {                                   /* did the daemon and the kernel take it? */
		[self hd2Read];
		BOOL there = _hd2HasTest && _hd2Test.seen >= _hd2Number && leo_test_level(_hd2Test.level, LEO_T_BIAS) == 1 && (!_hd2Map || _hd2Test.map == (unsigned)_hd2Map);
		if (there) [self hd2Phase:_hd2Map ? CalTurned : CalGood];
		else if (Clock() - _hd2Asked > 8) [self hd2Phase:CalRefused];
	}
	[super hd2Look:timer];
}
- (void)hd2Stop {
	if (_hd2Phase == CalRuns) [self hd2Phase:CalIdle];
	[super hd2Stop];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CALIBRATE"]];
}
@end

/* ================ Windows Key ================ */
extern NSString *const PSLazyIconLoading, *const PSLazyIconAppID;      /* Preferences itself loads the icons, only of rows that are seen */
@interface PSListItemsController (HD2Used)
- (id)itemsFromParent;
@end
@interface PSSpecifier (HD2Values)
- (NSArray *)values;
@end

/* the list of apps: Apple's list with a check mark, each row with the icon of its app */
@interface HD2AppsController : PSListItemsController
@end
@implementation HD2AppsController
- (id)itemsFromParent {
	NSArray *rows = [super itemsFromParent];
	for (PSSpecifier *row in rows) {
		NSString *app = [[row values] lastObject];              /* the group has none */
		if (![app isKindOfClass:[NSString class]] || ![app length]) continue;
		[row setProperty:[NSNumber numberWithBool:YES] forKey:PSLazyIconLoading];
		[row setProperty:app forKey:PSLazyIconAppID];
	}
	return rows;
}
@end

enum { KindWindows = 11 };
enum { WinShort, WinLong, WinShortApp, WinLongApp };
static NSString *const windowsNames[] = { @"WinShort", @"WinLong", @"WinShortApp", @"WinLongApp" };

static NSInteger ByName(id a, id b, void *info) {
	(void)info;
	return [[a objectAtIndex:0] localizedCaseInsensitiveCompare:[b objectAtIndex:0]];
}
/* (name, identifier) of every app that has an icon on the home screen */
static NSArray *InstalledApps(void) {
	NSMutableArray *list = [NSMutableArray array];
	void *lib = dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/SpringBoardServices", RTLD_LAZY);
	CFArrayRef (*all)(int, int) = lib ? (CFArrayRef (*)(int, int))dlsym(lib, "SBSCopyApplicationDisplayIdentifiers") : NULL;
	CFStringRef (*name)(CFStringRef) = lib ? (CFStringRef (*)(CFStringRef))dlsym(lib, "SBSCopyLocalizedApplicationNameForDisplayIdentifier") : NULL;
	CFStringRef (*path)(CFStringRef) = lib ? (CFStringRef (*)(CFStringRef))dlsym(lib, "SBSCopyBundlePathForDisplayIdentifier") : NULL;
	if (!all || !name || !path) return list;
	NSArray *apps = [(NSArray *)all(0, 0) autorelease];
	for (NSString *app in apps) {
		NSString *title = [(NSString *)name((CFStringRef)app) autorelease], *where = [(NSString *)path((CFStringRef)app) autorelease];
		if (![title length] || ![where length] || [app length] > 100 || [app isEqualToString:@"com.apple.webapp"]) continue;
		NSArray *tags = [[NSDictionary dictionaryWithContentsOfFile:[where stringByAppendingPathComponent:@"Info.plist"]] objectForKey:@"SBAppTags"];
		if ([tags isKindOfClass:[NSArray class]] && ([tags containsObject:@"hidden"] || [tags containsObject:@"nike-ipod"])) continue;
		[list addObject:[NSArray arrayWithObjects:title, app, nil]];
	}
	[list sortUsingFunction:ByName context:NULL];
	return list;
}

@interface HD2WindowsController : HD2Page {
	NSMutableArray *_hd2AppIds, *_hd2AppTitles;
}
@end

@implementation HD2WindowsController

- (int)hd2Action:(int)key {
	long long n = Number(windowsNames[key]);
	return n > WIN_NONE && n < (_hd2HomeVoice ? WIN_END : WIN_VOICE_CONTROL) ? (int)n : WIN_NONE;
}
/* the apps are asked for once, when somebody first chooses "App" on this page */
- (void)hd2Apps {
	if (_hd2AppIds) return;
	_hd2AppIds = [[NSMutableArray arrayWithObject:@""] retain];
	_hd2AppTitles = [[NSMutableArray arrayWithObject:[self hd2Text:@"WIN_NO_APP"]] retain];
	for (NSArray *app in InstalledApps()) {
		[_hd2AppTitles addObject:[app objectAtIndex:0]];
		[_hd2AppIds addObject:[app objectAtIndex:1]];
	}
}
- (id)hd2Now:(PSSpecifier *)row {
	int key = [[row propertyForKey:KEY] intValue];
	if ([[row propertyForKey:KIND] intValue] != KindWindows) return [super hd2Now:row];
	if (key < WinShortApp) return [NSNumber numberWithInt:[self hd2Action:key]];
	NSString *app = [(NSString *)CFPreferencesCopyAppValue((CFStringRef)windowsNames[key], HD2S_DOMAIN) autorelease];
	return [app isKindOfClass:[NSString class]] && [_hd2AppIds containsObject:app] ? app : @"";       /* it may have been deleted */
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindWindows) { [super hd2Set:value specifier:row]; return; }
	CFPreferencesSetAppValue((CFStringRef)windowsNames[[[row propertyForKey:KEY] intValue]], (CFPropertyListRef)value, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[row setProperty:[self hd2Now:row] forKey:SHOWN];
	[self hd2Soon];
}
- (void)hd2Fill:(NSMutableArray *)list {
	NSMutableArray *values = [NSMutableArray array];
	NSArray *titles = [NSArray arrayWithObjects:[self hd2Text:@"WIN_NOTHING"], [self hd2Text:@"WIN_SHOT"], [self hd2Text:@"WIN_TORCH"], [self hd2Text:@"WIN_SILENT"],
	                   [self hd2Text:@"WIN_LOCKS"], [self hd2Text:@"WIN_VOICE"], [self hd2Text:@"WIN_PHOTO"], [self hd2Text:@"WIN_OPENS"],
	                   _hd2HomeVoice ? [self hd2Text:@"HOME_VOICE"] : nil, nil];
	for (int i = WIN_NONE; i < (_hd2HomeVoice ? WIN_END : WIN_VOICE_CONTROL); ++i) [values addObject:[NSNumber numberWithInt:i]];
	int press = [self hd2Action:WinShort], hold = [self hd2Action:WinLong];
	NSString *note = [self hd2Text:_hd2HomeVoice ? @"WIN_NOTE_VOICE" : @"WIN_NOTE"];
	if (hold) note = [NSString stringWithFormat:@"%@\n%@", note, [self hd2Text:@"WIN_HOLD_NOTE"]];
	if (press == WIN_CAMERA || hold == WIN_CAMERA) note = [NSString stringWithFormat:@"%@\n%@", note, [self hd2Text:@"WIN_PHOTO_NOTE"]];
	for (int key = WinShort; key <= WinLong; ++key) {
		[list addObject:[self hd2Group:key == WinShort ? @"WIN_PRESS" : @"WIN_HOLD" footer:key == WinLong ? note : nil]];
		[list addObject:[self hd2List:@"WIN_ACTION" kind:KindWindows key:key values:values titles:titles enabled:YES]];
		if ([self hd2Action:key] != WIN_APP) continue;
		[self hd2Apps];
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"WIN_APP_ROW"] target:self set:@selector(hd2Set:specifier:) get:@selector(hd2Get:)
		                                                  detail:[HD2AppsController class] cell:[PSTableCell cellTypeFromString:@"PSLinkListCell"] edit:Nil];
		[row setProperty:[NSNumber numberWithInt:KindWindows] forKey:KIND];
		[row setProperty:[NSNumber numberWithInt:key + WinShortApp] forKey:KEY];
		[row setValues:_hd2AppIds titles:_hd2AppTitles];
		[list addObject:row];
	}
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"WINDOWS_KEY"]];
}
- (void)dealloc {
	[_hd2AppIds release];
	[_hd2AppTitles release];
	[super dealloc];
}
@end

#include "HD2CellPage.inc"
#include "HD2FmPage.inc"
#include "HD2CameraPage.inc"
/* ================ HTC HD2 ================ */
@interface HD2SettingsController : HD2Page {
	BOOL _hd2HasVoltage, _hd2HasCurrent, _hd2Sample;
	int _hd2Voltage, _hd2Current;
	struct hd2s_memory _hd2Memory;         /* total 0 = not known */
	struct leo_ram_state _hd2Ram;
	BOOL _hd2HasRam;
	struct leo_gps_state _hd2Gps;
	BOOL _hd2HasGps, _hd2HasStorage;
	struct hd2s_storage _hd2Storage;
	struct leo_smi_state _hd2Smi;
	BOOL _hd2HasSmi, _hd2SmiRuns, _hd2SmiAsked;      /* runs: the kernel is just doing it, on another thread */
}
@end

enum { KindGpsShown = 22, KindWifiLocation = 71, KindStorage = 24, KindFlicker = 72 };      /* the switch that gps/assist/src/leo_wifiloc.c reads */
enum { GpsReceiver, GpsListed, GpsHeard, GpsUsed, GpsBest };

enum { KindMemory = 21 };
enum { MemoryTotal, MemoryUsed, MemoryFree };
static void ReadMemory(struct hd2s_memory *out) {
	static mach_port_t host;               /* each mach_host_self() is one reference more */
	unsigned long long bytes = 0;
	unsigned page = 0;
	size_t n = sizeof bytes, k = sizeof page;
	vm_statistics_data_t vm;
	mach_msg_type_number_t count = HOST_VM_INFO_COUNT;
	memset(out, 0, sizeof *out);
	if (!host) host = mach_host_self();
	if (sysctlbyname("hw.memsize", &bytes, &n, NULL, 0) || n != sizeof bytes || sysctlbyname("hw.pagesize", &page, &k, NULL, 0) || k != sizeof page) return;
	if (host_statistics(host, HOST_VM_INFO, (host_info_t)&vm, &count) == KERN_SUCCESS) (void)hd2s_memory(bytes, vm.free_count, page, out);
}

#include "HD2CheckPages.inc"

@implementation HD2SettingsController

- (void)hd2Read {
	[super hd2Read];
	ReadMemory(&_hd2Memory);
	_hd2HasRam = Ask("kern.leoram", &_hd2Ram, sizeof _hd2Ram, LEO_RAM_VERSION) && _hd2Ram.have && _hd2Ram.large > _hd2Ram.small;
	_hd2HasGps = Ask("kern.leogps", &_hd2Gps, sizeof _hd2Gps, LEO_GPS_VERSION) && (_hd2Gps.have & LEO_GPS_RECEIVER) && _hd2Gps.served;
	if (!_hd2SmiRuns) _hd2HasSmi = Ask("kern.leosmi", &_hd2Smi, sizeof _hd2Smi, LEO_SMI_VERSION) && _hd2Smi.have;
	struct statfs root;
	_hd2HasStorage = !statfs("/", &root);
	if (_hd2HasStorage) hd2s_storage(root.f_flags, root.f_bsize, root.f_bavail, &_hd2Storage);
	_hd2HasVoltage = _hd2HasCurrent = NO;
	CFMutableDictionaryRef match = IOServiceMatching("IOS6LeoBatteryTelemetry");
	unsigned int service = match ? IOServiceGetMatchingService(0, match) : 0;        /* takes over match */
	if (!service) return;
	CFTypeRef mv = IORegistryEntryCreateCFProperty(service, CFSTR("VoltageMillivolts"), NULL, 0);
	CFTypeRef ma = IORegistryEntryCreateCFProperty(service, CFSTR("CurrentMilliamps"), NULL, 0);
	IOObjectRelease(service);
	if (mv && CFGetTypeID(mv) == CFNumberGetTypeID()) _hd2HasVoltage = CFNumberGetValue(mv, kCFNumberSInt32Type, &_hd2Voltage);
	if (ma && CFGetTypeID(ma) == CFNumberGetTypeID()) {
		long long wide = 0;                                                       /* a signed number in 64 bits */
		_hd2HasCurrent = CFNumberGetValue(ma, kCFNumberSInt64Type, &wide);
		_hd2Current = (int)wide;
	}
	if (mv) CFRelease(mv);
	if (ma) CFRelease(ma);
}

- (id)hd2Now:(PSSpecifier *)row {
	NSString *none = @"\u2013";
	switch ([[row propertyForKey:KIND] intValue]) {
	case KindRenderer: return [self hd2Text:[NSString stringWithUTF8String:hd2s_renderer(&_hd2State, _hd2Supported)]];
	case KindVoltage: return _hd2HasVoltage ? [NSString stringWithFormat:@"%d.%02d V", _hd2Voltage / 1000, _hd2Voltage % 1000 / 10] : none;
	case KindCurrent: return _hd2HasCurrent ? [NSString stringWithFormat:@"%d mA", _hd2Current] : none;
	case KindNumber: return [NSNumber numberWithBool:Number(@"WiFiAlways") > 0];       /* the only one on this page */
	case KindRam: return [NSNumber numberWithInt:Number(@"RamLarge") > 0];
	case KindStorage:
		if (!_hd2HasStorage) return none;
		return _hd2Storage.on ? [NSString stringWithFormat:[self hd2Text:@"STORE_ON"], _hd2Storage.free_mb] : [self hd2Text:@"OFF"];
	case KindFlicker: return [NSNumber numberWithBool:_hd2SmiRuns ? _hd2SmiAsked : _hd2Smi.wanted != 0];
	case KindWifiLocation: return [NSNumber numberWithBool:Number(@"WifiLocation") == 1];
	case KindGps: return [NSNumber numberWithBool:hd2s_gps_on(Number(@"Gps"), &_hd2Gps)];
	case KindGpsShown: {
		static NSString *const states[LEO_GPS_STATES] = { @"GPS_IS_OFF", @"GPS_STARTS", @"GPS_SEARCHES", @"GPS_FOUND", @"GPS_RESTS", @"GPS_FAILS" };
		int state = hd2s_gps_shown(Number(@"Gps"), &_hd2Gps);
		BOOL runs = state == LEO_GPS_SEARCHING || state == LEO_GPS_FIX;
		switch ([[row propertyForKey:KEY] intValue]) {
		case GpsListed: return runs ? [NSString stringWithFormat:@"%u", _hd2Gps.listed] : none;
		case GpsHeard: return runs ? [NSString stringWithFormat:@"%u", _hd2Gps.heard] : none;
		case GpsUsed: return runs ? [NSString stringWithFormat:@"%u", state == LEO_GPS_FIX ? _hd2Gps.used : 0] : none;
		case GpsBest: return runs && _hd2Gps.best ? [NSString stringWithFormat:@"%u dB", _hd2Gps.best] : none;
		}
		if (state == LEO_GPS_SEARCHING && !_hd2Gps.heard && _hd2Gps.seconds >= 60) return [self hd2Text:@"GPS_NO_SKY"];
		return state == LEO_GPS_FAILED ? [NSString stringWithFormat:[self hd2Text:states[state]], _hd2Gps.error] : [self hd2Text:states[state]];
	}
	case KindMemory: {
		int key = [[row propertyForKey:KEY] intValue];
		return _hd2Memory.total ? [NSString stringWithFormat:@"%d MB", key == MemoryTotal ? _hd2Memory.total : key == MemoryUsed ? _hd2Memory.used : _hd2Memory.free] : none;
	}
	case KindKernel: {
		char version[256], text[32];
		size_t n = sizeof version - 1;
		if (sysctlbyname("kern.version", version, &n, NULL, 0) || n >= sizeof version) return none;
		version[n] = 0;
		return hd2s_kernel(version, text, sizeof text) ? [NSString stringWithUTF8String:text] : none;
	}
	}
	return [super hd2Now:row];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	int kind = [[row propertyForKey:KIND] intValue];
	if (kind == KindNumber || kind == KindRam) {
		Put(kind == KindRam ? @"RamLarge" : @"WiFiAlways", [value boolValue]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		return;
	}
	if (kind == KindFlicker) {
		if (_hd2SmiRuns || !_hd2HasSmi) return;
		_hd2SmiRuns = YES;
		_hd2SmiAsked = [value boolValue];
#if HD2S_KEEP_FLICKER
		Put(@"NoFlicker", _hd2SmiAsked);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
#endif
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		[self performSelectorInBackground:@selector(hd2Flicker:) withObject:[NSNumber numberWithBool:_hd2SmiAsked]];
		[self hd2Soon];
		return;
	}
	if (kind == KindWifiLocation) {
		Put(@"WifiLocation", [value boolValue]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		return;
	}
	if (kind == KindGps) {
		Put(@"Gps", hd2s_gps_next(Number(@"Gps"), &_hd2Gps, [value boolValue]));
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		[self hd2Soon];
		return;
	}
	[super hd2Set:value specifier:row];
	if ((kind == KindVibration && [value boolValue]) || (kind == KindStrength && Number(@"KeyVib") > 0)) _hd2Sample = YES;
}
/* the first time the kernel tests the memory: not on the main thread */
- (void)hd2Flicker:(NSNumber *)on {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	struct leo_smi_set s = { LEO_SMI_VERSION, [on boolValue] };
	(void)sysctlbyname("kern.leosmi", NULL, NULL, &s, sizeof s);
	[self performSelectorOnMainThread:@selector(hd2FlickerDone) withObject:nil waitUntilDone:NO];
	[pool release];
}
- (void)hd2FlickerDone {
	_hd2SmiRuns = NO;
	[self hd2Look:nil];                    /* what the kernel says now, not what was asked */
}
- (NSString *)hd2FlickerNote {
	NSString *note = [self hd2Text:HD2S_KEEP_FLICKER ? @"FLICKER_NOTE_KEPT" : @"FLICKER_NOTE"], *more = nil;
	switch (_hd2SmiRuns ? FLICKER_S_NONE : hd2s_flicker_says(&_hd2Smi)) {
	case FLICKER_S_NEEDS_PICTURE: more = @"FLICKER_NEEDS"; break;
	case FLICKER_S_IN_USE: more = @"FLICKER_IN_USE"; break;
	case FLICKER_S_NOT_NOW: more = @"FLICKER_NOT_NOW"; break;
	case FLICKER_S_FAILED: more = @"FLICKER_FAILED"; break;
	}
	return more ? [NSString stringWithFormat:@"%@\n%@", note, [self hd2Text:more]] : note;
}
/* one vibration to feel the choice, as soon as the kernel has it */
- (void)hd2Look:(NSTimer *)timer {
	[super hd2Look:timer];
	long long n = Number(@"KeyVib");
	if (!_hd2Sample || !_hd2HasVib || (unsigned)n != _hd2Vib.level) return;
	_hd2Sample = NO;
	struct leo_keyvib_set tap = { LEO_KEYVIB_VERSION, LEO_KEYVIB_TAP, 0 };
	if (n > 0 && _hd2Vib.ready) (void)sysctlbyname("kern.leokeyvib", NULL, NULL, &tap, sizeof tap);
}

- (NSString *)hd2TestText:(int)key {
	switch (key) {
	case LEO_T_STANDBY: return @"STANDBY";
	case LEO_T_FAST: return @"SCREEN_OFF";
	case LEO_T_USB: return @"USB_PHOTOS";
	case LEO_T_PICTURE: return @"SMOOTHER";
	case LEO_T_BIAS: return @"COMPASS";
	case LEO_R_GPU: return @"GPU";
	case LEO_R_SPEED: return @"SPEED";
	case LEO_R_TOUCH: return @"FAST_TOUCH";
	}
	return nil;
}
/* what is off in this start although it was on before, and why; nil = nothing. It goes away when the user has decided about each */
- (NSString *)hd2Why {
	const char *why = _hd2HasCheck ? hd2s_why(_hd2Check.note) : NULL;
	if (!why) return nil;
	NSMutableArray *names = [NSMutableArray array];
	for (int key = LEO_R_END - 1; key; --key)
		if ((leo_note_lost(_hd2Check.note) >> key & 1) && [self hd2TestText:key]) [names addObject:[self hd2Text:[self hd2TestText:key]]];
	NSString *text = [self hd2Text:[NSString stringWithUTF8String:why]];
	if (leo_note_why(_hd2Check.note) == LEO_WHY_NO_RECORD) return text;
	return [names count] ? [NSString stringWithFormat:text, [names componentsJoinedByString:@", "]] : nil;
}
- (void)viewDidAppear:(BOOL)animated {
	[super viewDidAppear:animated];
	NSString *why = [self hd2Why];
	if (!why || !hd2s_news(_hd2Check.note, Number(@"NoticeShown"))) return;
	Put(@"NoticeShown", leo_note_number(_hd2Check.note));
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"WHY_TITLE"] message:why delegate:nil cancelButtonTitle:[self hd2Text:@"WHY_OK"] otherButtonTitles:nil];
	[alert show];
	[alert release];
}

- (void)hd2Fill:(NSMutableArray *)list {
	NSString *why = [self hd2Why], *note = [self hd2Text:[NSString stringWithUTF8String:hd2s_graphics_note(&_hd2State, _hd2Supported, 1)]];
	if (why) [list addObject:[self hd2Group:nil footer:why]];
	if ([self hd2Has:LEO_HD2_VIB] || [self hd2Has:LEO_HD2_BACK] || [self hd2Has:LEO_HD2_LED] || _hd2HasKeys || _hd2HasVib) {
		[list addObject:[self hd2Group:@"PHONE" footer:[self hd2Has:LEO_HD2_BACK] ? [self hd2Text:@"PHONE_NOTE"] : nil]];
		if ([self hd2Has:LEO_HD2_VIB]) [list addObject:[self hd2Switch:@"VIBRATION" kind:KindSwitch key:LEO_HD2_VIB enabled:YES]];
		if (_hd2HasVib) {
			BOOL ready = ![self hd2Has:LEO_HD2_VIB] || Wanted(LEO_HD2_VIB);
			[list addObject:[self hd2Switch:@"KEY_VIBRATION" kind:KindVibration key:0 enabled:ready]];
			if (Number(@"KeyVib") > 0)
				[list addObject:[self hd2List:@"STRENGTH" kind:KindStrength key:0
				                       values:[NSArray arrayWithObjects:[NSNumber numberWithInt:1], [NSNumber numberWithInt:2], [NSNumber numberWithInt:3], nil]
				                       titles:[NSArray arrayWithObjects:[self hd2Text:@"LIGHTLY"], [self hd2Text:@"MIDDLE"], [self hd2Text:@"STRONG"], nil] enabled:ready]];
		}
		if ([self hd2Has:LEO_HD2_BACK]) [list addObject:[self hd2Switch:@"BACK_KEY" kind:KindSwitch key:LEO_HD2_BACK enabled:YES]];
		if (_hd2Windows.ready)
			[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"WINDOWS_KEY"] target:self set:NULL get:NULL detail:[HD2WindowsController class]
			                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
		if ([self hd2Has:LEO_HD2_LED]) [list addObject:[self hd2Switch:@"LIGHT" kind:KindSwitch key:LEO_HD2_LED enabled:YES]];
		if (_hd2HasKeys)
			[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"KEYS"] target:self set:NULL get:NULL detail:[HD2KeysController class]
			                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	if (_hd2HomeVoice) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HOME_VOICE_NOTE"]]];
		[list addObject:[self hd2Switch:@"HOME_VOICE" kind:KindHomeVoice key:0 enabled:YES]];
	}
	if ([self hd2Tests:LEO_T_WIFI_ALWAYS]) {
		[list addObject:[self hd2Group:@"WIFI" footer:[self hd2Text:@"WIFI_NOTE"]]];
		[list addObject:[self hd2Switch:@"WIFI_ALWAYS" kind:KindNumber key:0 enabled:YES]];
	}
	struct leo_cell_state mobile;
	if (AskCell(&mobile)) {
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CELL_TITLE"] target:self set:NULL get:NULL detail:[HD2CellController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	if (_hd2HasGps) {
		[list addObject:[self hd2Group:@"GPS" footer:[self hd2Text:_hd2Gps.have & LEO_GPS_FOR_IOS ? @"GPS_NOTE_APPS" : @"GPS_NOTE_TEST"]]];
		[list addObject:[self hd2Switch:@"GPS_SWITCH" kind:KindGps key:0 enabled:YES]];
		[list addObject:[self hd2Row:@"GPS_RECEIVER" cell:@"PSTitleValueCell" kind:KindGpsShown key:GpsReceiver enabled:YES]];
		if (hd2s_gps_shown(Number(@"Gps"), &_hd2Gps) != LEO_GPS_OFF) {
			[list addObject:[self hd2Row:@"GPS_LISTED" cell:@"PSTitleValueCell" kind:KindGpsShown key:GpsListed enabled:YES]];
			[list addObject:[self hd2Row:@"GPS_HEARD" cell:@"PSTitleValueCell" kind:KindGpsShown key:GpsHeard enabled:YES]];
			[list addObject:[self hd2Row:@"GPS_USED" cell:@"PSTitleValueCell" kind:KindGpsShown key:GpsUsed enabled:YES]];
			[list addObject:[self hd2Row:@"GPS_BEST" cell:@"PSTitleValueCell" kind:KindGpsShown key:GpsBest enabled:YES]];
		}
	}
	if (!access("/usr/lib/leo-wifiloc.dylib", 0)) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"WIFILOC_NOTE"]]];
		[list addObject:[self hd2Switch:@"WIFILOC" kind:KindWifiLocation key:0 enabled:YES]];
	}
	BOOL turns = _hd2HasTest && (_hd2Test.can >> LEO_T_MAP & 1) && hd2s_turn(_hd2Test.map);
	if (turns || [self hd2Tests:LEO_T_BIAS]) [list addObject:[self hd2Group:@"COMPASS" footer:turns ? [self hd2Text:@"TURN_NOTE"] : nil]];
	if ([self hd2Tests:LEO_T_BIAS])
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CALIBRATE"] target:self set:NULL get:NULL detail:[HD2CompassController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	if (turns) {
		[list addObject:[self hd2Button:@"TURN" action:@selector(hd2Turn:) enabled:YES]];
	}
	BOOL touch = _hd2HasCheck && (_hd2Check.have >> LEO_CH_TOUCH & 1);
	{
		[list addObject:[self hd2Group:@"TESTS" footer:[NSString stringWithFormat:@"%@\n%@", [self hd2Text:@"TEST_NOTE"], note]]];
		[list addObject:[self hd2Switch:@"GPU" kind:KindRisky key:LEO_R_GPU enabled:[self hd2Has:LEO_HD2_GPU]]];
		[list addObject:[self hd2Switch:@"SPEED" kind:KindRisky key:LEO_R_SPEED enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU]]];
		if ([self hd2Tests:LEO_T_PICTURE]) [list addObject:[self hd2Switch:@"SMOOTHER" kind:KindTest key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS]];
		if (touch) [list addObject:[self hd2Switch:@"FAST_TOUCH" kind:KindRisky key:LEO_R_TOUCH enabled:YES]];
		if ([self hd2Tests:LEO_T_STANDBY])
			[list addObject:[self hd2List:@"STANDBY" kind:KindTest key:LEO_T_STANDBY
			                       values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], [NSNumber numberWithInt:3], nil]
			                       titles:[NSArray arrayWithObjects:[self hd2Text:@"OFF"], [self hd2Text:@"LOW"], [self hd2Text:@"MEDIUM"], [self hd2Text:@"HIGH"], nil] enabled:YES]];
		if ([self hd2Tests:LEO_T_FAST]) [list addObject:[self hd2Switch:@"SCREEN_OFF" kind:KindTest key:LEO_T_FAST enabled:YES]];
	}
	if (_hd2HasSmi) {
		[list addObject:[self hd2Group:nil footer:[self hd2FlickerNote]]];
		[list addObject:[self hd2Switch:@"FLICKER" kind:KindFlicker key:0 enabled:!_hd2SmiRuns && hd2s_flicker_ready(&_hd2Smi)]];
	}
	if ([self hd2Tests:LEO_T_USB]) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:[NSString stringWithUTF8String:hd2s_usb_note(&_hd2Test)]]]];
		[list addObject:[self hd2Switch:@"USB_PHOTOS" kind:KindTest key:LEO_T_USB enabled:YES]];
	}
	[list addObject:[self hd2Group:@"MEMORY" footer:[self hd2Text:@"MEM_NOTE"]]];
	[list addObject:[self hd2Row:@"MEM_TOTAL" cell:@"PSTitleValueCell" kind:KindMemory key:MemoryTotal enabled:YES]];
	[list addObject:[self hd2Row:@"MEM_USED" cell:@"PSTitleValueCell" kind:KindMemory key:MemoryUsed enabled:YES]];
	[list addObject:[self hd2Row:@"MEM_FREE" cell:@"PSTitleValueCell" kind:KindMemory key:MemoryFree enabled:YES]];
	if (_hd2HasRam) {                      /* no kernel has this yet */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:_hd2Ram.failed ? @"RAM_FAILED" : @"RAM_NOTE"]]];
		[list addObject:[self hd2List:@"RAM_SIZE" kind:KindRam key:0 values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], nil]
		                       titles:[NSArray arrayWithObjects:[NSString stringWithFormat:[self hd2Text:@"RAM_STANDARD"], _hd2Ram.small],
		                                                        [NSString stringWithFormat:[self hd2Text:@"RAM_LARGE"], _hd2Ram.large], nil] enabled:YES]];
	}
	[list addObject:[self hd2Group:nil footer:_hd2HasStorage ? [self hd2Text:_hd2Storage.on ? @"STORE_ON_NOTE" : @"STORE_OFF_NOTE"] : nil]];
	[list addObject:[self hd2Row:@"STORE" cell:@"PSTitleValueCell" kind:KindStorage key:0 enabled:YES]];
	if (HD2CameraThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CAM_ROW_NOTE"]]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CAM_TITLE"] target:self set:NULL get:NULL detail:[HD2CameraController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	if (HD2FmThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"FM_ROW_NOTE"]]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"FM_TITLE"] target:self set:NULL get:NULL detail:[HD2FmController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];
	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"HC_TITLE"] target:self set:NULL get:NULL detail:[HD2CheckController class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	[list addObject:[self hd2Group:@"STATUS" footer:hd2s_files_lost(&_hd2State, _hd2Supported) ? [self hd2Text:@"FILES_LOST"] : nil]];
	[list addObject:[self hd2Row:@"RENDERER" cell:@"PSTitleValueCell" kind:KindRenderer key:0 enabled:YES]];
	[list addObject:[self hd2Row:@"KERNEL" cell:@"PSTitleValueCell" kind:KindKernel key:0 enabled:YES]];
	[list addObject:[self hd2Row:@"VOLTAGE" cell:@"PSTitleValueCell" kind:KindVoltage key:0 enabled:YES]];
	[list addObject:[self hd2Row:@"CURRENT" cell:@"PSTitleValueCell" kind:KindCurrent key:0 enabled:YES]];
}
- (void)hd2Turn:(PSSpecifier *)row {
	(void)row;
	long long asked = Number(@"CompassMap");
	unsigned next = asked > 0 && asked < 1000 ? hd2s_turn((unsigned)asked) : 0;
	if (!next) next = hd2s_turn(_hd2Test.map);
	if (!next) return;
	Put(@"CompassMap", next);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:@"HTC HD2"];
}
@end
