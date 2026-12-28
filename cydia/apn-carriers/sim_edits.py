"""Mobile Data: the switch "Start SIM Automatically", 2G / 3G with what the modem said, the carrier list and "Refused by the Network".
In place of carrier_edits.py (do not give both). For make.py build, after apn_edits.py. sim\\leo_cell_nets.h has to be the file of cell\\auto\\v2."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
FOLDER = str(HERE / 'sim')
FILES = ('HD2SimPage.inc', 'sim_texts.py', 'leo_cell_nets.h')
INC_FILES = ('HD2SimPage.inc',)
C_FILES = ()
KERNEL = HERE.parents[1] / 'cell' / 'auto' / 'v2' / 'leo_cell_nets.h'
assert (HERE / 'sim' / 'leo_cell_nets.h').read_bytes().replace(b'\r', b'') == KERNEL.read_bytes().replace(b'\r', b''), 'leo_cell_nets.h is not that of cell\\auto\\v2'
P = 'HD2CellPage.inc'
EDITS = [
    (P, '#include "HD2ApnPage.inc"\n', '#include "HD2ApnPage.inc"\n#include "HD2SimPage.inc"\n'),
    (P, '	BOOL _hd2HasCell;\n', '	BOOL _hd2HasCell, _hd2HasNets;\n	struct leo_cell_nets _hd2Nets;\n'),
    (P, '	_hd2HasCell = AskCell(&_hd2Cell);\n', '	_hd2HasCell = AskCell(&_hd2Cell);\n	_hd2HasNets = AskNets(&_hd2Nets);\n'),
    (P, '	case KindNetType: {', '	case KindStart: return [NSNumber numberWithBool:StartShown()];\n	case KindNetType: {'),
    (P, '	if (kind == KindNetType) Put(', '	if (kind == KindStart) Put(@"CellStart", [value boolValue]);\n	else if (kind == KindNetType) Put('),
    # the file first: leo-cell reads it at the next start of the phone. Then the kernel, at once; if it does not take the order, leo-cell gives it again
    (P, '	CFPreferencesAppSynchronize(HD2S_DOMAIN);\n	[row setProperty:[self hd2Now:row] forKey:SHOWN];\n',
     '	CFPreferencesAppSynchronize(HD2S_DOMAIN);\n	if (kind == KindStart) {\n		(void)NetsOrder(LEO_NETS_START, nil, 0, [value boolValue]);\n		[self hd2Read];\n	}\n'
     '	[row setProperty:[self hd2Now:row] forKey:SHOWN];\n'),
    (P, '- (void)hd2FillRadio:(NSMutableArray *)list {\n', '''/* switched off, or not ready yet: the modem's AT channel is not open, and neither the radio nor the test would do anything */
- (BOOL)hd2Started { return !_hd2HasNets || _hd2Nets.start == LEO_START_NOT_HERE || _hd2Nets.start == LEO_START_DONE; }
- (void)hd2FillStart:(NSMutableArray *)list {
	[list addObject:[self hd2Group:nil footer:[self hd2Text:StartNote(_hd2HasNets, &_hd2Nets)]]];
	[list addObject:[self hd2Switch:@"START_SIM" kind:KindStart key:0 enabled:YES]];
}
- (void)hd2FillRadio:(NSMutableArray *)list {
'''),
    (P, 'enabled:!_hd2Cell.plane || n == CELL_R_ON', 'enabled:(!_hd2Cell.plane && [self hd2Started]) || n == CELL_R_ON'),
    (P, 'enabled:!_hd2Cell.testing]];', 'enabled:!_hd2Cell.testing && [self hd2Started]]];'),
    (P, '	if (!data) {                                   /* only stored, no order to the kernel */\n',
     '	[self hd2FillStart:list];\n	if (!data) {                                   /* only stored, no order to the kernel */\n'),
    (P, '	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"NET_NOTE"]]];\n', '''	[list addObject:[self hd2Group:nil footer:[self hd2Text:TypeNote(_hd2HasNets, &_hd2Nets)]]];
	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CARRIERS"] target:self set:NULL get:NULL detail:[HD2CarrierPage class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
'''),
    ('HD2ApnPage.inc', 'which leo-cell reads (the password not yet)', 'which leo-cell reads'),
    ('texts.py', "LANGUAGES = ('English', ", "from sim_texts import AGAIN, SIM  # noqa: E402\nassert set(SIM) & set(NEW) == AGAIN\nNEW.update(SIM)\nLANGUAGES = ('English', "),
]
