/* ================ Extras ================
 * The switches of home1228 (its library in SpringBoard does the work and follows at once). Included by HD2SettingsController.m before HD2SettingsController.
 * Without the library, or with an older one, there is no row at all. */
#include "extras_choice.h"

enum { KindExtra = 90 };
enum { ExtraSeconds, ExtraBar, ExtraDock, ExtraPages, ExtraShape, ExtraEnd };
static NSString *const extraNames[ExtraEnd] = { @X_SECONDS, @X_BAR, @X_DOCK, @X_PAGES, @X_SHAPE };

/* low byte: the version of the library, 0 = none; 0x100: SpringBoard crashed, the library does nothing until its next start */
static uint64_t ExtrasState(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check(EXTRAS_READY, &token)) { token = -1; return 0; }
	return notify_get_state(token, &state) ? 0 : state;
}
static BOOL ExtrasThere(void) { return (ExtrasState() & 0xff) >= EXTRAS_VERSION; }

@interface HD2ExtrasController : HD2Page
@end
@implementation HD2ExtrasController
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindExtra) return [super hd2Now:row];
	int key = [[row propertyForKey:KEY] intValue];
	long long n = Number(extraNames[key]);
	if (n < 0 || n >= (key == ExtraPages ? PAGES_END : 2)) n = key == ExtraShape;            /* only the shape of the icons is on until somebody switches it off (the owner, 28 Dec) */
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
	static NSString *const pages[PAGES_END] = { @"EXTRA_PAGES_NONE", @"EXTRA_PAGES_FLIP", @"EXTRA_PAGES_CUBE", @"EXTRA_PAGES_CARDS", @"EXTRA_PAGES_SHRINK" };
	if (!ExtrasThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_NOT_HERE"]]];
		return;
	}
	NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
	for (int i = 0; i < PAGES_END; ++i) { [values addObject:[NSNumber numberWithInt:i]]; [titles addObject:[self hd2Text:pages[i]]]; }
	BOOL runs = !(ExtrasState() & 0x100);
	if (!runs) [list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_STOPPED"]]];
	[list addObject:[self hd2Group:@"EXTRA_STATUS" footer:[self hd2Text:@"EXTRA_BAR_NOTE"]]];
	[list addObject:[self hd2Switch:@"EXTRA_SECONDS" kind:KindExtra key:ExtraSeconds enabled:runs]];
	[list addObject:[self hd2Switch:@"EXTRA_BAR" kind:KindExtra key:ExtraBar enabled:runs]];
	[list addObject:[self hd2Group:@"EXTRA_HOME" footer:[self hd2Text:@"EXTRA_SHAPE_NOTE"]]];
	[list addObject:[self hd2List:@"EXTRA_PAGES" kind:KindExtra key:ExtraPages values:values titles:titles enabled:runs]];
	[list addObject:[self hd2Switch:@"EXTRA_DOCK" kind:KindExtra key:ExtraDock enabled:runs]];
	[list addObject:[self hd2Switch:@"EXTRA_SHAPE" kind:KindExtra key:ExtraShape enabled:runs]];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"EXTRA_TITLE"]];
}
@end
