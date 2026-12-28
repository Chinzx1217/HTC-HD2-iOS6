"""HTC HD2 -> Extras, page 8, only written (28 Dec 2026), NOT compiled: Seconds on Lock Screen (LockSeconds) and Screen-Off Animation (LockAnimation: 0 Original, 1 Android 4.4, AOSP's ElectronBeam)
while the state of EXTRAS_READY has bit 0x200 (web, lib8); App Switcher (AppSwitcher: 0 Original, 1 Previews) while it has bit 0x400. Agreed with web;
lib8 does not set it, only a build that links switcher.c. All three are off until chosen. Moving the GPS switch also posts EXTRAS_CHANGED, for the location arrow.
For make_sim.py after battery_edits.py and nettype_edits.py. page8_texts.py holds the texts."""
import os

FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
X, M, T = 'HD2ExtrasPage.inc', 'HD2SettingsController.m', 'extra_texts.py'
SWITCHER_BIT = '0x400'
_g = {}
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'page8_texts.py'), encoding='utf-8') as _f:
    exec(_f.read(), _g)
_new = ''.join('    %r: %r,\n' % kv for kv in _g['PAGE8'].items())
_style = "    'EXTRA_STYLE': ("


def _choice(name, key, *titles):
    return '''[list addObject:[self hd2List:@"%s" kind:KindExtra key:%s values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], nil]
		                       titles:[NSArray arrayWithObjects:[self hd2Text:@"%s"], [self hd2Text:@"%s"], nil] enabled:runs]];
''' % (name, key, *titles)


_lyrics = '	if (ExtrasLyrics()) {\n		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_LYRICS_NOTE"]]];\n'
_gps = 'Put(@"Gps", hd2s_gps_next(Number(@"Gps"), &_hd2Gps, [value boolValue]));'
EDITS = [
    (X, 'ExtraIsland, ExtraName,', 'ExtraIsland, ExtraLockSeconds, ExtraLockLook, ExtraSwitcher, ExtraName,'),
    (X, '@"Island", @X_NAME,', '@"Island", @"LockSeconds", @"LockAnimation", @"AppSwitcher", @X_NAME,'),
    (X, _lyrics, '	if (ExtrasState() & ' + SWITCHER_BIT + ') {\n		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"EXTRA_SWITCHER_NOTE"]]];\n		'
     + _choice('EXTRA_SWITCHER', 'ExtraSwitcher', 'EXTRA_SWITCHER_OLD', 'EXTRA_SWITCHER_CARDS') + '	}\n'
     '	if (ExtrasState() & 0x200) {\n		[list addObject:[self hd2Group:nil footer:nil]];\n'
     '		[list addObject:[self hd2Switch:@"EXTRA_LOCK_SECONDS" kind:KindExtra key:ExtraLockSeconds enabled:runs]];\n		'
     + _choice('EXTRA_LOCK_ANIMATION', 'ExtraLockLook', 'EXTRA_LOCK_ANIMATION_OLD', 'EXTRA_LOCK_ANIMATION_TV') + '	}\n' + _lyrics),
    (M, _gps, '{ ' + _gps + ' CFPreferencesAppSynchronize(HD2S_DOMAIN); (void)notify_post(EXTRAS_CHANGED); }'),
    (T, _style, _new.lstrip() and _new + _style),
]
