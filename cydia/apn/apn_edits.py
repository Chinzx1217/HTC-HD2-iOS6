"""The page "Mobile Data" also while the kernel offers no mobile data (leo_cell=0 or 1): then it only stores the switch and the APN, in the
preferences file, and gives no order to the kernel. Username and password too (CellUser, which leo-cell reads, and CellPassword, which it does not
read yet), and the rows MMS and Internet Tethering of Apple's page, which nothing reads yet. "Reset Settings" empties all rows, not the switch. While the kernel offers mobile data the page is as before. For make.py build, after page_edits.py."""
import os

M, P = 'HD2SettingsController.m', 'HD2CellPage.inc'
FILES, C_FILES, INC_FILES, FOLDER = ('apn_texts.py',), (), (), os.path.dirname(os.path.abspath(__file__)) + r'\panel'
GONE = ('[self hd2Row:@"CELL_TITLE"',)      # the plain line "not yet" is now the row that opens the page
LINK = """		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CELL_TITLE"] target:self set:NULL get:NULL detail:[HD2CellController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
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
    (P, """	if (!_hd2HasCell) return;
	BOOL data = (_hd2Cell.have & LEO_CELL_CAN_DATA) != 0;
""", """	BOOL data = _hd2HasCell && (_hd2Cell.have & LEO_CELL_CAN_DATA) != 0;
	if (!data) {                                   /* only stored, no order to the kernel */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CELL_STORED"]]];
		[list addObject:[self hd2Switch:@"CELL_TITLE" kind:KindCell key:CellData enabled:YES]];
		[list addObject:[self hd2Group:@"CELL_STORED_TITLE" footer:[self hd2Text:@"CELL_STORED_NOTE"]]];
		[list addObject:[self hd2Field:@"CELL_APN" key:CellApn hint:nil]];
		[list addObject:[self hd2Field:@"CELL_USERNAME" key:CellUser hint:nil]];
		[list addObject:[self hd2Field:@"CELL_PASSWORD" key:CellPassword hint:nil]];
		[list addObject:[self hd2Group:@"MMS_NAME" footer:nil]];
		[list addObject:[self hd2Field:@"CELL_APN" key:MmsApn hint:nil]];
		[list addObject:[self hd2Field:@"CELL_USERNAME" key:MmsUser hint:nil]];
		[list addObject:[self hd2Field:@"CELL_PASSWORD" key:MmsPassword hint:nil]];
		[list addObject:[self hd2Field:@"MMS_CENTER" key:MmsCenter hint:nil]];
		[list addObject:[self hd2Field:@"MMS_PROXY" key:MmsProxy hint:nil]];
		[list addObject:[self hd2Field:@"MMS_MAX_MESSAGE_SIZE" key:MmsMaxSize hint:nil]];
		[list addObject:[self hd2Field:@"MMS_UA_PROF_URL" key:MmsUaProf hint:nil]];
		[list addObject:[self hd2Group:@"TETHERING_NAME" footer:[self hd2Text:@"TETHERING_NOTE"]]];
		[list addObject:[self hd2Field:@"CELL_APN" key:TetherApn hint:nil]];
		[list addObject:[self hd2Field:@"CELL_USERNAME" key:TetherUser hint:nil]];
		[list addObject:[self hd2Field:@"CELL_PASSWORD" key:TetherPassword hint:nil]];
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[self hd2Button:@"RESET_SETTINGS" action:@selector(hd2ResetAsk:) enabled:YES]];
		return;
	}
"""),
    (P, 'CellUser, CellPassword };', 'CellUser, CellPassword, MmsApn, MmsUser, MmsPassword, MmsCenter, MmsProxy, MmsMaxSize, MmsUaProf, TetherApn, TetherUser, TetherPassword, CellEnd };'),
    (P, '@"CellApn", @"CellUser" };', '@"CellApn", @"CellUser", @"CellPassword", @"MmsApn", @"MmsUser", @"MmsPassword", @"MmsCenter", @"MmsProxy",\n'
        '\t@"MmsMaxSize", @"MmsUaProf", @"TetherApn", @"TetherUser", @"TetherPassword" };\n'
        """static BOOL Wide(int key) { return key == MmsCenter || key == MmsProxy || key == MmsUaProf; }
