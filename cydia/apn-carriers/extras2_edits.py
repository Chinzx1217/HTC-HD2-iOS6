"""HTC HD2 -> Extras, second version (four switches for the status bar, 20 page effects; old rows with an old library): the switches of home1228. For make_sim.py, after sim_edits.py. extras2\\extras_choice.h has to be the file of home1228\\src."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
FOLDER = str(HERE / 'extras2')
FILES = ('HD2ExtrasPage.inc', 'extra_texts.py', 'extras_choice.h')
INC_FILES = ('HD2ExtrasPage.inc',)
C_FILES = ()
OWNER = HERE.parents[1] / 'home1228' / 'src' / 'extras_choice.h'
assert (HERE / 'extras2' / 'extras_choice.h').read_bytes().replace(b'\r', b'') == OWNER.read_bytes().replace(b'\r', b''), 'extras_choice.h is not that of home1228'
M = 'HD2SettingsController.m'
EDITS = [
    (M, '#include "HD2CydiaPage.inc"\n', '#include "HD2CydiaPage.inc"\n#include "HD2ExtrasPage.inc"\n'),
    (M, '	if (HD2CameraThere()) {\n', '''	if (ExtrasThere()) {
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"EXTRA_TITLE"] target:self set:NULL get:NULL detail:[HD2ExtrasController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	if (HD2CameraThere()) {
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from extra_texts import EXTRA  # noqa: E402\nassert not set(EXTRA) & set(NEW)\nNEW.update(EXTRA)\nLANGUAGES = ('English', "),
]
