"""HTC HD2: a note for Calls (page Mobile Data), the two Cydia notes for add-ons that work inside apps, and the row Respring at the
end of Extras. Each shows only what the phone has: boot word leo_call_tap=1, the file /usr/lib/leo-tweaks.dylib, the library's notify state.
Nothing about the passcode here, in no version: it belongs to Apple's own page, General > Passcode Lock (the owner, 28 Dec, 18:25).
The pages B60F7F5D and 40D87EE3 were built before that and still have the note."""
from pathlib import Path

FOLDER = str(Path(__file__).resolve().parent / 'words')
FILES = ('HD2WordsPage.inc', 'words_texts.py')
INC_FILES = ('HD2WordsPage.inc',)
C_FILES = ()
M, C, X = 'HD2SettingsController.m', 'HD2CellPage.inc', 'HD2ExtrasPage.inc'
EDITS = [
    (M, '#include "HD2CellPage.inc"\n', '#include "HD2WordsPage.inc"\n#include "HD2CellPage.inc"\n'),
    (M, '[NSString stringWithUTF8String:hd2s_cydia_note(&cydia)]', 'AddonNote(hd2s_cydia_note(&cydia))'),
    (C, '	if (radio) [self hd2FillRadio:list];\n', '	if (radio) [self hd2FillRadio:list];\n	[list addObject:[self hd2Group:@"CALLS" footer:[self hd2Text:CallsNote()]]];\n'),
    (X, 'kind:KindExtra key:ExtraLyrics enabled:runs]];\n	}\n}\n', '''kind:KindExtra key:ExtraLyrics enabled:runs]];
	}
	int respring = RespringReady();
	if (respring) {
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[self hd2Button:@"RESPRING" action:@selector(hd2Respring:) enabled:respring == 2]];
	}
}
- (void)hd2Respring:(PSSpecifier *)row { (void)row; if (RespringReady() == 2) [HD2RespringAsk ask]; }
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from words_texts import WORDS  # noqa: E402\nassert not set(WORDS) & set(NEW)\nNEW.update(WORDS)\nLANGUAGES = ('English', "),
]
