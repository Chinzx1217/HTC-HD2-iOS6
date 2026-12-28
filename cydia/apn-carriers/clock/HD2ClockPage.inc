/* ================ Extras > Widget Settings ================
 * The HTC flip clock on the home screen (htc-clock\src, its part in SpringBoard follows at once). Included by HD2SettingsController.m before HD2ExtrasPage.inc,
 * which has the switch. The clock may change its page itself, so everything is read again each time. */
#include "clock_choice.h"

enum { KindClock = 92 };
enum { ClockHours, ClockSeconds, ClockFlip, ClockCity, ClockDate, ClockDegrees, ClockUnit, ClockTap, ClockPage, ClockEnd };
static const struct { NSString *name; int most, normal; } clockRows[ClockEnd] = {        /* the page of the home screen has its own most */
	{ @X_CLOCK_24, 2, 0 }, { @X_CLOCK_SECONDS, 1, 0 }, { @X_CLOCK_FLIP, 1, 1 }, { @X_CLOCK_CITY, 1, 1 }, { @X_CLOCK_DATE, 1, 0 }, { @X_CLOCK_DEGREES, 1, 1 },
	{ @X_CLOCK_UNIT, 2, 0 }, { @X_CLOCK_TAP, 1, 1 }, { @X_CLOCK_PAGE, 0, 0 } };

/* 0 = no clock in this start, 1 = possible, 2 = on, but every page of the home screen is full */
static uint64_t ClockState(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check(CLOCK_READY, &token)) { token = -1; return 0; }
	return notify_get_state(token, &state) || state > 2 ? 0 : state;
}
/* SpringBoard keeps the order of the icons there; the dock is not in iconLists */
static int HomePages(void) {
	id lists = [[NSDictionary dictionaryWithContentsOfFile:@"/var/mobile/Library/SpringBoard/IconState.plist"] objectForKey:@"iconLists"];
	NSUInteger n = [lists isKindOfClass:[NSArray class]] ? [lists count] : 0;
	return n < 1 ? 1 : n > 11 ? 11 : (int)n;
}

@interface HD2ClockController : HD2Page
@end
@implementation HD2ClockController
- (void)hd2Read { CFPreferencesAppSynchronize(HD2S_DOMAIN); }            /* nothing of the kernel is on this page */
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindClock) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue], most = key == ClockPage ? HomePages() - 1 : clockRows[key].most;
	long long n = Number(clockRows[key].name);
	if (key == ClockPage && n > most) n = most;             /* as the clock does it: the last page */
	return [NSNumber numberWithInt:n < 0 || n > most ? clockRows[key].normal : (int)n];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] == KindClock) {
		Put(clockRows[[[row propertyForKey:KEY] intValue]].name, [value intValue]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		(void)notify_post(CLOCK_CHANGED);
	}
	[super hd2Set:value specifier:row];
}
- (void)hd2Fill:(NSMutableArray *)list {
	NSArray *three = [NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], nil];
	NSArray *hours = [NSArray arrayWithObjects:[self hd2Text:@"CLOCK_AS_PHONE"], [self hd2Text:@"CLOCK_12"], [self hd2Text:@"CLOCK_24"], nil];
	NSArray *units = [NSArray arrayWithObjects:[self hd2Text:@"CLOCK_AS_WEATHER"], @"\u00B0C", @"\u00B0F", nil];
	NSMutableArray *pages = [NSMutableArray array], *numbers = [NSMutableArray array];
	for (int i = 0, n = HomePages(); i < n; ++i) { [pages addObject:[NSNumber numberWithInt:i]]; [numbers addObject:[NSString stringWithFormat:@"%d", i + 1]]; }
	[list addObject:[self hd2Group:@"CLOCK_TIME" footer:nil]];
	[list addObject:[self hd2List:@"CLOCK_HOURS" kind:KindClock key:ClockHours values:three titles:hours enabled:YES]];
	[list addObject:[self hd2Switch:@"CLOCK_SECONDS" kind:KindClock key:ClockSeconds enabled:YES]];
	[list addObject:[self hd2Switch:@"CLOCK_FLIP" kind:KindClock key:ClockFlip enabled:YES]];
	[list addObject:[self hd2Group:@"CLOCK_WEATHER" footer:[self hd2Text:@"CLOCK_WEATHER_NOTE"]]];
	[list addObject:[self hd2Switch:@"CLOCK_CITY" kind:KindClock key:ClockCity enabled:YES]];
	[list addObject:[self hd2Switch:@"CLOCK_DATE" kind:KindClock key:ClockDate enabled:YES]];
	[list addObject:[self hd2Switch:@"CLOCK_DEGREES" kind:KindClock key:ClockDegrees enabled:YES]];
	[list addObject:[self hd2List:@"CLOCK_UNIT" kind:KindClock key:ClockUnit values:three titles:units enabled:YES]];
	[list addObject:[self hd2Switch:@"CLOCK_TAP" kind:KindClock key:ClockTap enabled:YES]];
	[list addObject:[self hd2Group:@"CLOCK_PLACE" footer:nil]];
	[list addObject:[self hd2List:@"CLOCK_PAGE" kind:KindClock key:ClockPage values:pages titles:numbers enabled:YES]];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CLOCK_SETTINGS"]];
}
@end
