"""HTC HD2 -> Extras: the HTC flip clock of the helper "web" (htc-clock\\src): one switch, off by default, and while it is on the row Widget Settings. For make_sim.py, after
extras2_edits.py and next_edits.py, with HD2_PAGE=apn-next4 or another new folder. The page CE4A49E3 (..\\apn-next3) is made without this module and stays."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
FOLDER = str(HERE / 'clock')
FILES = ('HD2ClockPage.inc', 'clock_texts.py', 'clock_choice.h')
INC_FILES = ('HD2ClockPage.inc',)
C_FILES = ()
OWNER = HERE.parents[1] / 'htc-clock' / 'src' / 'clock_choice.h'
assert (HERE / 'clock' / 'clock_choice.h').read_bytes().replace(b'\r', b'') == OWNER.read_bytes().replace(b'\r', b''), 'clock_choice.h is not that of htc-clock'
M, X = 'HD2SettingsController.m', 'HD2ExtrasPage.inc'
EDITS = [
    (M, '#include "HD2ExtrasPage.inc"\n', '#include "HD2ClockPage.inc"\n#include "HD2ExtrasPage.inc"\n'),
    (X, 'ExtraLyrics, ExtraName,', 'ExtraLyrics, ExtraClock, ExtraName,'),
    (X, '@X_LYRICS, @X_NAME,', '@X_LYRICS, @X_CLOCK, @X_NAME,'),
    (X, '	if (ExtrasLyrics()) {\n', '''	uint64_t clock = ClockState();
	if (clock) {
		BOOL on = Number(@X_CLOCK) == 1;
		[list addObject:[self hd2Group:nil footer:on && clock == 2 ? [self hd2Text:@"CLOCK_NO_ROOM"] : on ? nil : [self hd2Text:@"CLOCK_NOTE"]]];
		[list addObject:[self hd2Switch:@"CLOCK_ON" kind:KindExtra key:ExtraClock enabled:runs]];
		if (on) {
			PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CLOCK_SETTINGS"] target:self set:NULL get:NULL detail:[HD2ClockController class]
			                                                   cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil];
			if (!runs) [row setProperty:[NSNumber numberWithBool:NO] forKey:ENABLED];
			[list addObject:row];
		}
	}
	if (ExtrasLyrics()) {
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from clock_texts import CLOCK  # noqa: E402\nassert not set(CLOCK) & set(NEW)\nNEW.update(CLOCK)\nLANGUAGES = ('English', "),
]
