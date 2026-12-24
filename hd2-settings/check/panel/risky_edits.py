"""The risky switches on the page: {file: [(old, new)]} for b11\\made\\panel, each old text exactly once. No row moves; "Faster Touch" is new.
GPU and Fast Drawing are asked by number like the test features (daemon\\switches.c); their old yes/no values are taken out of the file."""
EDITS = {
    'hd2s_model.c': [('return "NOTE_CRASH";', 'return "NOTE_HELD";')],
    'HD2SettingsController.m': [
        ('#include "hd2s_gps.h"\n', '#include "hd2s_gps.h"\n#include "hd2s_risky.h"\n'),
        ('KindRam, KindGps = 12 };', 'KindRam, KindGps = 12, KindRisky = 14 };'),
        ('''	case LEO_HD2_GPU: return @"GPU";
	case LEO_HD2_SPEED: return @"Speed";
''', ''),
        ('static NSString *TestName(int key) { return [NSString stringWithFormat:@"Test%d", key]; }\n',
         '''static NSString *TestName(int key) {
	switch (key) {
	case LEO_R_GPU: return @"RiskGPU";
	case LEO_R_SPEED: return @"RiskSpeed";
	case LEO_R_TOUCH: return @"RiskTouch";
	}
	return [NSString stringWithFormat:@"Test%d", key];
}
'''),
        ('''	long long asked[LEO_T_END];
	for (int k = 1; k < LEO_T_END; ++k) asked[k - 1] = Number(TestName(k));
	asked[LEO_T_END - 1] = Number(@"Measure");
	unsigned next = hd2s_ask(asked, LEO_T_END, t, level);
''', '''	long long asked[LEO_R_END];
	asked[0] = Number(@"Measure");
	for (int k = 1; k < LEO_R_END; ++k) asked[k] = LEO_R_ALL >> k & 1 ? Number(TestName(k)) : Off;
	unsigned next = hd2s_ask(asked, LEO_R_END, t, level);
'''),
        ('''	BOOL _hd2HomeVoice;
}
- (void)hd2Read;
''', '''	BOOL _hd2HomeVoice;
	struct leo_check_state _hd2Check;
	BOOL _hd2HasCheck;
}
- (void)hd2Read;
'''),
        ('	_hd2HomeVoice = HomeVoiceThere();\n', '	_hd2HomeVoice = HomeVoiceThere();\n	_hd2HasCheck = Ask("kern.leocheck", &_hd2Check, sizeof _hd2Check, LEO_CHECK_VERSION);\n'),
        ('- (void)hd2Fill:(NSMutableArray *)list { (void)list; }\n',
         '- (void)hd2Fill:(NSMutableArray *)list { (void)list; }\n- (int)hd2Risky:(int)key { return (int)hd2s_risky(Number(TestName(key)), (unsigned)key, &_hd2State, &_hd2Test, &_hd2Check); }\n'),
        ('	case KindTest: return [NSNumber numberWithInt:', '	case KindRisky: return [NSNumber numberWithInt:[self hd2Risky:key]];\n	case KindTest: return [NSNumber numberWithInt:'),
        ('''		if (key == LEO_HD2_GPU && n) {       /* tells "switched on again" from "still on" when it went back by itself */
			long long asked = Number(@"Asked");
			Put(@"Asked", (asked < 0 ? 0 : asked % 1000000) + 1);
		}
		break;
''', '		break;\n	case KindRisky:\n'),
        ('''	}
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	id now = [self hd2Now:row];
	if (now) [row setProperty:now forKey:SHOWN];
	[self hd2Soon];
''', '''	}
	CFPreferencesSetAppValue(CFSTR("GPU"), NULL, HD2S_DOMAIN);     /* of an older page */
	CFPreferencesSetAppValue(CFSTR("Speed"), NULL, HD2S_DOMAIN);
	CFPreferencesSetAppValue(CFSTR("Asked"), NULL, HD2S_DOMAIN);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	id now = [self hd2Now:row];
	if (now) [row setProperty:now forKey:SHOWN];
	[self hd2Soon];
'''),
        ('''	case LEO_T_PICTURE: return @"SMOOTHER";
	}
	return nil;
''', '''	case LEO_T_PICTURE: return @"SMOOTHER";
	case LEO_T_BIAS: return @"COMPASS";
	case LEO_R_GPU: return @"GPU";
	case LEO_R_SPEED: return @"SPEED";
	case LEO_R_TOUCH: return @"FAST_TOUCH";
	}
	return nil;
'''),
        ('''- (NSString *)hd2Stopped {
	NSMutableArray *names = [NSMutableArray array];
	for (int key = 1; key < LEO_T_END; ++key)
		if ((_hd2Test.stopped >> key & 1) && [self hd2TestText:key]) [names addObject:[self hd2Text:[self hd2TestText:key]]];
	NSString *note = [self hd2Text:@"TEST_NOTE"];
	return [names count] ? [NSString stringWithFormat:@"%@\\n%@", note, [NSString stringWithFormat:[self hd2Text:@"TEST_STOPPED"], [names componentsJoinedByString:@", "]]] : note;
}
''', '''/* what is off in this start although it was on before, and why; nil = nothing. It goes away when the user has decided about each */
- (NSString *)hd2Why {
	const char *why = _hd2HasCheck ? hd2s_why(_hd2Check.note) : NULL;
	if (!why) return nil;
	NSMutableArray *names = [NSMutableArray array];
	for (int key = LEO_R_END - 1; key; --key)
		if ((leo_note_lost(_hd2Check.note) >> key & 1) && [self hd2TestText:key]) [names addObject:[self hd2Text:[self hd2TestText:key]]];
	NSString *text = [self hd2Text:[NSString stringWithUTF8String:why]];
	if (leo_note_why(_hd2Check.note) == LEO_WHY_NO_RECORD) return text;
	return [names count] ? [NSString stringWithFormat:text, [names componentsJoinedByString:@", "]] : nil;
}
- (void)viewDidAppear:(BOOL)animated {
	[super viewDidAppear:animated];
	NSString *why = [self hd2Why];
	if (!why || !hd2s_news(_hd2Check.note, Number(@"NoticeShown"))) return;
	Put(@"NoticeShown", leo_note_number(_hd2Check.note));
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"WHY_TITLE"] message:why delegate:nil cancelButtonTitle:[self hd2Text:@"WHY_OK"] otherButtonTitles:nil];
	[alert show];
	[alert release];
}
'''),
        ('''	NSString *note = [self hd2Text:[NSString stringWithUTF8String:hd2s_graphics_note(&_hd2State, _hd2Supported, Wanted(LEO_HD2_GPU))]];
''', '''	NSString *why = [self hd2Why], *note = [self hd2Text:[NSString stringWithUTF8String:hd2s_graphics_note(&_hd2State, _hd2Supported, 1)]];
	if (why) [list addObject:[self hd2Group:nil footer:why]];
'''),
        ('[self hd2Switch:@"GPU" kind:KindSwitch key:LEO_HD2_GPU enabled:', '[self hd2Switch:@"GPU" kind:KindRisky key:LEO_R_GPU enabled:'),
        ('[self hd2Switch:@"SPEED" kind:KindSwitch key:LEO_HD2_SPEED enabled:[self hd2Has:LEO_HD2_SPEED] && Wanted(LEO_HD2_GPU)]',
         '[self hd2Switch:@"SPEED" kind:KindRisky key:LEO_R_SPEED enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU]]'),
        ('	if ([self hd2Tests:LEO_T_STANDBY] || [self hd2Tests:LEO_T_FAST] || [self hd2Tests:LEO_T_PICTURE]) {\n		[list addObject:[self hd2Group:@"TESTS" footer:[self hd2Stopped]]];\n',
         '	BOOL touch = _hd2HasCheck && (_hd2Check.have >> LEO_CH_TOUCH & 1);\n	if ([self hd2Tests:LEO_T_STANDBY] || [self hd2Tests:LEO_T_FAST] || [self hd2Tests:LEO_T_PICTURE] || touch) {\n'
         '		[list addObject:[self hd2Group:@"TESTS" footer:[self hd2Text:@"TEST_NOTE"]]];\n'),
        ('[self hd2Switch:@"SMOOTHER" kind:KindTest key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS]];\n',
         '[self hd2Switch:@"SMOOTHER" kind:KindTest key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS]];\n'
         '		if (touch) [list addObject:[self hd2Switch:@"FAST_TOUCH" kind:KindRisky key:LEO_R_TOUCH enabled:YES]];\n'),
    ],
    'texts.py': [
        ('''    'TEST_NOTE': ('These may crash the phone. After a crash, the one changed last is turned off by itself.',
                  '这些功能可能会让手机死机。死机后，最后更改的那一项会自动关闭。',
                  '這些功能可能會讓手機當機。當機後，最後更改的那一項會自動關閉。',
                  'これらは本体が停止する原因になることがあります。停止した場合、最後に変更した機能は自動的にオフになります。'),
    'TEST_STOPPED': ('Turned off after a crash: %@.', '死机后已关闭：%@。', '當機後已關閉：%@。', '停止した後にオフになった機能：%@。'),
''', '''    'TEST_NOTE': ('These may crash the phone. They are remembered when you turn the phone off normally. After a crash or a sudden loss of power, what you turned on is off again.',
                  '这些功能可能会让手机死机。正常关机后，会记住这些设置。如果死机或突然断电，您打开的功能下次会关闭。',
                  '這些功能可能會讓手機當機。正常關機後，會記住這些設定。如果當機或突然斷電，您開啟的功能下次會關閉。',
                  'これらは本体が停止する原因になることがあります。正常に電源を切ると設定は保存されます。停止したり電源が急に切れたりすると、オンにした機能は次回オフになります。'),
    'FAST_TOUCH': ('Faster Touch', '加快触控反应', '加快觸控反應', 'タッチの反応を速く'),
    'NOTE_HELD': ('The GPU is off because the phone did not shut down normally several times in a row. Turn it on to use it again.',
                  '手机连续几次没有正常关机，所以 GPU 已关闭。要再次使用，请打开开关。',
                  '手機連續幾次沒有正常關機，所以 GPU 已關閉。要再次使用，請開啟開關。',
                  '正常に電源が切れなかったことが続いたため、GPU はオフになっています。もう一度使うにはオンにしてください。'),
    'WHY_TITLE': ('Turned Off for Safety', '为了安全已关闭', '為了安全已關閉', '安全のためオフにしました'),
    'WHY_OK': ('OK', '好', '好', 'OK'),
    'WHY_CRASH': ('The phone did not shut down normally last time. Turned off: %@.', '上次手机没有正常关机。已关闭：%@。', '上次手機沒有正常關機。已關閉：%@。',
                  '前回、正常に電源が切れませんでした。オフにした機能：%@。'),
    'WHY_CRASHES': ('The phone did not shut down normally several times in a row. Turned off: %@.', '手机连续几次没有正常关机。已关闭：%@。', '手機連續幾次沒有正常關機。已關閉：%@。',
                    '正常に電源が切れなかったことが続きました。オフにした機能：%@。'),
    'WHY_BOARD': ('The home screen crashed last time while a test feature was in use. Turned off: %@.', '上次使用测试功能时，主屏幕发生了错误。已关闭：%@。',
                  '上次使用測試功能時，主畫面發生了錯誤。已關閉：%@。', '前回、テスト機能の使用中にホーム画面でエラーが起きました。オフにした機能：%@。'),
    'WHY_NO_RECORD': ('HD2SAVE.BIN on the memory card cannot be written, so the GPU and the test features stay off.', '无法写入存储卡上的 HD2SAVE.BIN，所以 GPU 和测试功能保持关闭。',
                      '無法寫入記憶卡上的 HD2SAVE.BIN，所以 GPU 和測試功能保持關閉。', 'メモリカードの HD2SAVE.BIN に書き込めないため、GPU とテスト機能はオフのままです。'),
'''),
    ],
}
