"""rehearse.py   card_wifi_page.py and card_btquick.py on a copy of release-pack\\ref + 320 MB storage on C:, through into_storage.py, as on the card. The copy first
gets page A03726B6 (card_wifi.py's files of the morning, page out of HD2_PAGE). The copy is deleted at the end, also after a failure. Run it through cell\\auto\\v2\\turn.py."""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(S)
D = r'D:/scratch\emu-wifi-card'
I, T, H = D + r'\ios6', D + r'\ios6\ROOTFS.HFS', D + r'\helper_step.py'
INTO, PERSIST = W + r'\cell\calls\card\into_storage.py', W + r'\cydia\tools\persist.py'
PAGE, LIB = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle/HD2WiFiSettings', '/usr/lib/leo-btkeys.dylib'
OLD, NEW, QUICK = 'a03726b6', '3fe8743a', 'd1c7bfe8'
HELP = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, %r)
import steps as s
def plan(c, args):
    if '--touch' in args:
        c.file('/private/var/mobile/Library/Preferences/org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    if '--phone' in args:
        with open(os.environ['HD2_PAGE'], 'rb') as f:
            c.put(%r, f.read())
        return 'page of the phone'
    with open(os.environ['HASHES'], 'w') as f:
        json.dump([hashlib.sha256(c.v.read_file(p)).hexdigest()[:8] if c.look(p) else None for p in %r], f)
    return None
s.run('', plan, ('--touch', '--phone'))
''' % (W + r'\cell\calls\ios', PAGE, [PAGE, LIB])


def py(*a, need='', bad=False, **env):
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = (r.returncode != 0) == bad and need in t
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), *[os.path.basename(x) for x in a[1:]], '|', t[-260 if ok else -1500:].replace('\n', ' / '), flush=True)
    if not ok:
        raise SystemExit('stopped at the first thing that is not as it must')


def are(page, lib):
    py(INTO, 'run', H, T, need='already', HASHES=D + r'\now.json')
    with open(D + r'\now.json') as f:
        now = json.load(f)
    if now != [page, lib]:
        raise SystemExit('WRONG on the copy: %s, wanted %s' % (now, [page, lib]))
    print('OK    page %s, library %s' % (page, lib), flush=True)


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


with open(os.environ['HD2_PAGE'], 'rb') as f:
    assert hashlib.sha256(f.read()).hexdigest()[:8] == OLD
os.makedirs(I)
try:
    with open(H, 'w', encoding='utf-8') as f:
        f.write(HELP)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    first = sha(T)
    py(PERSIST, 'create', I, '--mb', '320', '--write')
    py(INTO, 'run', H, T, '--phone', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u0')
    are(OLD, None)
    n = 1
    for step, before, after in ((S + r'\card_wifi_page.py', (OLD, None), (NEW, None)), (S + r'\card_btquick.py', (NEW, None), (NEW, QUICK))):
        py(INTO, 'run', step, T, need='PLAN OK')
        are(*before)
        u = D + r'\u%d' % n
        py(INTO, 'run', step, T, '--write', need='READ BACK OK', HD2_UNDO=u)
        are(*after)
        py(INTO, 'run', step, T, need='already installed')
        py(INTO, 'undo', u, T, '--write')
        are(*before)
        py(PERSIST, 'check', I, need=' 0 damaged')
        py(INTO, 'run', step, T, '--write', need='READ BACK OK', HD2_UNDO=u + 'b')
        are(*after)
        n += 1
    py(INTO, 'run', H, T, '--touch', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u3')
    py(INTO, 'undo', D + r'\u2b', T, '--write', need='written since', bad=True)
    page = S + r'\card_wifi_page.py'
    py(INTO, 'run', page, T, '--old', '--write', need='READ BACK OK', HD2_OLD=D + r'\u1b.old', HD2_UNDO=D + r'\u4')
    are(OLD, QUICK)
    py(INTO, 'run', page, T, '--old', need='already installed', HD2_OLD=D + r'\u1b.old')
    py(PERSIST, 'check', I, need=' 0 damaged')
    assert sha(T) == first
    print('OK    ROOTFS.HFS untouched')
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST, copy deleted:', not os.path.exists(D))