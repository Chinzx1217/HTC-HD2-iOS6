"""HTC HD2 -> mobile network: "Network Type" opens a page of its own with 3G/2G (Auto), 3G Only, 2G Only. All three are grey and Auto has the tick, with the line that it is
not available yet: it has never run on a real modem (order of the coordinator, 28 Dec). The page reads nothing, saves nothing and sends nothing. A choice saved
earlier (CellNetworkType) is neither shown nor changed; "Reset" still deletes it. leo-cell sends no type order either: LEO_TYPE_OPEN 0 in cell\\data\\ios\\start.c.
For make_sim.py after battery_edits.py, in the page after 40D87EE3. To open the choice again: leave this module out and build leo-cell with -DLEO_TYPE_OPEN=1."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
S, C, T = 'HD2SimPage.inc', 'HD2CellPage.inc', 'sim_texts.py'
EDITS = [
    (S, '''/* the choice 2G / 3G: what became of it */
static NSString *TypeNote(BOOL there, const struct leo_cell_nets *n) {
	if (!there || n->start == LEO_START_NOT_HERE) return @"NET_NOTE";
	switch (n->type_state) {
	case LEO_TYPE_TRYING: return @"NET_TRYING";
	case LEO_TYPE_SET: return @"NET_SET";
	case LEO_TYPE_NOT_OFFERED: return @"NET_NOT_OFFERED";
	case LEO_TYPE_REFUSED: return @"NET_REFUSED";
	}
	return @"NET_LATER";
}
''', '''/* ---- 3G / 2G: closed for now, so nothing is read, saved or sent here ---- */
@interface HD2TypePage : HD2Page
@end
@implementation HD2TypePage
- (void)hd2Read { }
- (void)hd2Look:(NSTimer *)timer { (void)timer; }
- (id)hd2Now:(PSSpecifier *)row { (void)row; return nil; }
- (void)hd2Fill:(NSMutableArray *)list {
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"NET_CLOSED"]]];
	[list addObject:[self hd2Row:@"NET_AUTO" cell:@"PSTitleValueCell" kind:KindNetType key:0 enabled:NO]];
	[list addObject:[self hd2Row:@"NET_THREE" cell:@"PSTitleValueCell" kind:KindNetType key:1 enabled:NO]];
	[list addObject:[self hd2Row:@"NET_TWO" cell:@"PSTitleValueCell" kind:KindNetType key:2 enabled:NO]];
}
- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [super tableView:table cellForRowAtIndexPath:path];
	PSSpecifier *row = [self specifierAtIndex:[self indexForIndexPath:path]];
	BOOL tick = [[row propertyForKey:KIND] intValue] == KindNetType && [[row propertyForKey:KEY] intValue] == 0;
	[cell setAccessoryType:tick ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone];
	[cell setSelectionStyle:UITableViewCellSelectionStyleNone];
	return cell;
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CELL_ACCESS"]];
}
@end
'''),
    (C, '	[list addObject:[self hd2Group:nil footer:[self hd2Text:TypeNote(_hd2HasNets, &_hd2Nets)]]];\n', '	[list addObject:[self hd2Group:nil footer:nil]];\n'),
    (C, '''	[list addObject:[self hd2List:@"CELL_ACCESS" kind:KindNetType key:0
	                       values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], [NSNumber numberWithInt:2], nil]
	                       titles:[NSArray arrayWithObjects:[self hd2Text:@"NET_AUTO"], [self hd2Text:@"NET_THREE"], [self hd2Text:@"NET_TWO"], nil] enabled:YES]];
''', '''	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CELL_ACCESS"] target:self set:NULL get:NULL detail:[HD2TypePage class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
'''),
    (C, '	case KindNetType: { long long t = Number(@"CellNetworkType"); return [NSNumber numberWithInt:t == 1 || t == 2 ? (int)t : 0]; }\n', ''),
    (C, 'else if (kind == KindNetType) Put(@"CellNetworkType", [value intValue]);\n\t', ''),
    (T, "    'NET_SET': (", """    'NET_CLOSED': ('Not available yet. The phone chooses 3G or 2G by itself.', '此功能尚未开放。手机会自行选择 3G 或 2G。', '此功能尚未開放。手機會自行選擇 3G 或 2G。',
                   'この設定はまだ使用できません。3G/2Gは自動で選択されます。'),
    'NET_SET': ("""),
]
