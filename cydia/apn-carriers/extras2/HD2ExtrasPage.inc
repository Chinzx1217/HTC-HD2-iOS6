/* ================ Extras ================
 * The switches of home1228 (its library in SpringBoard does the work and follows at once). Included by HD2SettingsController.m before HD2SettingsController.
 * Without the library, or with an older one, there is no row at all. */
#include "extras_choice.h"

enum { KindExtra = 90, KindHiddenApp };
enum { ExtraSeconds, ExtraBar, ExtraDock, ExtraPages, ExtraShape, ExtraSpeed, ExtraHide, ExtraLyrics, ExtraName, ExtraSignal, ExtraWeather, ExtraPercent, ExtraEnd };
static NSString *const extraNames[ExtraEnd] = { @X_SECONDS, @X_BAR, @X_DOCK, @X_PAGES, @X_SHAPE, @X_SPEED, @X_HIDE, @X_LYRICS, @X_NAME, @X_SIGNAL, @X_WEATHER, @X_PERCENT };

/* low byte: the version of the library, 0 = none; 0x100: SpringBoard crashed, the library does nothing until its next start */
static uint64_t ExtrasState(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check(EXTRAS_READY, &token)) { token = -1; return 0; }
	return notify_get_state(token, &state) ? 0 : state;
}
static BOOL ExtrasThere(void) { return (ExtrasState() & 0xff) != 0; }
/* version 1 has one switch for the whole status bar and five effects */
static BOOL ExtrasNew(void) { return (ExtrasState() & 0xff) >= 2; }
/* version 3 knows BarSpeed; its dock switch fills the dock itself and brings the old one back when it is off */
static BOOL ExtrasSpeed(void) { return (ExtrasState() & 0xff) >= 3; }
/* version 4 puts Apple's X on the apps of the system: it only hides them (home1228\src\uninstall.c) */
static BOOL ExtrasHides(void) { return (ExtrasState() & 0xff) >= 4; }
static BOOL ExtrasLyrics(void) { return (ExtrasState() & 0xff) >= 5; }
static int ExtrasPages(void) { return ExtrasNew() ? PAGES_END : PAGES_SHRINK + 1; }

/* identifier -> name. SpringBoard writes it too, so it is read again each time */
static NSDictionary *HiddenApps(void) {
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	id apps = [(id)CFPreferencesCopyAppValue(CFSTR(X_HIDDEN), HD2S_DOMAIN) autorelease];
	return [apps isKindOfClass:[NSDictionary class]] ? apps : nil;
}

/* ---- Hidden Apps: a tap shows the app on the home screen again ---- */
@interface HD2HiddenController : HD2Page
@end
@implementation HD2HiddenController
- (void)hd2Read { }                                     /* nothing of the kernel is on this page */
- (id)hd2Now:(PSSpecifier *)row { return [[row propertyForKey:KIND] intValue] == KindHiddenApp ? @"" : [super hd2Now:row]; }
- (void)hd2Fill:(NSMutableArray *)list {
	NSDictionary *hidden = HiddenApps();
	NSMutableArray *apps = [NSMutableArray array];
	for (NSString *app in hidden) {
		NSString *name = [hidden objectForKey:app];
		if (![app isKindOfClass:[NSString class]]) continue;
		[apps addObject:[NSArray arrayWithObjects:[name isKindOfClass:[NSString class]] && [name length] ? name : app, app, nil]];
	}
	[apps sortUsingFunction:ByName context:NULL];
	[list addObject:[self hd2Group:nil footer:[apps count] ? [self hd2Text:@"EXTRA_HIDDEN_NOTE"] : nil]];
	for (NSArray *app in apps) {
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[app objectAtIndex:0] target:self set:NULL get:@selector(hd2Get:) detail:Nil
		                                                   cell:[PSTableCell cellTypeFromString:@"PSTitleValueCell"] edit:Nil];
		[row setProperty:[NSNumber numberWithInt:KindHiddenApp] forKey:KIND];
		[row setProperty:[app objectAtIndex:1] forKey:@"hd2App"];
		[row setProperty:[NSNumber numberWithBool:YES] forKey:PSLazyIconLoading];
		[row setProperty:[app objectAtIndex:1] forKey:PSLazyIconAppID];
		[list addObject:row];
	}
}
- (NSString *)hd2AppAt:(NSIndexPath *)path { return [[self specifierAtIndex:[self indexForIndexPath:path]] propertyForKey:@"hd2App"]; }
- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [super tableView:table cellForRowAtIndexPath:path];
	if ([self hd2AppAt:path]) [cell setSelectionStyle:UITableViewCellSelectionStyleBlue];
	return cell;
}
- (void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
	NSString *app = [self hd2AppAt:path];
	if (!app) { [super tableView:table didSelectRowAtIndexPath:path]; return; }
	[table deselectRowAtIndexPath:path animated:YES];
	NSMutableDictionary *left = [NSMutableDictionary dictionaryWithDictionary:HiddenApps()];
	[left removeObjectForKey:app];
	CFPreferencesSetAppValue(CFSTR(X_HIDDEN), (CFPropertyListRef)left, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	(void)notify_post(EXTRAS_CHANGED);
	if ([left count]) [self hd2Soon];
	else [[self navigationController] popViewControllerAnimated:YES];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"EXTRA_HIDDEN"]];
}
@end

