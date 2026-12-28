"""HTC HD2 -> Extras: the row "Status Bar Style" with a page of two choices, Old (0, iOS 6, the default) and New (1) (key BarStyle, library version 6 or later) in place of
the row Battery Percent, which goes with every library; Apple's own switch for the percent stays in General > Usage. Nothing writes BarPercent any more. Seconds, weather
and speed stay switches of their own. The network speed note says both ways together. The switch "Dynamic Island" (key Island, off by default) comes with library
version 7, grey while the style is Old. Orders of the coordinator, 28 Dec. For make_sim.py, after words_edits.py, with HD2_PAGE=apn-next6."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
X, T = 'HD2ExtrasPage.inc', 'extra_texts.py'
EDITS = [
    (X, 'ExtraWeather, ExtraPercent, ExtraEnd', 'ExtraWeather, ExtraStyle, ExtraEnd'),
    (X, '@X_WEATHER, @X_PERCENT };', '@X_WEATHER, @"BarStyle" };'),
    (X, '(key >= ExtraName && Number(extraNames[ExtraBar]) == 1);  /* the four parts of the bar: as the old switch */',
     '(key >= ExtraName && key != ExtraStyle && Number(extraNames[ExtraBar]) == 1);  /* the parts of the bar: as the old switch */'),
    (X, 'static int ExtrasPages(void)', 'static BOOL ExtrasStyle(void) { return (ExtrasState() & 0xff) >= 6; }\nstatic int ExtrasPages(void)'),
    (X, '		[list addObject:[self hd2Switch:@"EXTRA_PERCENT" kind:KindExtra key:ExtraPercent enabled:runs]];\n',
     '''		if (ExtrasStyle())
			[list addObject:[self hd2List:@"EXTRA_STYLE" kind:KindExtra key:ExtraStyle values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], nil]
			                       titles:[NSArray arrayWithObjects:[self hd2Text:@"EXTRA_STYLE_OLD"], [self hd2Text:@"EXTRA_STYLE_NEW"], nil] enabled:runs]];
'''),
    (X, '	[list addObject:[self hd2Group:@"EXTRA_STATUS" footer:bar]];\n',
     '	if (ExtrasStyle()) bar = [NSString stringWithFormat:@"%@ %@", bar, [self hd2Text:@"EXTRA_STYLE_NOTE"]];\n	[list addObject:[self hd2Group:@"EXTRA_STATUS" footer:bar]];\n'),
    (T, "    'EXTRA_PERCENT': ('Battery Percent', '电池百分比', '電池百分比', 'バッテリー残量（パーセント）'),\n", '''    'EXTRA_STYLE': ('Status Bar Style', '状态栏样式', '狀態列樣式', 'ステータスバーの外観'),
    'EXTRA_STYLE_OLD': ('Old (iOS 6)', '旧款（iOS 6）', '舊款（iOS 6）', '旧デザイン（iOS 6）'),
    'EXTRA_STYLE_NEW': ('New (Latest iOS)', '新款（最新 iOS）', '新款（最新 iOS）', '新デザイン（最新のiOS）'),
    'EXTRA_STYLE_NOTE': ('Seconds, weather and network speed work with both styles.', '秒数、天气和网速在两种样式下都能使用。', '秒數、天氣和網速在兩種樣式下都能使用。', '秒、天気、通信速度はどちらの外観でも使えます。'),
    'EXTRA_ISLAND': ('Dynamic Island', '灵动岛', '動態島', 'Dynamic Island'),
    'EXTRA_ISLAND_NOTE': ('Shows music, calls, timers, charging and Bluetooth. Tap to open, hold to make it large.', '显示音乐、通话、计时器、充电和蓝牙。轻点打开，按住放大。', '顯示音樂、通話、計時器、充電和藍牙。點一下開啟，按住放大。', 'ミュージック、通話、タイマー、充電、Bluetoothを表示します。タップで開き、長押しで大きくなります。'),
    'EXTRA_ISLAND_OLD': ('Needs Status Bar Style: New.', '需要先将“状态栏样式”设为“新款”。', '需要先將「狀態列樣式」設為「新款」。', '「ステータスバーの外観」を「新デザイン」にすると使えます。'),
'''),
    (X, 'ExtraClock, ExtraName,', 'ExtraClock, ExtraIsland, ExtraName,'),
    (X, '@X_CLOCK, @X_NAME,', '@X_CLOCK, @"Island", @X_NAME,'),
    (X, '	[list addObject:[self hd2Group:@"EXTRA_HOME" footer:nil]];\n', '''	if ((ExtrasState() & 0xff) >= 7) {
		BOOL fits = Number(extraNames[ExtraStyle]) == 1;                 /* the island belongs to the new bar */
		NSString *note = [self hd2Text:@"EXTRA_ISLAND_NOTE"];
		if (!fits) note = [NSString stringWithFormat:@"%@ %@", [self hd2Text:@"EXTRA_ISLAND_OLD"], note];
		[list addObject:[self hd2Group:nil footer:note]];
		[list addObject:[self hd2Switch:@"EXTRA_ISLAND" kind:KindExtra key:ExtraIsland enabled:runs && fits]];
	}
	[list addObject:[self hd2Group:@"EXTRA_HOME" footer:nil]];
'''),
    # the network speed of library version 6: both ways together
    (T, 'Network speed is what is being downloaded per second, over Wi-Fi or mobile data.', 'Network speed is what is being downloaded and uploaded per second, together, over Wi-Fi or mobile data.'),
    (T, '网速是每秒下载量，Wi-Fi 或移动数据都算。', '网速是每秒下载和上传的总和，走 Wi-Fi 或移动数据。'),
    (T, '網速是每秒下載量，Wi-Fi 或行動數據都算。', '網速是每秒下載和上傳的總和，走 Wi-Fi 或行動數據。'),
    (T, '通信速度は1秒あたりの受信量です（Wi-Fiまたはモバイル通信）。', '通信速度は、Wi-Fi またはモバイルデータ通信での 1 秒あたりの受信と送信の合計です。'),
]
