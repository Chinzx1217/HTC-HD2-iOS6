"""For the page that goes with kernel B25, after extras2_edits.py:
- the Camera app needs no test with B25 (HD2S_KEEP_CAMERA = LEO_CAMTEST_KEEP). The page asks the kernel as well (keeps): only then it shows CAM_ROW_FREE, CAM_KEPT and,
  when the picture part could not be stopped (restart), CAM_NEEDS_RESTART; no freeze closes the camera. With an older kernel it still says "Test First" and "until the restart". Texts from the helper "sensors".
- Maximum Smoothness: kern.leohd2 key 8 of work\\smooth60, off by default; only there when the kernel has it. The page writes "Smooth" 0 1, leo-wifi-dhcp gives it to
  the kernel, also after every start. While it works the kernel pauses Faster Drawing and Faster Picture (spare[0]); these rows are grey then.
- Faster Picture Now: what the display really does, beside the switch: in use (spare[1] of B25: 0x100 + mode; before: the bit in on), paused (spare[0]) or not active; only while the switch is wanted.
- The switches of features show the wish only for ten seconds after a tap; if leo-wifi-dhcp has not taken it by then, they show what the kernel says.
- SIM and Connection say "No SIM" only when leo-wifi-dhcp has judged it (state of org.htcleo.cell.nosim, cell\\auto\\v2\\bar): radio on, three answers, a minute."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
P, M = 'HD2CellPage.inc', 'HD2SettingsController.m'
EDITS = [
    ('hd2s_keep.h', '#define HD2S_KEEP_CAMERA 0\n', '#define HD2S_KEEP_CAMERA 1\n'),
    ('leo_camtest.h', '#define LEO_CAMTEST_KEEP 0\n', '#define LEO_CAMTEST_KEEP 1\n'),
    ('HD2CameraPage.inc', '? @"CAM_OPEN" : @"CAM_LOCKED"];', '? @"CAM_OPEN" : _hd2Cam.keeps && _hd2Cam.restart ? @"CAM_NEEDS_RESTART" : @"CAM_LOCKED"];'),
    ('HD2CameraPage.inc', 'static BOOL HD2CameraThere(void) { struct leo_camtest_state s; return HD2CameraAsk(&s); }\n',
     'static BOOL HD2CameraThere(void) { struct leo_camtest_state s; return HD2CameraAsk(&s); }\n'
     'static BOOL HD2CameraFree(void) { struct leo_camtest_state s; return HD2CameraAsk(&s) && s.keeps; }      /* B25: the Camera app needs no test */\n'),
    (M, '[self hd2Text:@"CAM_ROW_NOTE"]', '[self hd2Text:HD2CameraFree() ? @"CAM_ROW_FREE" : @"CAM_ROW_NOTE"]'),
    ('camera_texts.py', "    'CAM_LOCKED': (", '''    'CAM_ROW_FREE': ('A tool to look for faults. The Camera app works without it.', '用来检查故障的工具。不测试也可以使用相机 App。', '用來檢查故障的工具。不測試也可以使用相機 App。', '不具合を調べるための機能です。テストしなくてもカメラ App は使えます。'),
    'CAM_NEEDS_RESTART': ('Restart Needed', '需要重启', '需要重新開機', '再起動が必要'),
    'CAM_LOCKED': ('''),
    ('camera_texts.py', '''    'CAM_KEPT': ('Once all steps have passed, the Camera app may use the camera, also after a restart. If the phone freezes with the camera, this ends until you test again.',
                 '所有步骤通过后，相机 App 就可以使用相机，重启后也可以。如果手机在使用相机时死机，则需要重新测试。',
                 '所有步驟通過後，相機 App 就可以使用相機，重新開機後也可以。如果手機在使用相機時當機，則需要重新測試。',
                 'すべての段階に合格すると、カメラ App は再起動後もカメラを使えます。カメラの使用中に本体が停止した場合は、もう一度テストするまで使えません。'),
''', '''    'CAM_KEPT': ('The Camera app can be used after every start, no test is needed.',
                 '每次开机后都可以直接使用相机 App，不需要测试。',
                 '每次開機後都可以直接使用相機 App，不需要測試。',
                 'カメラ App は起動のたびにそのまま使えます。テストは不要です。'),
'''),
    (P, 'static BOOL AskCell(struct leo_cell_state *s) { return Ask("kern.leocell", s, sizeof *s, LEO_CELL_VERSION) && s->have; }\n',
     '''/* The modem says "no card" also while the radio is off or before it has read the card. leo-wifi-dhcp judges that, for the status bar and for this page. */
static void CellDoubt(struct leo_cell_state *s) {
	static int token;
	static BOOL registered;
	uint64_t absent = 0;
	if (s->sim != LEO_CELL_SIM_NONE) return;
	if (!registered) registered = !notify_register_check("org.htcleo.cell.nosim", &token);
	if (!registered || notify_get_state(token, &absent) || absent != 1) s->sim = LEO_CELL_SIM_UNKNOWN;
}
static BOOL AskCell(struct leo_cell_state *s) {
	if (!Ask("kern.leocell", s, sizeof *s, LEO_CELL_VERSION) || !s->have) return NO;
	CellDoubt(s);
	return YES;
}
'''),
    (P, '	*now = out;\n	return YES;\n', '	*now = out;\n	CellDoubt(now);\n	return YES;\n'),
    (M, 'enum { Off = -1 };', 'enum { KindSmooth = 19, KindPictureNow = 25, SmoothKey = 8 };        /* kern.leohd2 key 8, work\\smooth60 */\nenum { Off = -1 };'),
    (M, '	case KindHomeVoice: return [NSNumber numberWithBool:HomeVoice()];\n',
     '	case KindHomeVoice: return [NSNumber numberWithBool:HomeVoice()];\n	case KindSmooth: return [NSNumber numberWithBool:Number(@"Smooth") == 1];\n'
     '	case KindPictureNow: return [self hd2Text:_hd2State.spare[0] >> LEO_HD2_PICTURE & 1 ? @"PICTURE_PAUSED" : (_hd2State.spare[1] & 0x100 ? _hd2State.spare[1] & 3 : _hd2State.on >> LEO_HD2_PICTURE & 1) ? @"PICTURE_IN_USE" : @"PICTURE_NOT"];\n'),
    (M, '	case KindNumber: Put(KeyName(key), n); break;\n', '	case KindSmooth: Put(@"Smooth", n != 0); break;\n	case KindNumber: Put(KeyName(key), n); break;\n'),
    (M, '	{\n		[list addObject:[self hd2Group:@"TESTS"', '''	if ([self hd2Has:SmoothKey]) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"SMOOTH_NOTE"]]];
		[list addObject:[self hd2Switch:@"SMOOTH" kind:KindSmooth key:0 enabled:[self hd2Risky:LEO_R_GPU] != 0]];
	}
	unsigned paused = [self hd2Has:SmoothKey] ? _hd2State.spare[0] : 0;
	{
		[list addObject:[self hd2Group:@"TESTS"'''),
    (M, 'enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU]]];', 'enabled:[self hd2Has:LEO_HD2_SPEED] && [self hd2Risky:LEO_R_GPU] && !(paused >> LEO_HD2_SPEED & 1)]];'),
    (M, 'key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS]];', 'key:LEO_T_PICTURE enabled:_hd2State.gpu >= LEO_GL_DRAWS && !(paused >> LEO_HD2_PICTURE & 1)]];\n'
     '		if ([self hd2Tests:LEO_T_PICTURE] && Number(TestName(LEO_T_PICTURE)) > 0 && (Number(TestName(LEO_T_PICTURE)) & 15))\n'
     '			[list addObject:[self hd2Row:@"PICTURE_NOW" cell:@"PSTitleValueCell" kind:KindPictureNow key:0 enabled:YES]];'),
    ('texts.py', "LANGUAGES = ('English', ", '''SMOOTH = {
    'SMOOTH': ('Maximum Smoothness', '最大流畅度', '最大流暢度', 'なめらかさを最優先'),
    'SMOOTH_NOTE': ('Test feature: tries to show more pictures per second when swiping. Uses more power. Faster Drawing and Faster Picture are paused while it is on.', '测试功能：滑动时尝试每秒显示更多画面，但更耗电。打开时，下面的“加快绘图”和“更流畅的画面”会暂停。',
                    '測試功能：滑動時嘗試每秒顯示更多畫面，但更耗電。開啟時，下面的「加快繪圖」和「更流暢的畫面」會暫停。', 'テスト機能です。スワイプ中の1秒あたりの画面数をできるだけ増やしますが、電力を多く使います。オンの間、下の高速描画となめらかな表示は一時停止します。'),
}
SMOOTH.update({
    'PICTURE_NOW': ('Faster Picture Now', '更流畅的画面：当前', '更流暢的畫面：目前', 'なめらかな表示：現在'),
    'PICTURE_IN_USE': ('In Use', '使用中', '使用中', '使用中'),
    'PICTURE_PAUSED': ('Paused', '已暂停', '已暫停', '一時停止中'),
    'PICTURE_NOT': ('Not Active', '未生效', '未生效', '無効'),
})
assert not set(SMOOTH) & set(NEW)
NEW.update(SMOOTH)
LANGUAGES = ('English', '''),
    (M, '/* a test feature or the calibration to a new level;', '''/* A wish counts as shown only for a moment after a tap. If leo-wifi-dhcp does not take it, the switches show what the kernel has. */
static double lastTap;
static long long Asked(int key) {
	double since = CFAbsoluteTimeGetCurrent() - lastTap;
	return since >= 0 && since < 10 ? Number(TestName(key)) : Off;
}

/* a test feature or the calibration to a new level;'''),
    (M, '	if (next) Put(name, next);\n', '	if (next) Put(name, next);\n	lastTap = CFAbsoluteTimeGetCurrent();\n'),
    (M, '(int)hd2s_risky(Number(TestName(key)),', '(int)hd2s_risky(Asked(key),'),
    (M, '(int)hd2s_level(Number(TestName(key)),', '(int)hd2s_level(Asked(key),'),
    ('hd2s_cell.c', '	case LEO_CELL_E_SIM: return CELL_S_BAD_SIM;\n', '	case LEO_CELL_E_SIM: return sim == CELL_SIM_WAITS ? CELL_S_WAITS : CELL_S_BAD_SIM;\n'),
]
