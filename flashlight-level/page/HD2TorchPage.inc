/* ================ Windows Key > Flashlight Brightness ================
 * The light follows the slider. Done keeps the value for every flashlight switch; leaving without Done changes nothing.
 * Kernel service "leo-torch": { level = 0..3 }, a newer kernel also { level, step = 1..steps }. Without "steps" there are three real levels. */
extern CFMutableDictionaryRef IOServiceNameMatching(const char *);
extern int IORegistryEntrySetCFProperties(unsigned int, CFTypeRef);
#define TORCH_DOMAIN CFSTR("org.htcleo.flashlight")
enum { KindTorch = 80 };

static unsigned int TorchService(void) {
	static unsigned int service;
	if (!service) service = IOServiceGetMatchingService(0, IOServiceNameMatching("leo-torch"));
	return service;
}
static int TorchNumber(CFTypeRef v) {                    /* takes v; -1 = none */
	int n = -1;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) (void)CFNumberGetValue(v, kCFNumberIntType, &n);
	if (v) CFRelease(v);
	return n;
}
static int TorchAsk(CFStringRef key) { return TorchService() ? TorchNumber(IORegistryEntryCreateCFProperty(TorchService(), key, NULL, 0)) : -1; }
static BOOL TorchThere(void) { return TorchAsk(CFSTR("level")) >= 0; }
static int TorchSteps(void) { int n = TorchAsk(CFSTR("steps")); return n > 3 ? n : 3; }
static int TorchLevelOf(int step) { return step < 9 ? 1 : step < 18 ? 2 : 3; }          /* as in IOS6LeoTorch.cpp */
/* the saved brightness as a place on the slider; nothing saved = low, as before */
static int TorchSaved(int steps) {
	(void)CFPreferencesAppSynchronize(TORCH_DOMAIN);
	int level = TorchNumber(CFPreferencesCopyAppValue(CFSTR("level"), TORCH_DOMAIN)), step = TorchNumber(CFPreferencesCopyAppValue(CFSTR("step"), TORCH_DOMAIN));
	if (level < 1 || level > 3) level = 1;
	if (steps == 3) return level;
	return step >= 1 && step <= steps ? step : level == 1 ? 6 : level == 2 ? 12 : steps;
}
static int TorchLight(int place, int steps) {            /* 0 = off */
	NSMutableDictionary *order = [NSMutableDictionary dictionary];
	[order setObject:[NSNumber numberWithInt:!place ? 0 : steps == 3 ? place : TorchLevelOf(place)] forKey:@"level"];
	if (place && steps > 3) [order setObject:[NSNumber numberWithInt:place] forKey:@"step"];
	return IORegistryEntrySetCFProperties(TorchService(), (CFTypeRef)order);
}

@interface HD2TorchController : HD2Page {
	int _hd2Steps, _hd2Place, _hd2Lit;                   /* lit: what this page has sent, 0 = nothing yet */
	BOOL _hd2WasOn, _hd2Low;
}
@end
@implementation HD2TorchController
- (void)hd2Fill:(NSMutableArray *)list {
	if (!_hd2Steps) {
		_hd2Steps = TorchSteps();
		_hd2Place = TorchSaved(_hd2Steps);
	}
	[list addObject:[self hd2Group:@"TORCH_BRIGHT" footer:[self hd2Text:_hd2Low ? @"TORCH_LOW" : @"TORCH_NOTE"]]];
	PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:nil target:self set:@selector(hd2Set:specifier:) get:@selector(hd2Get:)
	                                                  detail:Nil cell:[PSTableCell cellTypeFromString:@"PSSliderCell"] edit:Nil];
	[row setProperty:[NSNumber numberWithInt:KindTorch] forKey:KIND];
	[row setProperty:[NSNumber numberWithInt:1] forKey:@"min"];
	[row setProperty:[NSNumber numberWithInt:_hd2Steps] forKey:@"max"];
	[row setProperty:[NSNumber numberWithBool:YES] forKey:@"isContinuous"];
	[list addObject:row];
}
- (id)hd2Now:(PSSpecifier *)row {
	return [[row propertyForKey:KIND] intValue] == KindTorch ? [NSNumber numberWithInt:_hd2Place] : [super hd2Now:row];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	int place = (int)([value floatValue] + 0.5f);
	if (place < 1) place = 1;
	if (place > _hd2Steps) place = _hd2Steps;
	_hd2Place = place;
	[row setProperty:[NSNumber numberWithInt:place] forKey:SHOWN];
	if (place == _hd2Lit) return;
	int r = TorchLight(place, _hd2Steps);
	_hd2Lit = r ? 0 : place;
	BOOL low = r == (int)0xe00002e3;                     /* kIOReturnNoPower */
	if (low != _hd2Low) { _hd2Low = low; [self hd2Soon]; }
}
/* the light as it was before this page, at the brightness that is saved now */
- (void)hd2Restore {
	if (!_hd2Lit) return;
	_hd2Lit = 0;
	(void)TorchLight(_hd2WasOn && TorchAsk(CFSTR("level")) > 0 ? TorchSaved(_hd2Steps) : 0, _hd2Steps);
}
- (void)hd2Done {
	int level = _hd2Steps == 3 ? _hd2Place : TorchLevelOf(_hd2Place);
	CFPreferencesSetAppValue(CFSTR("level"), (CFPropertyListRef)[NSNumber numberWithInt:level], TORCH_DOMAIN);
	CFPreferencesSetAppValue(CFSTR("step"), _hd2Steps == 3 ? NULL : (CFPropertyListRef)[NSNumber numberWithInt:_hd2Place], TORCH_DOMAIN);
	(void)CFPreferencesAppSynchronize(TORCH_DOMAIN);
	[[self navigationController] popViewControllerAnimated:YES];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"WIN_TORCH"]];
	_hd2WasOn = TorchAsk(CFSTR("level")) > 0;
	[[self navigationItem] setRightBarButtonItem:[[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(hd2Done)] autorelease]];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(hd2Restore) name:UIApplicationDidEnterBackgroundNotification object:nil];
}
- (void)viewWillDisappear:(BOOL)animated {
	[[NSNotificationCenter defaultCenter] removeObserver:self name:UIApplicationDidEnterBackgroundNotification object:nil];
	[self hd2Restore];
	[super viewWillDisappear:animated];
}
@end

