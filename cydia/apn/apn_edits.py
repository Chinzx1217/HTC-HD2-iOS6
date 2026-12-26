"""The page "Mobile Data" as on a common Android phone: the switch, Network Type (only stored), a list of access points (HD2ApnPage.inc), Reset Settings.
Also while the kernel offers no mobile data: then the page only stores and gives no order. For make.py build, after page_edits.py."""
import os

M, P = 'HD2SettingsController.m', 'HD2CellPage.inc'
FILES, C_FILES, INC_FILES, FOLDER = ('apn_texts.py', 'HD2ApnPage.inc'), (), ('HD2ApnPage.inc',), os.path.dirname(os.path.abspath(__file__)) + r'\panel'
GONE = ('[self hd2Row:@"CELL_TITLE"',)      # the plain line "not yet" is now the row that opens the page
LINK = """		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CELL_TITLE"] target:self set:NULL get:NULL detail:[HD2CellController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
"""
METHODS = """/* ---- network type and access points ---- */
- (void)hd2FillPoints:(NSMutableArray *)list {
	int used, i = 0;
	NSArray *all = Profiles(&used);
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"NET_NOTE"]]];
	[list addObject:[self hd2List:@"CELL_ACCESS" kind:KindNetType key:0
	                       values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], nil]
	                       titles:[NSArray arrayWithObjects:[self hd2Text:@"NET_AUTO"], [self hd2Text:@"NET_THREE"], [self hd2Text:@"NET_TWO"], nil] enabled:YES]];
	[list addObject:[self hd2Group:@"CELL_POINT" footer:[self hd2Text:@"APN_LIST_NOTE"]]];
	for (NSDictionary *p in all) {
		NSString *name = ProfileName(p);
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[name length] ? name : [self hd2Text:@"APN_NEW"] target:self set:NULL get:NULL detail:[HD2ApnController class]
		                                                    cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil];
		[row setProperty:[NSNumber numberWithInt:KindProfile] forKey:KIND];
		[row setProperty:[NSNumber numberWithInt:i] forKey:KEY];
		[row setProperty:TickImage(i == used) forKey:@"iconImage"];
		[list addObject:row];
		++i;
	}
	[list addObject:[self hd2Button:@"APN_ADD" action:@selector(hd2Add:) enabled:i < ProfilesMost]];
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Button:@"RESET_SETTINGS" action:@selector(hd2ResetAsk:) enabled:YES]];
}
- (void)hd2Again {                                     /* the tick is not in the names of the rows */
	[self hd2Keep:[self hd2Build]];
	[self reloadSpecifiers];
}
- (PSSpecifier *)hd2RowAt:(NSIndexPath *)path {
	PSSpecifier *row = [self specifierAtIndex:[self indexForIndexPath:path]];
	return [[row propertyForKey:KIND] intValue] == KindProfile ? row : nil;
}
- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [super tableView:table cellForRowAtIndexPath:path];
	if ([self hd2RowAt:path]) [cell setAccessoryType:UITableViewCellAccessoryDetailDisclosureButton];
	return cell;
}
- (void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
	PSSpecifier *row = [self hd2RowAt:path];
	if (!row) { [super tableView:table didSelectRowAtIndexPath:path]; return; }
	[table deselectRowAtIndexPath:path animated:YES];
	int used, i = [[row propertyForKey:KEY] intValue];
	NSArray *all = Profiles(&used);
	if (i == used || i >= (int)[all count]) return;
	SaveProfiles(all, i);
	[self performSelector:@selector(hd2Again) withObject:nil afterDelay:0.2];
}
- (void)hd2Edit:(PSSpecifier *)row {
	id page = [self controllerForSpecifier:row];
	if (page) [self pushController:page];
}
- (void)tableView:(UITableView *)table accessoryButtonTappedForRowWithIndexPath:(NSIndexPath *)path {
	(void)table;
	PSSpecifier *row = [self hd2RowAt:path];
	if (row) [self hd2Edit:row];
}
- (void)hd2Add:(PSSpecifier *)button {
	(void)button;
	int used;
	NSMutableArray *all = Profiles(&used);
	if ([all count] >= ProfilesMost) return;
	[all addObject:[NSMutableDictionary dictionary]];
	SaveProfiles(all, used < 0 ? (int)[all count] - 1 : used);
	[self hd2Again];
	for (PSSpecifier *row in _hd2Specifiers)
		if ([[row propertyForKey:KIND] intValue] == KindProfile && [[row propertyForKey:KEY] intValue] == (int)[all count] - 1) { [self hd2Edit:row]; break; }
}
/* a new one that was left empty goes away again */
- (void)hd2Tidy {
	int used;
	NSArray *all = Profiles(&used);
	for (int i = (int)[all count] - 1; i >= 0; --i) if (![ProfileName([all objectAtIndex:i]) length]) RemoveProfile(i);
}
- (void)hd2ResetAsk:(PSSpecifier *)row {
	(void)row;
	if (_hd2Reset) return;
	_hd2Reset = [[UIActionSheet alloc] initWithTitle:[self hd2Text:@"RESET_CONFIRMATION"] delegate:self cancelButtonTitle:[self hd2Text:@"CELL_CANCEL"]
	                          destructiveButtonTitle:[self hd2Text:@"RESET_NOW"] otherButtonTitles:nil];
	[_hd2Reset showInView:[self view]];
}
- (void)actionSheet:(UIActionSheet *)sheet didDismissWithButtonIndex:(NSInteger)index {
	if (sheet != _hd2Reset) return;
	BOOL yes = index == [sheet destructiveButtonIndex];
	[_hd2Reset setDelegate:nil];
	[_hd2Reset autorelease];
	_hd2Reset = nil;
	if (!yes) return;
	static NSString *const all[] = { @"CellProfiles", @"CellProfile", @"CellNetworkType", @"CellApn", @"CellUser", @"CellPassword", @"MmsApn", @"MmsUser", @"MmsPassword",
		@"MmsCenter", @"MmsProxy", @"MmsMaxSize", @"MmsUaProf", @"TetherApn", @"TetherUser", @"TetherPassword" };       /* the last ten: of the page of 26 Dec */
	for (unsigned i = 0; i < sizeof all / sizeof all[0]; ++i) Store(all[i], nil);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[self hd2Again];                               /* makes the first list again */
}
"""
EDITS = [
    (M, """	struct leo_cell_state mobile;
	if (AskCell(&mobile)) {
		[list addObject:[self hd2Group:nil footer:nil]];
""" + LINK + """	} else {                                       /* a part that is not finished or not switched on: a plain line, nothing to tap */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"SOON_SIM_NOTE"]]];
		[list addObject:[self hd2Row:@"CELL_TITLE" cell:@"PSTitleValueCell" kind:KindNotYet key:0 enabled:YES]];
	}
""", """	struct leo_cell_state mobile;
	[list addObject:[self hd2Group:nil footer:AskCell(&mobile) ? nil : [self hd2Text:@"SOON_SIM_NOTE"]]];
""" + LINK.replace('\t\t', '\t', 2)),
    (P, '@interface HD2CellController : HD2Page <UIAlertViewDelegate> {', '#include "HD2ApnPage.inc"\n\n@interface HD2CellController : HD2Page <UIAlertViewDelegate, UIActionSheetDelegate> {\n\tUIActionSheet *_hd2Reset;'),
    (P, """	if (!_hd2HasCell) return;
	BOOL data = (_hd2Cell.have & LEO_CELL_CAN_DATA) != 0;
""", """	BOOL data = _hd2HasCell && (_hd2Cell.have & LEO_CELL_CAN_DATA) != 0;
	if (!data) {                                   /* only stored, no order to the kernel */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CELL_STORED"]]];
		[list addObject:[self hd2Switch:@"CELL_TITLE" kind:KindCell key:CellData enabled:YES]];
		[self hd2FillPoints:list];
		return;
	}
"""),
    (P, """	if (data) {
		[list addObject:[self hd2Group:@"CELL_POINT" footer:[self hd2Text:@"CELL_POINT_NOTE"]]];
		[list addObject:[self hd2Field:@"CELL_APN" key:CellApn hint:@"CELL_APN_HINT"]];
		[list addObject:[self hd2Field:@"CELL_USER" key:CellUser hint:@"CELL_HINT"]];
		[list addObject:[self hd2Field:@"CELL_PASSWORD" key:CellPassword hint:@"CELL_HINT"]];
	}
""", '\t[self hd2FillPoints:list];\n'),
    (P, 'case KindCell: return [NSNumber', 'case KindNetType: { long long t = Number(@"CellNetworkType"); return [NSNumber numberWithInt:t == 1 || t == 2 ? (int)t : 0]; }\n\tcase KindCell: return [NSNumber'),
    (P, 'if (kind == KindCell) Put(cellNames[key], [value boolValue]);', 'if (kind == KindNetType) Put(@"CellNetworkType", [value intValue]);\n\telse if (kind == KindCell) Put(cellNames[key], [value boolValue]);'),
    (P, '- (void)hd2CellReset:(PSSpecifier *)row {', METHODS + '- (void)hd2CellReset:(PSSpecifier *)row {'),
    (P, '- (void)viewWillAppear:(BOOL)animated {\n\t[super', '- (void)viewWillAppear:(BOOL)animated {\n\t[self hd2Tidy];\n\t[super'),
    (P, '\t[_hd2Question setDelegate:nil];\n\t[_hd2Question release];\n', '\t[_hd2Question setDelegate:nil];\n\t[_hd2Question release];\n\t[_hd2Reset setDelegate:nil];\n\t[_hd2Reset release];\n'
        '\t[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Again) object:nil];\n'),
    ('texts.py', "LANGUAGES = ('English', ", "from apn_texts import APN, UNUSED  # noqa: E402\nfor k in UNUSED:\n    NEW.pop(k)\nassert not set(APN) & set(NEW)\nNEW.update(APN)\nLANGUAGES = ('English', "),
]
