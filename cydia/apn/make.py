"""make.py build [MODULE ...]   the page of hd2-settings\\common2-songs (01251147, only read) plus the switch "Show Cydia" -> out\\panel, TESTED.json
make.py test                 texts, rows and logic on the PC
MODULE = one more edits file (path) of the form of page_edits.py: M-names, FILES, FOLDER, C_FILES, INC_FILES, EDITS. So pages of several agents become one bundle."""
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
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
H, C = W + r'\hd2-settings', W + r'\hd2-settings\common2-songs'
BASE, OUT, MADE = C + r'\made\panel', S + r'\out', S + r'\made\panel'
KNOWN = json.load(open(C + r'\TESTED.json'))
NAMES = ['HD2Settings'] + [x + r'.lproj\HD2Settings.strings' for x in ('English', 'Japanese', 'zh_CN', 'zh_TW')]
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'


def sha(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def module(path):
    spec = importlib.util.spec_from_file_location('m%d' % len(path), path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def source(parts):
    shutil.rmtree(MADE, ignore_errors=True)
    os.makedirs(MADE)
    for n in os.listdir(BASE):
        if os.path.isfile(BASE + '\\' + n):
            shutil.copyfile(BASE + '\\' + n, MADE + '\\' + n)
    for p in parts:
        for name, old, new in p.EDITS:
            with open(MADE + '\\' + name, 'rb') as f:
                t = f.read()
            eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
            a, b = (x.encode().replace(b'\n', eol) for x in (old, new))
            if t.count(a) != 1:
                sys.exit('NO SINGLE MATCH %s %d %r' % (name, t.count(a), old[:80]))
            with open(MADE + '\\' + name, 'wb') as f:
                f.write(t.replace(a, b))
        for n in p.FILES:
            assert not os.path.exists(MADE + '\\' + n), n
            shutil.copyfile(p.FOLDER + '\\' + n, MADE + '\\' + n)


def build(parts):
    tool = H + r'\check\tools\build_panel.py'
    with open(tool, encoding='utf-8') as f:
        text = f.read()
    c = ['hd2s_check.c', 'hd2s_cell.c', 'hd2s_storage.c', 'hd2s_flicker.c', 'hd2s_camera.c', 'hd2s_fm.c'] + [n for p in parts for n in p.C_FILES]
    inc = ['HD2CheckPages.inc', 'HD2CellPage.inc', 'HD2CameraPage.inc', 'HD2FmPage.inc'] + [n for p in parts for n in p.INC_FILES]
    for a, b in (("M = Path(__file__).resolve().parents[1]\ntool = M.parent /", "M = Path(%r)\ntool = Path(%r) /" % (S, H)),
                 ("'HD2CheckPages.inc')", ', '.join(map(repr, inc)) + ')'),
                 ("'hd2s_risky.c', 'hd2s_check.c')", ', '.join(map(repr, ['hd2s_risky.c', 'hd2s_check.c'] + [n for p in parts for n in p.C_FILES])) + ')'),
                 ("(?:NOTE|BY|USB|WHY|HC|GPS)_", "(?:NOTE|BY|USB|WHY|HC|GPS|CYDIA)_"),
                 ('("plistlib.dumps(table,"', '("H.parent / \'next\' / \'daemon-src\'", "Path(%r)"), ("plistlib.dumps(table,"' % (H.replace('\\', '/') + '/next/daemon-src')),
                 ("src / 'hd2s_check.c']", ', '.join('src / %r' % n for n in c) + ']')):
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    # the tool takes made\panel below its folder and writes out\panel below it
    os.makedirs(OUT + r'\panel', exist_ok=True)
    r = subprocess.run([sys.executable, '-B', '-c', 'import sys\nt, sys.argv = sys.stdin.read(), [%r]\nexec(compile(t, %r, "exec"), {"__file__": %r, "__name__": "__main__"})' % (tool, tool, tool)],
                       input=text, capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', 'PYTHONPATH': H + r'\tools'}, creationflags=PRIO | 0x08000000)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[-5000:])
    return OUT + r'\panel\HD2Settings.bundle'


def test():
    sys.path.insert(0, MADE)
    t = module(MADE + r'\texts.py').TABLES
    sys.path.remove(MADE)
    for lang, table in t.items():
        assert all(table[k] for k in table), lang
    with open(MADE + r'\HD2SettingsController.m', encoding='utf-8') as f:
        now = f.read()
    with open(BASE + r'\HD2SettingsController.m', encoding='utf-8') as f:
        was = f.read()

    def rows(x):
        return re.findall(r'\[self (?:hd2(?:Switch|Row|List|Button|Group):@"\w+"|hd2Text:@"\w+"\] target)', x)
    gone = module(S + r'\apn_edits.py').GONE if 'CELL_STORED' in t['English'] else ()
    left = iter(rows(now))
    lost = [x for x in rows(was) if x not in gone and x not in left]           # in the same order, new ones may be between
    assert not lost, lost
    print('texts: %d keys, %d languages; all %d rows of the page of today in the same order' % (len(t['English']), len(t), len(rows(was))))
    exe = OUT + r'\test_cydia.exe'
    env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
    for cmd in ([GCC, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-static', '-I', S + r'\panel', '-o', exe, S + r'\test\test_cydia.c', S + r'\panel\hd2s_cydia.c'], [exe]):
        r = subprocess.run(cmd, env=env, capture_output=True, text=True, creationflags=PRIO | 0x08000000)
        print((r.stdout + r.stderr).strip())
        if r.returncode:
            sys.exit(1)


a = sys.argv[1:]
if a == ['test']:
    test()
elif a[:1] == ['build']:
    sys.path.insert(0, H + r'\tools')
    import buildlock
    if buildlock.held():
        sys.exit('out\\BUILD.lock is there')
    source([])
    b = build([])
    if {n: sha(b + '\\' + n) for n in NAMES} != KNOWN:
        sys.exit('the page as it is does not come out as 01251147: tools or source have changed; nothing more built')
    print('page of today comes out the same, all 5 files')
    parts = [module(S + r'\page_edits.py')] + [module(os.path.abspath(x)) for x in a[1:]]
    source(parts)
    b = build(parts)
    got = {n: sha(b + '\\' + n) for n in NAMES}
    with open(S + r'\TESTED.json', 'w') as f:
        json.dump(got, f, indent=1)
    print('one bundle', got['HD2Settings'].upper(), os.path.getsize(b + r'\HD2Settings'), 'bytes')
else:
    sys.exit(__doc__)
