"""make.py source    the ONE bundle "HTC HD2": common\\made\\panel (page 3638F160, only read) -> common2\\made\\panel with
                    - a setter for every switch and list row (the switch "Wi-Fi Location" did nothing)
                    - "No Flicker (Test)" behind the test features (kern.leosmi)
                    - Mobile Data page of cell\\radio\\page, when all its files are there
                    - row "Camera" and its page of camera\\page, when all its files are there
                    - row "FM Radio" and its page, which only reads (kernel service leo-fm)
make.py build     first the source of 3638F160 as it is (must come out the same, else stop), then the bundle -> common2\\out\\panel, TESTED.json
make.py test      texts, rows and logic on the PC
BelowNormal, one compiler; not while out\\BUILD.lock is there, unless its owner allowed it (tools\\buildlock.py)."""
import ctypes
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys

PRIO = 0x4000
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), PRIO)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
C = os.path.dirname(os.path.abspath(__file__))
H = os.path.dirname(C)
W = os.path.dirname(H)
BASE, MADE = H + r'\common\made\panel', C + r'\made\panel'
KNOWN = '3638f1607a6a37ed41fa480b897668b547170461aadc32e1c1942a2e720114d6'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
M = 'HD2SettingsController.m'
RADIO, RADIO_FILES = W + r'\cell\radio\page', ('HD2CellPage.inc', 'hd2s_cell.c', 'hd2s_cell.h', 'leo_cell_abi.h', 'cell_texts.py')
CAMERA, CAMERA_FILES = W + r'\camera\page', ('HD2CameraPage.inc', 'hd2s_camera.c', 'hd2s_camera.h', 'camera_texts.py')
CAMTEST = W + r'\camera\next5'                              # leo_camtest.h, the same file as in the kernel
OWN = ('leo_smi.h', 'hd2s_keep.h', 'hd2s_flicker.c', 'hd2s_flicker.h', 'bundle_texts.py', 'HD2FmPage.inc', 'hd2s_fm.c', 'hd2s_fm.h', 'fm_texts.py')
EDITS = [
    # songs\apply.py: folder Music on the PC. On = the folders exist, off = what came goes into the Music app
    (M, '\tcase KindTest: (void)Change(TestName(key), (unsigned)n, &_hd2Test); break;\n', '''	case KindTest:
		if (key == LEO_T_USB && n) {
			(void)mkdir("/var/mobile/Media/DCIM", 0755);
			(void)mkdir("/var/mobile/Media/Music", 0755);          /* our own Music app plays from here */
			(void)mkdir("/var/mobile/Media/iTunes_Control", 0755);
			(void)mkdir("/var/mobile/Media/iTunes_Control/Music", 0755);
		}
		(void)Change(TestName(key), (unsigned)n, &_hd2Test);
		if (key == LEO_T_USB && !n) {
			char *run[] = { (char *)"/usr/sbin/leo-music", 0 }, *with[] = { (char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin", (char *)"HOME=/var/mobile", 0 };
			pid_t pid = 0;
			(void)posix_spawn(&pid, run[0], 0, 0, run, with);
		}
		break;
'''),
    (M, '#include <notify.h>\n', '#include <notify.h>\n#include <spawn.h>\n#include <sys/stat.h>\n'),
    ('texts.py', "'USB_PHOTOS': ('Photos on the PC (Test)', '电脑读取照片（测试）', '電腦讀取照片（測試）', 'パソコンで写真を見る（テスト）'),",
     "'USB_PHOTOS': ('Photos and Music on PC (Test)', '电脑传照片和音乐（测试）', '電腦傳照片和音樂（測試）', '写真とミュージックをPCで（テスト）'),"),
    ('common_texts.py', "'USB_NOTE': ('Test function, may crash the phone. ", "'USB_NOTE': ('If the PC shows a folder Music, copy songs into it, turn this off, close the Music app in the app switcher and open it again. Test function, may crash the phone. "),
    ('common_texts.py', "'测试功能，可能会让手机死机。电脑", "'如果电脑上有 Music 文件夹，把歌曲复制进去，关闭此开关，再从多任务栏关掉音乐 App 并重新打开。测试功能，可能会让手机死机。电脑"),
    ('common_texts.py', "'測試功能，可能會讓手機當機。電腦", "'如果電腦上有 Music 檔案夾，把歌曲複製進去，關閉此開關，再從多工列關掉音樂 App 並重新開啟。測試功能，可能會讓手機當機。電腦"),
    ('common_texts.py', "'テスト機能です。本体が停止することがあります。パソコンとの", "'パソコンに Music フォルダが表示されたら、曲をコピーしてオフにし、App スイッチャーでミュージックを終了してから開き直してください。テスト機能です。本体が停止することがあります。パソコンとの"),
    (M, '\tBOOL change = kind >= KindSwitch && kind < 20, list = [cell isEqualToString:@"PSLinkListCell"];\n',
     '\tBOOL list = [cell isEqualToString:@"PSLinkListCell"], change = (kind >= KindSwitch && kind < 20) || list || [cell isEqualToString:@"PSSwitchCell"];\n'),
    (M, '#include "hd2s_storage.h"\n', '#include "hd2s_storage.h"\n#include "hd2s_keep.h"\n#include "hd2s_flicker.h"\n'),
    (M, '\tstruct hd2s_storage _hd2Storage;\n}\n', '''	struct hd2s_storage _hd2Storage;
	struct leo_smi_state _hd2Smi;
	BOOL _hd2HasSmi, _hd2SmiRuns, _hd2SmiAsked;      /* runs: the kernel is just doing it, on another thread */
}
'''),
    (M, 'KindStorage = 24 };', 'KindStorage = 24, KindFlicker = 72, KindNotYet = 74 };'),
    (M, 'detail:[HD2CellController class]\n\t\t                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];\n\t}\n', 'detail:[HD2CellController class]\n\t\t                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];\n\t} else {                                       /* a part that is not finished or not switched on: a plain line, nothing to tap */\n\t\t[list addObject:[self hd2Group:nil footer:[self hd2Text:@"SOON_SIM_NOTE"]]];\n\t\t[list addObject:[self hd2Row:@"CELL_TITLE" cell:@"PSTitleValueCell" kind:KindNotYet key:0 enabled:YES]];\n\t}\n'),
    (M, '\tstruct statfs root;\n', '\tif (!_hd2SmiRuns) _hd2HasSmi = Ask("kern.leosmi", &_hd2Smi, sizeof _hd2Smi, LEO_SMI_VERSION) && _hd2Smi.have;\n\tstruct statfs root;\n'),
    (M, '\tcase KindWifiLocation: return', '''	case KindNotYet: return [self hd2Text:@"SOON"];
	case KindFlicker: return [NSNumber numberWithBool:_hd2SmiRuns ? _hd2SmiAsked : _hd2Smi.wanted != 0];
	case KindWifiLocation: return'''),
    (M, '\tif (kind == KindWifiLocation) {\n', '''	if (kind == KindFlicker) {
		if (_hd2SmiRuns || !_hd2HasSmi) return;
		_hd2SmiRuns = YES;
		_hd2SmiAsked = [value boolValue];
#if HD2S_KEEP_FLICKER
		Put(@"NoFlicker", _hd2SmiAsked);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
#endif
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		[self performSelectorInBackground:@selector(hd2Flicker:) withObject:[NSNumber numberWithBool:_hd2SmiAsked]];
		[self hd2Soon];
		return;
	}
	if (kind == KindWifiLocation) {
'''),
    (M, '/* one vibration to feel the choice, as soon as the kernel has it */\n', '''/* the first time the kernel tests the memory: not on the main thread */
- (void)hd2Flicker:(NSNumber *)on {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	struct leo_smi_set s = { LEO_SMI_VERSION, [on boolValue] };
	(void)sysctlbyname("kern.leosmi", NULL, NULL, &s, sizeof s);
	[self performSelectorOnMainThread:@selector(hd2FlickerDone) withObject:nil waitUntilDone:NO];
	[pool release];
}
- (void)hd2FlickerDone {
	_hd2SmiRuns = NO;
	[self hd2Look:nil];                    /* what the kernel says now, not what was asked */
}
- (NSString *)hd2FlickerNote {
	NSString *note = [self hd2Text:HD2S_KEEP_FLICKER ? @"FLICKER_NOTE_KEPT" : @"FLICKER_NOTE"], *more = nil;
	switch (_hd2SmiRuns ? FLICKER_S_NONE : hd2s_flicker_says(&_hd2Smi)) {
	case FLICKER_S_NEEDS_PICTURE: more = @"FLICKER_NEEDS"; break;
	case FLICKER_S_IN_USE: more = @"FLICKER_IN_USE"; break;
	case FLICKER_S_NOT_NOW: more = @"FLICKER_NOT_NOW"; break;
	case FLICKER_S_FAILED: more = @"FLICKER_FAILED"; break;
	}
	return more ? [NSString stringWithFormat:@"%@\\n%@", note, [self hd2Text:more]] : note;
}
/* one vibration to feel the choice, as soon as the kernel has it */
'''),
    (M, '\tif ([self hd2Tests:LEO_T_USB]) {\n', '''	if (_hd2HasSmi) {
		[list addObject:[self hd2Group:nil footer:[self hd2FlickerNote]]];
		[list addObject:[self hd2Switch:@"FLICKER" kind:KindFlicker key:0 enabled:!_hd2SmiRuns && hd2s_flicker_ready(&_hd2Smi)]];
	}
	if ([self hd2Tests:LEO_T_USB]) {
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from bundle_texts import BUNDLE  # noqa: E402\nassert not set(BUNDLE) & set(NEW)\nNEW.update(BUNDLE)\nLANGUAGES = ('English', "),
    # the modem is asked only after a tap on Check Again, never because a page opens: the question can put the modem into reset
    ('HD2CheckPages.inc', '\t_hd2WantsRadio = [self hd2Needs:HD2S_SIGNAL];\n', '\t_hd2WantsRadio = _hd2RadioNow && [self hd2Needs:HD2S_SIGNAL];   /* never by itself */\n'),
    ('HD2CheckPages.inc', 'enum { KindPart = 30 };\n', 'enum { KindPart = 30 };\nstatic BOOL radioLocked;           /* the modem question was sent after a tap and the kernel did not take it */\n'),
    ('HD2CheckPages.inc', '\tBOOL _hd2Open, _hd2Runs, _hd2WantsRadio, _hd2RadioNow;\n', '\tBOOL _hd2Open, _hd2Runs, _hd2WantsRadio, _hd2RadioNow;\n\tdouble _hd2RadioAt;                             /* when the question went out, 0 = no answer awaited */\n'),
    ('HD2CheckPages.inc', '_hd2Check.radio_age > 60))) [self hd2Ask:LEO_ASK_RADIO];\n', '_hd2Check.radio_age > 60))) { [self hd2Ask:LEO_ASK_RADIO]; _hd2RadioAt = now; }\n'),
    ('HD2CheckPages.inc', '\t[super hd2Look:timer];\n}\n\n- (long long)hd2Answer:(int)part {\n', '\tif (_hd2RadioAt > 0 && now - _hd2RadioAt > 5) {     /* leo-wifi-dhcp hands it on within a second; a kernel that takes it says so at once */\n\t\tradioLocked = _hd2HasCheck && _hd2Check.radio_ask == LEO_RUN_NEVER;\n\t\t_hd2RadioAt = 0;\n\t}\n\t[super hd2Look:timer];\n}\n\n- (long long)hd2Answer:(int)part {\n'),
    ('HD2CheckPages.inc', '\tif (part < HD2S_PARTS) return hd2s_verdict(part, &_hd2Values);\n', '\tif (part == HD2S_SIGNAL && radioLocked && _hd2Check.radio_ask == LEO_RUN_NEVER) { v.text = [@"HC_LOCKED" UTF8String]; return v; }\n\tif (part < HD2S_PARTS) return hd2s_verdict(part, &_hd2Values);\n'),
    ('HD2CheckPages.inc', '\t[list addObject:[self hd2Group:nil footer:notes[part] ? [self hd2Text:notes[part]] : nil]];\n', '\tNSString *note = part == HD2S_SIGNAL && radioLocked && _hd2Check.radio_ask == LEO_RUN_NEVER ? @"HC_LOCKED_NOTE" : notes[part];\n\t[list addObject:[self hd2Group:nil footer:note ? [self hd2Text:note] : nil]];\n'),
    ('check_texts.py', "    'HC_NOTE_SIGNAL': ('This only asks the radio. It never turns it on. The answer can take half a minute.', '这里只查询，不会打开射频。最多可能要等半分钟。', '這裡只查詢，不會開啟射頻。最多可能要等半分鐘。',\n                       '状態を聞くだけで、無線をオンにすることはありません。30 秒ほどかかることがあります。'),\n", "    'HC_NOTE_SIGNAL': ('Nothing is asked until you tap Check Again. It only asks and never turns the radio on. If Wi-Fi, Bluetooth or sound stop afterwards, turn the phone off and on.',\n                       '点“重新检测”之前不会查询。只查询，不会打开射频。如果之后 Wi-Fi、蓝牙或声音停止，请把手机关机再开机。',\n                       '點「重新檢測」之前不會查詢。只查詢，不會開啟射頻。如果之後 Wi-Fi、藍牙或聲音停止，請把手機關機再開機。',\n                       '「もう一度確認」をタップするまで何も問い合わせません。問い合わせるだけで、無線をオンにはしません。その後 Wi-Fi、Bluetooth、音が止まったら、電源を入れ直してください。'),\n    'HC_LOCKED': ('Locked', '已锁定', '已鎖定', 'ロック中'),\n    'HC_LOCKED_NOTE': ('This question to the modem is locked, because it can stop Wi-Fi, Bluetooth, sound and GPS. The radio was not asked. This is not a fault of the phone.',\n                       '这项基带查询已锁定，因为它可能让 Wi-Fi、蓝牙、声音和 GPS 停止。没有进行查询。这不是手机故障。',\n                       '這項基頻查詢已鎖定，因為它可能讓 Wi-Fi、藍牙、聲音和 GPS 停止。沒有進行查詢。這不是手機故障。',\n                       'モデムへのこの問い合わせはロックされています。Wi-Fi、Bluetooth、音、GPS が止まることがあるためです。問い合わせは行われていません。本体の故障ではありません。'),\n"),
]
CAMERA_EDITS = [
    (M, '#include "HD2CellPage.inc"\n', '#include "HD2CellPage.inc"\n#include "HD2CameraPage.inc"\n'),
    (M, '\t[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];\n', '''	if (HD2CameraThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CAM_ROW_NOTE"]]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CAM_TITLE"] target:self set:NULL get:NULL detail:[HD2CameraController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	} else {                                       /* a part that is not finished or not switched on: a plain line, nothing to tap */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"SOON_NOTE"]]];
		[list addObject:[self hd2Row:@"CAM_TITLE" cell:@"PSTitleValueCell" kind:KindNotYet key:0 enabled:YES]];
	}
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from camera_texts import CAMERA  # noqa: E402\nassert not set(CAMERA) & set(NEW)\nNEW.update(CAMERA)\nLANGUAGES = ('English', "),
]

