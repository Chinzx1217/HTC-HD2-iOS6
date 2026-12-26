"""The edits of the page "HTC HD2" for the switch "Show Cydia", in the form of hd2-settings\\common2-songs\\make.py: (file, old, new), each old text exactly once.
Another agent's page can take them as they are: EDITS, the files of FILES (folder panel), kind 75, C_FILES for the compiler, INC_FILES for the texts."""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
M = 'HD2SettingsController.m'
FILES = ('hd2s_cydia.c', 'hd2s_cydia.h', 'HD2CydiaPage.inc', 'cydia_texts.py')
C_FILES, INC_FILES, FOLDER = ('hd2s_cydia.c',), ('HD2CydiaPage.inc',), HERE + r'\panel'
EDITS = [
    (M, '#include <unistd.h>\n', '#include <unistd.h>\n#include <errno.h>\n'),
    (M, '#include "HD2CheckPages.inc"\n', '#include "HD2CheckPages.inc"\n#include "HD2CydiaPage.inc"\n'),
    (M, 'root.f_bavail, &_hd2Storage);\n', 'root.f_bavail, &_hd2Storage);\n\tReadCydia(_hd2HasStorage && _hd2Storage.on);\n'),
    (M, '\tcase KindNotYet: return', '\tcase KindCydia: return [NSNumber numberWithBool:cydia.storage && cydia.app && CydiaShown()];\n\tcase KindNotYet: return'),
    (M, '\tif (kind == KindFlicker) {\n', """	if (kind == KindCydia) {
		if (!hd2s_cydia_ready(&cydia) || CydiaShown() == [value boolValue]) return;
		[HD2CydiaAsk run:[value boolValue] ? @"show" : @"hide"];
		[row setProperty:value forKey:SHOWN];
		[self hd2Soon];
		return;
	}
	if (kind == KindFlicker) {
"""),
    (M, '\t[list addObject:[self hd2Row:@"STORE" cell:@"PSTitleValueCell" kind:KindStorage key:0 enabled:YES]];\n',
     """	[list addObject:[self hd2Row:@"STORE" cell:@"PSTitleValueCell" kind:KindStorage key:0 enabled:YES]];
	[list addObject:[self hd2Group:nil footer:[self hd2Text:[NSString stringWithUTF8String:hd2s_cydia_note(&cydia)]]]];
	[list addObject:[self hd2Switch:@"CYDIA_SHOW" kind:KindCydia key:0 enabled:hd2s_cydia_ready(&cydia)]];
	if (cydia.waits && hd2s_cydia_ready(&cydia)) [list addObject:[self hd2Button:@"CYDIA_RESTART" action:@selector(hd2CydiaRestart:) enabled:YES]];
"""),
    (M, '- (void)hd2Turn:(PSSpecifier *)row {\n', """- (void)hd2CydiaRestart:(PSSpecifier *)row {
	(void)row;
	[HD2CydiaAsk ask:CydiaShown()];
}
- (void)hd2Turn:(PSSpecifier *)row {
"""),
    ('texts.py', "LANGUAGES = ('English', ", "from cydia_texts import CYDIA  # noqa: E402\nassert not set(CYDIA) & set(NEW)\nNEW.update(CYDIA)\nLANGUAGES = ('English', "),
]
