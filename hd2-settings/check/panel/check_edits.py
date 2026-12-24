""""Hardware Check" on the page, applied after risky_edits.py: {file: [(old, new)]}, each old text exactly once.
Also as in the drawing: GPU, Fast Drawing, Faster Picture and Faster Touch stand together under "Test Features"."""
GRAPHICS = '''	[list addObject:[self hd2Group:@"GRAPHICS" footer:note]];
	[list addObject:[self hd2Switch:@"GPU" kind:KindRisky key:LEO_R_GPU enabled:[self hd2Has:LEO_HD2_GPU]]];
	[list addObject:[self hd2Switch:@"SPEED" kind:KindRisky key:LEO_R_SPEED enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU]]];

'''
SMOOTHER = '		if ([self hd2Tests:LEO_T_PICTURE]) [list addObject:[self hd2Switch:@"SMOOTHER" kind:KindTest key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS]];\n'
TOUCH = '		if (touch) [list addObject:[self hd2Switch:@"FAST_TOUCH" kind:KindRisky key:LEO_R_TOUCH enabled:YES]];\n'
TESTS = '''	if ([self hd2Tests:LEO_T_STANDBY] || [self hd2Tests:LEO_T_FAST] || [self hd2Tests:LEO_T_PICTURE] || touch) {
		[list addObject:[self hd2Group:@"TESTS" footer:[self hd2Text:@"TEST_NOTE"]]];
'''
EDITS = {
    'HD2SettingsController.m': [
        ('@implementation HD2SettingsController\n', '#include "HD2CheckPages.inc"\n\n@implementation HD2SettingsController\n'),
        (GRAPHICS, ''),
        (SMOOTHER + TOUCH, ''),
        (TESTS, '''	{
		[list addObject:[self hd2Group:@"TESTS" footer:[NSString stringWithFormat:@"%@\\n%@", [self hd2Text:@"TEST_NOTE"], note]]];
		[list addObject:[self hd2Switch:@"GPU" kind:KindRisky key:LEO_R_GPU enabled:[self hd2Has:LEO_HD2_GPU]]];
		[list addObject:[self hd2Switch:@"SPEED" kind:KindRisky key:LEO_R_SPEED enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU]]];
''' + SMOOTHER + TOUCH),
        ('	[list addObject:[self hd2Group:@"STATUS" footer:', '''	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];
	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"HC_TITLE"] target:self set:NULL get:NULL detail:[HD2CheckController class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	[list addObject:[self hd2Group:@"STATUS" footer:'''),
    ],
    'texts.py': [("LANGUAGES = ('English', 'zh_CN', 'zh_TW', 'Japanese')\n", '''from check_texts import CHECK  # noqa: E402
assert not set(CHECK) & set(NEW)
NEW.update(CHECK)
LANGUAGES = ('English', 'zh_CN', 'zh_TW', 'Japanese')
''')],
}
