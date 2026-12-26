"""Edits for the page "HTC HD2" in the form of cydia\\switch\\page_edits.py: Windows Key, action Flashlight -> row "Brightness" -> slider and Done. Kind 80."""
import os

M = 'HD2SettingsController.m'
FILES, C_FILES, INC_FILES = ('HD2TorchPage.inc', 'torch_texts.py'), (), ('HD2TorchPage.inc',)
FOLDER = os.path.dirname(os.path.abspath(__file__))
EDITS = [
    (M, '@interface HD2WindowsController : HD2Page {\n', '#include "HD2TorchPage.inc"\n@interface HD2WindowsController : HD2Page {\n'),
    (M, '\t\tif ([self hd2Action:key] != WIN_APP) continue;\n', """		if ([self hd2Action:key] == WIN_FLASHLIGHT && TorchThere())
			[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"TORCH_BRIGHT"] target:self set:NULL get:NULL detail:[HD2TorchController class]
			                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
		if ([self hd2Action:key] != WIN_APP) continue;
"""),
    ('texts.py', "LANGUAGES = ('English', ", "from torch_texts import TORCH  # noqa: E402\nassert not set(TORCH) & set(NEW)\nNEW.update(TORCH)\nLANGUAGES = ('English', "),
]