# behind the camera's edits, so that the row comes after "Camera" and before "Hardware Check"
FM_EDITS = [
    (M, '#include "HD2CellPage.inc"\n', '#include "HD2CellPage.inc"\n#include "HD2FmPage.inc"\n'),
    (M, '\t[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];\n', '''	if (HD2FmThere()) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"FM_ROW_NOTE"]]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"FM_TITLE"] target:self set:NULL get:NULL detail:[HD2FmController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	} else {                                       /* a part that is not finished or not switched on: a plain line, nothing to tap */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"SOON_NOTE"]]];
		[list addObject:[self hd2Row:@"FM_TITLE" cell:@"PSTitleValueCell" kind:KindNotYet key:0 enabled:YES]];
	}
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"HC_ROW_NOTE"]]];
'''),
    ('texts.py', "LANGUAGES = ('English', ", "from fm_texts import FM  # noqa: E402\nassert not set(FM) & set(NEW)\nNEW.update(FM)\nLANGUAGES = ('English', "),
]


def sha(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def there(folder, files):
    if os.environ.get('HD2_PARTS') == 'own':                # a trial of my own part, never for a card
        return False
    n = [x for x in files if os.path.isfile(folder + '\\' + x)]
    if n and len(n) != len(files):
        sys.exit('not all files in %s: %s missing' % (folder, sorted(set(files) - set(n))))
    return bool(n)


def source(plain):
    if os.path.isdir(MADE):
        for n in os.listdir(MADE):                          # plain files that this script made
            if os.path.isfile(MADE + '\\' + n):
                os.remove(MADE + '\\' + n)
    os.makedirs(MADE, exist_ok=True)
    for n in os.listdir(BASE):
        if os.path.isfile(BASE + '\\' + n):
            shutil.copyfile(BASE + '\\' + n, MADE + '\\' + n)
    if plain:
        return
    radio, camera, texts = there(RADIO, RADIO_FILES), there(CAMERA, CAMERA_FILES), {}
    for name, old, new in EDITS + (CAMERA_EDITS if camera else []) + FM_EDITS:
        if name not in texts:
            with open(MADE + '\\' + name, 'rb') as f:
                texts[name] = f.read()
        t = texts[name]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in (old, new))
        if t.count(a) != 1:
            sys.exit('NO SINGLE MATCH %s %d %r' % (name, t.count(a), old[:80]))
        texts[name] = t.replace(a, b)
    for name, t in texts.items():
        with open(MADE + '\\' + name, 'wb') as f:
            f.write(t)
    for folder, names in ((C + r'\panel', OWN), (CAMERA, CAMERA_FILES if camera else ()), (CAMTEST, ('leo_camtest.h',) if camera else ())):
        for n in names:
            assert not os.path.exists(MADE + '\\' + n), n
            shutil.copyfile(folder + '\\' + n, MADE + '\\' + n)
    for n in RADIO_FILES if radio else ():
        shutil.copyfile(RADIO + '\\' + n, MADE + '\\' + n)
    print('source made; radio part: %s, camera part: %s' % tuple('in' if x else 'NOT THERE YET' for x in (radio, camera)))