@interface HD2ExtrasController : HD2Page
@end
@implementation HD2ExtrasController
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindExtra) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue];
	long long n = Number(extraNames[key]);
	if (n < 0 || n >= (key == ExtraPages ? ExtrasPages() : 2))                                 /* only the shape of the icons is on until somebody switches it off (the owner, 28 Dec) */
		n = key == ExtraShape || (key >= ExtraName && Number(extraNames[ExtraBar]) == 1);  /* the four parts of the bar: as the old switch */
	return [NSNumber numberWithInt:(int)n];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] == KindExtra) {
		Put(extraNames[[[row propertyForKey:KEY] intValue]], [value intValue]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		(void)notify_post(EXTRAS_CHANGED);
	}
	[super hd2Set:value specifier:row];
}
- (void)hd2Fill:(NSMutableArray *)list {
	static NSString *const pages[PAGES_END] = { @"EXTRA_PAGES_NONE", @"EXTRA_PAGES_FLIP", @"EXTRA_PAGES_CUBE", @"EXTRA_PAGES_CARDS", @"EXTRA_PAGES_SHRINK",
		@"EXTRA_PAGES_CUBE_IN", @"EXTRA_PAGES_FADE", @"EXTRA_PAGES_SPIN", @"EXTRA_PAGES_ROLL", @"EXTRA_PAGES_FAN", @"EXTRA_PAGES_DOOR", @"EXTRA_PAGES_TUMBLE",
		@"EXTRA_PAGES_UP", @"EXTRA_PAGES_BACK", @"EXTRA_PAGES_POP", @"EXTRA_PAGES_VORTEX", @"EXTRA_PAGES_SCATTER", @"EXTRA_PAGES_WAVE", @"EXTRA_PAGES_WHEELS",
		@"EXTRA_PAGES_RAIN" };
	if (!ExtrasThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_NOT_HERE"]]];
		return;
	}
	NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
	for (int i = 0; i < ExtrasPages(); ++i) { [values addObject:[NSNumber numberWithInt:i]]; [titles addObject:[self hd2Text:pages[i]]]; }
	BOOL runs = !(ExtrasState() & 0x100);
	if (!runs) [list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_STOPPED"]]];
	NSString *bar = [self hd2Text:ExtrasNew() ? @"EXTRA_PARTS_NOTE" : @"EXTRA_BAR_NOTE"];
	if (ExtrasSpeed()) bar = [NSString stringWithFormat:@"%@ %@", bar, [self hd2Text:@"EXTRA_SPEED_NOTE"]];
	[list addObject:[self hd2Group:@"EXTRA_STATUS" footer:bar]];
	[list addObject:[self hd2Switch:@"EXTRA_SECONDS" kind:KindExtra key:ExtraSeconds enabled:runs]];
	if (ExtrasNew()) {
		[list addObject:[self hd2Switch:@"EXTRA_NAME" kind:KindExtra key:ExtraName enabled:runs]];
		[list addObject:[self hd2Switch:@"EXTRA_SIGNAL" kind:KindExtra key:ExtraSignal enabled:runs]];
		if (ExtrasSpeed()) [list addObject:[self hd2Switch:@"EXTRA_SPEED" kind:KindExtra key:ExtraSpeed enabled:runs]];
		[list addObject:[self hd2Switch:@"EXTRA_WEATHER" kind:KindExtra key:ExtraWeather enabled:runs]];
		[list addObject:[self hd2Switch:@"EXTRA_PERCENT" kind:KindExtra key:ExtraPercent enabled:runs]];
	} else [list addObject:[self hd2Switch:@"EXTRA_BAR" kind:KindExtra key:ExtraBar enabled:runs]];
	[list addObject:[self hd2Group:@"EXTRA_HOME" footer:nil]];
	[list addObject:[self hd2List:@"EXTRA_PAGES" kind:KindExtra key:ExtraPages values:values titles:titles enabled:runs]];
	NSString *dock = [self hd2Text:ExtrasSpeed() ? @"EXTRA_DOCK_FILLS" : @"EXTRA_DOCK_NOTE"];
	if (ExtrasNew() && !ExtrasSpeed()) dock = [NSString stringWithFormat:@"%@ %@", dock, [self hd2Text:@"EXTRA_DOCK_STAYS"]];
	[list addObject:[self hd2Group:nil footer:dock]];
	[list addObject:[self hd2Switch:@"EXTRA_DOCK" kind:KindExtra key:ExtraDock enabled:runs]];
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_SHAPE_NOTE"]]];
	[list addObject:[self hd2Switch:@"EXTRA_SHAPE" kind:KindExtra key:ExtraShape enabled:runs]];
	if (ExtrasHides()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_HIDE_NOTE"]]];
		[list addObject:[self hd2Switch:@"EXTRA_HIDE" kind:KindExtra key:ExtraHide enabled:runs]];
		if ([HiddenApps() count]) {
			PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"EXTRA_HIDDEN"] target:self set:NULL get:NULL detail:[HD2HiddenController class]
			                                                   cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil];
			if (!runs) [row setProperty:[NSNumber numberWithBool:NO] forKey:ENABLED];
			[list addObject:row];
		}
	}
	if (ExtrasLyrics()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_LYRICS_NOTE"]]];
		[list addObject:[self hd2Switch:@"EXTRA_LYRICS" kind:KindExtra key:ExtraLyrics enabled:runs]];
	}
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"EXTRA_TITLE"]];
}
@end
