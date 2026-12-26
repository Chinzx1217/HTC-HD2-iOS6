"""The page "Mobile Data" also while the kernel offers no mobile data (leo_cell=0 or 1): then it only stores the switch and the APN, in the
preferences file, and gives no order to the kernel. With leo_cell=2 the page is as before. For make.py build, after page_edits.py."""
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
		[list addObject:[self hd2Group:@"CELL_POINT" footer:[self hd2Text:@"CELL_STORED_APN"]]];
		[list addObject:[self hd2Field:@"CELL_APN" key:CellApn hint:@"CELL_APN_HINT"]];
		return;
	}
"""),
    ('texts.py', "LANGUAGES = ('English', ", "from apn_texts import APN  # noqa: E402\nassert not set(APN) & set(NEW)\nNEW.update(APN)\nLANGUAGES = ('English', "),
]
