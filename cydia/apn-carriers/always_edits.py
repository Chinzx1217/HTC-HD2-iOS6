"""HTC HD2 -> Extras: "Always Show" directly under "Dynamic Island" (key IslandAlways, on when missing; order of the coordinator, 28 Dec). Grey while the style is Old or the
island is off; shown only from library version VERSION on (web, lib9b). For make_sim.py, last, after battemp_edits.py, with HD2_PAGE=apn-next8."""
VERSION = 8         # named by web, 28 Dec
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
X, T = 'HD2ExtrasPage.inc', 'extra_texts.py'
_switch = '		[list addObject:[self hd2Switch:@"EXTRA_ISLAND" kind:KindExtra key:ExtraIsland enabled:runs && fits]];\n'
_note = '		if (!fits) note = [NSString stringWithFormat:@"%@ %@", [self hd2Text:@"EXTRA_ISLAND_OLD"], note];\n'
EDITS = [
    (X, 'ExtraIsland, ExtraLockSeconds,', 'ExtraIsland, ExtraIslandAlways, ExtraLockSeconds,'),
    (X, '@"Island", @"LockSeconds",', '@"Island", @"IslandAlways", @"LockSeconds",'),
    (X, 'n = key == ExtraShape || (', 'n = key == ExtraShape || key == ExtraIslandAlways || ('),
    (X, _note, _note + '		BOOL always = (ExtrasState() & 0xff) >= %d;\n' % VERSION
     + '		if (always) note = [NSString stringWithFormat:@"%@\\n%@", note, [self hd2Text:@"EXTRA_ALWAYS_NOTE"]];\n'),
    (X, _switch, _switch + '		if (always) [list addObject:[self hd2Switch:@"EXTRA_ALWAYS" kind:KindExtra key:ExtraIslandAlways enabled:runs && fits && Number(extraNames[ExtraIsland]) == 1]];\n'),
    (T, "    'EXTRA_ISLAND_OLD': (", """    'EXTRA_ALWAYS': ('Always Show', '常驻显示', '常駐顯示', '常に表示'),
    'EXTRA_ALWAYS_NOTE': ('Always Show on: the island is always visible; off: only with music, calls, timers, charging or Bluetooth.',
                          '“常驻显示”打开时灵动岛一直可见，关闭时只在有音乐、通话、计时器、充电或蓝牙时出现。', '「常駐顯示」打開時動態島一直可見，關閉時只在有音樂、通話、計時器、充電或藍牙時出現。',
                          '「常に表示」をオンにするとDynamic Islandは常に見え、オフにするとミュージック、通話、タイマー、充電、Bluetoothのときだけ表示されます。'),
    'EXTRA_ISLAND_OLD': ("""),
]
