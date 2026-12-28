"""HTC HD2 -> Windows Key: separate choices "When the Screen Is On" and "When the Screen Is Off" (wish of the owner, 28 Dec 2026), each for a press and for press and hold.
On: WinShort, WinLong as before. Off: WinOffShort, WinOffLong; not there = what the key does today, the value of WinShort / WinLong. Off can only be None, Wake Screen,
Flashlight or Mute: nothing opens past the lock or a passcode. Shown only while the library sets org.htcleo.hd2settings.winoff to 1 (web, after lib8); without it the page of
before. The first change of a choice for "on" writes down what "off" does until then, so the one never moves the other. For make_sim.py after page8_edits.py. NOT compiled."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
M, T = 'HD2SettingsController.m', 'texts.py'
EDITS = [
    (M, 'enum { WinShort, WinLong, WinShortApp, WinLongApp };\nstatic NSString *const windowsNames[] = { @"WinShort", @"WinLong", @"WinShortApp", @"WinLongApp" };\n',
     '''enum { WinShort, WinLong, WinShortApp, WinLongApp, WinOffShort, WinOffLong };
static NSString *const windowsNames[] = { @"WinShort", @"WinLong", @"WinShortApp", @"WinLongApp", @"WinOffShort", @"WinOffLong" };
/* the library in SpringBoard has choices of their own for the dark screen */
static BOOL WindowsOffThere(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check("org.htcleo.hd2settings.winoff", &token)) { token = -1; return NO; }
	return !notify_get_state(token, &state) && state == 1;
}
/* what the key does with the screen off; nobody has chosen = as before, one choice for both */
static int WindowsOff(int key) {
	long long n = Number(windowsNames[key]);
	if (n == Off) n = Number(windowsNames[key - WinOffShort]);
	if (n == WIN_SCREEN) return WIN_WAKE;
	return n == WIN_FLASHLIGHT || n == WIN_MUTE || n == WIN_WAKE ? (int)n : WIN_NONE;
}
'''),
    (M, '''	long long n = Number(windowsNames[key]);
	return [self hd2Can:n] ? (int)n : WIN_NONE;
''', '''	if (key >= WinOffShort) return WindowsOff(key);
	long long n = Number(windowsNames[key]);
	if (WindowsOffThere()) n = n == WIN_SCREEN ? WIN_LOCK : n == WIN_WAKE ? WIN_NONE : n;      /* the part of it that a lit screen has */
	return [self hd2Can:n] ? (int)n : WIN_NONE;
'''),
    (M, 'if (key < WinShortApp) return [NSNumber numberWithInt:[self hd2Action:key]];', 'if (key < WinShortApp || key >= WinOffShort) return [NSNumber numberWithInt:[self hd2Action:key]];'),
    (M, '	CFPreferencesSetAppValue((CFStringRef)windowsNames[[[row propertyForKey:KEY] intValue]], (CFPropertyListRef)value, HD2S_DOMAIN);\n',
     '''	int which = [[row propertyForKey:KEY] intValue];
	if (which < WinShortApp && WindowsOffThere() && Number(windowsNames[which + WinOffShort]) == Off)
		Put(windowsNames[which + WinOffShort], WindowsOff(which + WinOffShort));                 /* the dark screen keeps what it did */
	CFPreferencesSetAppValue((CFStringRef)windowsNames[which], (CFPropertyListRef)value, HD2S_DOMAIN);
'''),
    (M, '''- (void)hd2Fill:(NSMutableArray *)list {
	NSMutableArray *values = [NSMutableArray array];
	NSMutableArray *titles = [NSMutableArray array];
	const BOOL screen = WindowsScreenThere();
''', '''- (void)hd2Choice:(int)key actions:(const int *)actions texts:(NSString *const *)texts count:(int)count into:(NSMutableArray *)list {
	NSMutableArray *values = [NSMutableArray array], *titles = [NSMutableArray array];
	for (int i = 0; i < count; ++i) {
		if (actions[i] != WIN_NONE && ![self hd2Can:actions[i]]) continue;
		[values addObject:[NSNumber numberWithInt:actions[i]]];
		[titles addObject:[self hd2Text:texts[i]]];
	}
	[list addObject:[self hd2List:key == WinShort || key == WinOffShort ? @"WIN_PRESS" : @"WIN_HOLD" kind:KindWindows key:key values:values titles:titles enabled:YES]];
}
/* screen on and screen off, each with its own choices */
- (void)hd2FillBoth:(NSMutableArray *)list {
	static const int on[] = { WIN_NONE, WIN_SCREENSHOT, WIN_FLASHLIGHT, WIN_MUTE, WIN_LOCK, WIN_MEMOS, WIN_CAMERA, WIN_APP, WIN_VOICE_CONTROL }, off[] = { WIN_NONE, WIN_WAKE, WIN_FLASHLIGHT, WIN_MUTE };
	static NSString *const onTexts[] = { @"WIN_NOTHING", @"WIN_SHOT", @"WIN_TORCH", @"WIN_SILENT", @"WIN_DARKENS", @"WIN_VOICE", @"WIN_PHOTO", @"WIN_OPENS", @"HOME_VOICE" },
		*const offTexts[] = { @"WIN_NOTHING", @"WIN_WAKES", @"WIN_TORCH", @"WIN_SILENT" };
	BOOL torch = NO;
	NSString *note = [self hd2Text:_hd2HomeVoice ? @"WIN_NOTE_VOICE" : @"WIN_NOTE"];
	if ([self hd2Action:WinLong] || [self hd2Action:WinOffLong]) note = [NSString stringWithFormat:@"%@\\n%@", note, [self hd2Text:@"WIN_HOLD_NOTE"]];
	[list addObject:[self hd2Group:@"WIN_LIT" footer:note]];
	for (int key = WinShort; key <= WinLong; ++key) {
		[self hd2Choice:key actions:on texts:onTexts count:(int)(sizeof on / sizeof on[0]) into:list];
		torch |= [self hd2Action:key] == WIN_FLASHLIGHT;
		if ([self hd2Action:key] != WIN_APP) continue;
		[self hd2Apps];
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"WIN_APP_ROW"] target:self set:@selector(hd2Set:specifier:) get:@selector(hd2Get:)
		                                                  detail:[HD2AppsController class] cell:[PSTableCell cellTypeFromString:@"PSLinkListCell"] edit:Nil];
		[row setProperty:[NSNumber numberWithInt:KindWindows] forKey:KIND];
		[row setProperty:[NSNumber numberWithInt:key + WinShortApp] forKey:KEY];
		[row setValues:_hd2AppIds titles:_hd2AppTitles];
		[list addObject:row];
	}
	[list addObject:[self hd2Group:@"WIN_DARK" footer:[self hd2Text:@"WIN_DARK_NOTE"]]];
	for (int key = WinOffShort; key <= WinOffLong; ++key) {
		[self hd2Choice:key actions:off texts:offTexts count:(int)(sizeof off / sizeof off[0]) into:list];
		torch |= [self hd2Action:key] == WIN_FLASHLIGHT;
	}
	if (!torch || !TorchThere()) return;
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"TORCH_BRIGHT"] target:self set:NULL get:NULL detail:[HD2TorchController class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
}
- (void)hd2Fill:(NSMutableArray *)list {
	if (WindowsOffThere()) { [self hd2FillBoth:list]; return; }
	NSMutableArray *values = [NSMutableArray array];
	NSMutableArray *titles = [NSMutableArray array];
	const BOOL screen = WindowsScreenThere();
'''),
    (T, "    'WIN_ACTION': (", """    'WIN_LIT': ('When the Screen Is On', '屏幕亮着时', '螢幕亮著時', '画面が点いているとき'),
    'WIN_DARK': ('When the Screen Is Off', '屏幕关闭时', '螢幕關閉時', '画面が消えているとき'),
    'WIN_DARK_NOTE': ('With the screen off the key never opens an app or passes the lock. Choose None so that nothing happens in your pocket.',
                      '屏幕关闭时，按键不会打开 App，也不会绕过锁屏。选择“无”可避免在口袋里误触。', '螢幕關閉時，按鍵不會打開 App，也不會繞過鎖定畫面。選擇「無」可避免在口袋裡誤觸。',
                      '画面が消えているときは、App を開いたりロックを解除したりしません。「なし」にすると、ポケットの中で誤って動作しません。'),
    'WIN_ACTION': ("""),
]