/* an address or a number: every visible ASCII character, or digits only */
static BOOL WideText(const char *in, char *out, size_t size, BOOL digits) {
	size_t n = 0;
	while (*in == ' ') ++in;
	for (; *in; ++in) {
		if (*in == ' ' && !in[strspn(in, " ")]) break;
		if (*in < 0x21 || *in > 0x7e || (digits && (*in < '0' || *in > '9')) || n + 1 >= size) return NO;
		out[n++] = *in;
	}
	out[n] = 0;
	return YES;
}"""),
    (P, '@interface HD2CellController : HD2Page <UIAlertViewDelegate> {', '@interface HD2CellController : HD2Page <UIAlertViewDelegate, UIActionSheetDelegate> {\n\tUIActionSheet *_hd2Reset;'),
    (P, 'char text[LEO_CELL_APN_MAX];', 'char text[256];'),
    (P, 'BOOL good = hd2s_cell_text(typed ? typed : "", text, key == CellApn ? LEO_CELL_APN_MAX : LEO_CELL_LOGIN_MAX);',
        'BOOL number = key == MmsMaxSize, good = number || Wide(key) ? WideText(typed ? typed : "", text, number ? 11 : sizeof text, number)\n'
        '\t\t\t: hd2s_cell_text(typed ? typed : "", text, key == CellApn || key == MmsApn || key == TetherApn ? LEO_CELL_APN_MAX : LEO_CELL_LOGIN_MAX);'),
    (P, 'message:[self hd2Text:@"CELL_LETTERS"]', 'message:[self hd2Text:number ? @"MMS_DIGITS" : Wide(key) ? @"MMS_NO_SPACES" : @"CELL_LETTERS"]'),
    (P, 'key == CellPassword ? @"PSSecureEditTextCell"', 'key == CellPassword || key == MmsPassword || key == TetherPassword ? @"PSSecureEditTextCell"'),
    (P, 'setKeyboardType:UIKeyboardTypeASCIICapable', 'setKeyboardType:key == MmsMaxSize ? UIKeyboardTypeNumbersAndPunctuation : Wide(key) ? UIKeyboardTypeURL : UIKeyboardTypeASCIICapable'),
    (P, '- (void)hd2CellReset:(PSSpecifier *)row {', """- (void)hd2ResetAsk:(PSSpecifier *)row {
	(void)row;
	if (_hd2Reset) return;
	[[self view] endEditing:YES];                  /* a text still being typed is stored now, not after the reset */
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
	for (int key = CellApn; key < CellEnd; ++key) CFPreferencesSetAppValue((CFStringRef)cellNames[key], NULL, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[self hd2Soon];                                /* the rows follow */
}
- (void)hd2CellReset:(PSSpecifier *)row {"""),
    (P, '\t[_hd2Question setDelegate:nil];\n\t[_hd2Question release];\n', '\t[_hd2Question setDelegate:nil];\n\t[_hd2Question release];\n\t[_hd2Reset setDelegate:nil];\n\t[_hd2Reset release];\n'),
    (P, 'return key == CellPassword ? @"" :', 'return key == CellPassword && _hd2HasCell && (_hd2Cell.have & LEO_CELL_CAN_DATA) ? @"" :'),
    (P, 'if (good && key == CellPassword) good', 'if (good && key == CellPassword && _hd2HasCell && (_hd2Cell.have & LEO_CELL_CAN_DATA)) good'),
    (P, '\t[row setPlaceholder:[self hd2Text:hint]];\n', '\tif (hint) [row setPlaceholder:[self hd2Text:hint]];\n'),
    ('texts.py', "LANGUAGES = ('English', ", "from apn_texts import APN  # noqa: E402\nassert not set(APN) & set(NEW)\nNEW.update(APN)\nLANGUAGES = ('English', "),
]