def build(plain):
    tool = H + r'\check\tools\build_panel.py'
    with open(tool, encoding='utf-8') as f:
        text = f.read()
    c = ['hd2s_check.c', 'hd2s_cell.c', 'hd2s_storage.c'] + ([] if plain else [n for n in ('hd2s_flicker.c', 'hd2s_camera.c', 'hd2s_fm.c') if os.path.exists(MADE + '\\' + n)])
    inc = ['HD2CheckPages.inc', 'HD2CellPage.inc'] + [n for n in ('HD2CameraPage.inc', 'HD2FmPage.inc') if os.path.exists(MADE + '\\' + n)]
    for a, b in (("M = Path(__file__).resolve().parents[1]\ntool = M.parent /", "M = Path(%r)\ntool = Path(%r) /" % (C, H)),
                 ("'HD2CheckPages.inc')", ', '.join(map(repr, inc)) + ')'),
                 ("src / 'hd2s_check.c']", ', '.join('src / %r' % n for n in c) + ']')):
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    os.makedirs(C + r'\out\panel', exist_ok=True)
    r = subprocess.run([sys.executable, '-B', '-c', 'import sys\nt, sys.argv = sys.stdin.read(), [%r]\nexec(compile(t, %r, "exec"), {"__file__": %r, "__name__": "__main__"})' % (tool, tool, tool)],
                       input=text, capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1'}, creationflags=PRIO | 0x08000000)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[-4000:])
    return sha(C + r'\out\panel\HD2Settings.bundle\HD2Settings')


def tables(folder):
    sys.path.insert(0, folder)
    for n in ('common_texts', 'check_texts', 'cell_texts', 'camera_texts', 'bundle_texts', 'fm_texts'):
        sys.modules.pop(n, None)
    spec = importlib.util.spec_from_file_location('t', folder + r'\texts.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    sys.path.remove(folder)
    return m.TABLES


def read(folder, name):
    with open(folder + '\\' + name, encoding='utf-8') as f:
        return f.read()


def test():
    was, now = tables(BASE), tables(MADE)
    for lang in was:
        other = {k for k in now[lang] if was[lang].get(k) != now[lang][k]}
        assert set(was[lang]) <= set(now[lang]) or os.path.exists(RADIO), lang
        assert all(re.match('(FLICKER|CAM_|CELL_|FM_|SOON)[A-Z_]*$|USB_(PHOTOS|NOTE)$|HC_NOTE_SIGNAL$|HC_LOCKED(_NOTE)?$', k) for k in other), sorted(other)
    a, b = read(BASE, M), read(MADE, M)

    def rows(t):                                            # every row and group of all pages in this file, in order
        return re.findall(r'\[self (?:hd2(?:Switch|Row|List|Button|Group):@"\w+"|hd2Text:@"\w+"\] target)', t)
    one, two = rows(a), rows(b)
    pages = read(MADE, 'HD2CheckPages.inc')                 # one place asks, and only when a tap set _hd2RadioNow
    assert pages.count('LEO_ASK_RADIO') == 1 and pages.count('_hd2WantsRadio = _hd2RadioNow &&') == 1 and pages.count('_hd2RadioNow = YES') == 1
    assert '_hd2RadioNow = YES' in pages.split('- (void)hd2Again:')[1].split('\n}')[0]
    assert [x for x in two if not re.search('"(FLICKER|CAM_|FM_|SOON)|Row:@"CELL_TITLE"', x)] == one, 'a row of today is gone or moved'
    # every switch and list has a setter by its cell; the kinds of the parts stay in their places
    assert b.count('list || [cell isEqualToString:@"PSSwitchCell"]') == 1
    for name, low, high in (('HD2CellPage.inc', 80, 89), ('HD2CameraPage.inc', 90, 99), ('HD2FmPage.inc', 73, 73)):
        if os.path.exists(MADE + '\\' + name):
            old = re.findall(r'Kind\w+ = (\d+)', read(BASE, name)) if os.path.exists(BASE + '\\' + name) else []
            new = [int(x) for x in re.findall(r'Kind\w+ = (\d+)', read(MADE, name)) if x not in old]
            assert all(low <= x <= high for x in new), (name, new)
    print('texts: %d keys, 4 languages; the %d rows and groups of 3638F160 as before and in the same order, new: %s'
          % (len(now['English']), len(one), [x.split('"')[1] for x in two if x not in one]))
    os.makedirs(C + r'\out\test', exist_ok=True)
    env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
    cmds = []
    for n in ('flicker', 'fm'):
        exe = C + r'\out\test\%s.exe' % n
        cmds += [[GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-static', '-I', C + r'\panel', '-o', exe, C + r'\test\test_%s.c' % n, C + r'\panel\hd2s_%s.c' % n], [exe]]
    for cmd in cmds:
        r = subprocess.run(cmd, env=env, creationflags=PRIO | 0x08000000, capture_output=True, text=True, timeout=300)
        print((r.stderr + r.stdout).strip())
        if r.returncode:
            sys.exit(1)


def main():
    a = sys.argv[1:]
    if a == ['source']:
        return source(False)
    if a == ['test']:
        return test()
    if a != ['build']:
        sys.exit(__doc__)
    sys.path.insert(0, H + r'\tools')
    import buildlock
    if buildlock.held():
        sys.exit('out\\BUILD.lock is there')
    source(True)
    h = build(True)
    print('source as it is:', h[:8].upper(), 'as known' if h == KNOWN else 'NOT AS KNOWN')
    if h != KNOWN:
        sys.exit('the tools or the source have changed; nothing more built')
    source(False)
    h = build(False)
    b = C + r'\out\panel\HD2Settings.bundle'
    names = ['HD2Settings'] + [x + r'.lproj\HD2Settings.strings' for x in ('English', 'Japanese', 'zh_CN', 'zh_TW')]
    with open(C + r'\TESTED.json', 'w') as f:
        json.dump({n: sha(b + '\\' + n) for n in names}, f, indent=1)
    print('one bundle', h.upper(), os.path.getsize(b + r'\HD2Settings'), 'bytes')


main()
