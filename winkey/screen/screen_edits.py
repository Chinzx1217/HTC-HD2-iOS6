r"""Page HTC HD2 > Windows Key: "Wake Screen", "Turn Screen Off" (it was "Lock"), "Turn Screen On and Off". For make.py build, after page_edits.py.
The two new ones are there only while the library in SpringBoard says it knows them (notify state); with the old library the page is as before."""
import os

M = 'HD2SettingsController.m'
FILES, C_FILES, INC_FILES, FOLDER = (), (), (), os.path.dirname(os.path.abspath(__file__))
TEXTS = {
    'WIN_WAKES': ('Wake Screen', '点亮屏幕', '點亮螢幕', '画面を点灯'),
    'WIN_DARKENS': ('Turn Screen Off', '关闭屏幕', '關閉螢幕', '画面を消灯'),
    'WIN_BOTH': ('Turn Screen On and Off', '点亮和关闭屏幕', '點亮和關閉螢幕', '画面の点灯と消灯'),
    'WIN_SCREEN_NOTE': ('The screen functions work there too. Wake Screen only works when the screen is off, Turn Screen Off only when it is on.',
                        '屏幕功能在那里也可用。“点亮屏幕”只在屏幕关闭时有效，“关闭屏幕”只在屏幕亮着时有效。',
                        '螢幕功能在那裡也可用。「點亮螢幕」只在螢幕關閉時有效，「關閉螢幕」只在螢幕亮著時有效。',
                        '画面の機能はロック画面でも使えます。「画面を点灯」は画面が消えているとき、「画面を消灯」は点いているときだけ働きます。'),
}
OLD_LIST = """	NSArray *titles = [NSArray arrayWithObjects:[self hd2Text:@"WIN_NOTHING"], [self hd2Text:@"WIN_SHOT"], [self hd2Text:@"WIN_TORCH"], [self hd2Text:@"WIN_SILENT"],
	                   [self hd2Text:@"WIN_LOCKS"], [self hd2Text:@"WIN_VOICE"], [self hd2Text:@"WIN_PHOTO"], [self hd2Text:@"WIN_OPENS"],
	                   _hd2HomeVoice ? [self hd2Text:@"HOME_VOICE"] : nil, nil];
	for (int i = WIN_NONE; i < (_hd2HomeVoice ? WIN_END : WIN_VOICE_CONTROL); ++i) [values addObject:[NSNumber numberWithInt:i]];
"""
NEW_LIST = """	NSMutableArray *titles = [NSMutableArray array];
	const BOOL screen = WindowsScreenThere();
	const struct { int action; NSString *text; } all[] = {
		{ WIN_NONE, @"WIN_NOTHING" }, { WIN_SCREENSHOT, @"WIN_SHOT" }, { WIN_FLASHLIGHT, @"WIN_TORCH" }, { WIN_MUTE, @"WIN_SILENT" },
		{ WIN_WAKE, @"WIN_WAKES" }, { WIN_LOCK, screen ? @"WIN_DARKENS" : @"WIN_LOCKS" }, { WIN_SCREEN, @"WIN_BOTH" },
		{ WIN_MEMOS, @"WIN_VOICE" }, { WIN_CAMERA, @"WIN_PHOTO" }, { WIN_APP, @"WIN_OPENS" }, { WIN_VOICE_CONTROL, @"HOME_VOICE" } };
	for (unsigned i = 0; i < sizeof all / sizeof all[0]; ++i) {
		if (all[i].action != WIN_NONE && ![self hd2Can:all[i].action]) continue;
		[values addObject:[NSNumber numberWithInt:all[i].action]];
		[titles addObject:[self hd2Text:all[i].text]];
	}
"""
EDITS = [
    (M, '@implementation HD2WindowsController\n', """/* the library in SpringBoard knows WIN_WAKE and WIN_SCREEN */
static BOOL WindowsScreenThere(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check(SCREEN_NOTIFY, &token)) { token = -1; return NO; }
	return !notify_get_state(token, &state) && state == 1;
}

@implementation HD2WindowsController

- (BOOL)hd2Can:(long long)action {
	if (action == WIN_VOICE_CONTROL) return _hd2HomeVoice;
	if (action == WIN_WAKE || action == WIN_SCREEN) return WindowsScreenThere();
	return action > WIN_NONE && action < WIN_END;
}
"""),
    (M, 'return n > WIN_NONE && n < (_hd2HomeVoice ? WIN_END : WIN_VOICE_CONTROL) ? (int)n : WIN_NONE;', 'return [self hd2Can:n] ? (int)n : WIN_NONE;'),
    (M, OLD_LIST, NEW_LIST),
    (M, '@"WIN_NOTE_VOICE" : @"WIN_NOTE"];\n', '@"WIN_NOTE_VOICE" : @"WIN_NOTE"];\n\tif (screen) note = [NSString stringWithFormat:@"%@\\n%@", note, [self hd2Text:@"WIN_SCREEN_NOTE"]];\n'),
    ('winkey_choice.h', 'WIN_VOICE_CONTROL, WIN_END };', 'WIN_VOICE_CONTROL,\n       WIN_WAKE, WIN_SCREEN, WIN_END };\n#define SCREEN_NOTIFY "org.htcleo.hd2settings.winscreen"'),
    ('texts.py', "LANGUAGES = ('English', ", 'NEW.update(%r)\nLANGUAGES = (\'English\', ' % TEXTS),
]
