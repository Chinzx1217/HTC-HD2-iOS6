"""Add the carrier list to the existing Mobile Data page."""
from pathlib import Path

FOLDER = str(Path(__file__).parent / 'panel')
FILES = ('HD2CarrierPage.inc', 'carrier_texts.py', 'leo_cell_nets.h')
INC_FILES = ('HD2CarrierPage.inc',)
C_FILES = ()
EDITS = [
    ('HD2CellPage.inc', '#include "HD2ApnPage.inc"', '#include "HD2ApnPage.inc"\n#include "HD2CarrierPage.inc"'),
    ('HD2CellPage.inc', 'NSArray *all = Profiles(&used);\n\t[list addObject:', '''NSArray *all = Profiles(&used);
    [list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CARRIERS"] target:self set:NULL get:NULL detail:[HD2CarrierPage class] cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
    [list addObject:'''),
    ('texts.py', "LANGUAGES = ('English', ", "from carrier_texts import CARRIERS\nassert not set(CARRIERS) & set(NEW)\nNEW.update(CARRIERS)\nLANGUAGES = ('English', "),
]
