"""rehearse_icon_cache.py   card_icon_cache.py on a copy of release-pack\\ref + 320 MB storage, with Maps 1.2 and made-up stored icons: plan, write, again,
undo byte for byte, write again after a change of the phone; everything else compared. The copy (2.1 GB on C:) is deleted at the end"""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
D = r'D:/scratch\emu-apps\card'
I, into, STEP = D + r'\ios6', W + r'\cell\calls\card\into_storage.py', W + r'\maps\next\tools\card_icon_cache.py'
T, DATA, HELP = I + r'\ROOTFS.HFS', I + r'\HD2DATA.BIN', D + r'\helper_step.py'
MAPS, PERSIST = W + r'\maps\next\tools\card_maps_update.py', W + r'\cydia\tools\persist.py'
W_OK, FOLDER = 'WRITTEN AND READ BACK OK', '/private/var/mobile/Library/Caches/com.apple.IconsCache/'
OUT = ['org.htcleo.maps_Icon.png_Icon@2x.png-x-0', 'org.htcleo.maps_Icon.png_Icon@2x.png-x-2', 'com.apple.weather_defaultIcon-Celsius-0', 'org.htcleo.youtube_k[0]']
STAY = ['com.apple.mobilesafari_icon.png-x-0', 'com.apple.Maps_icon-0', 'org.htcleo.mapsother_Icon-0', '__system_version_info__']
good = True
CODE = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
W = %r
sys.path[:0] = [W + r'\\cell\\calls\\ios', W + r'\\music']
import steps as s
C, L = '/private/var/mobile/Library/Caches', '/private/var/mobile/Library/Preferences/'
I = C + '/com.apple.IconsCache'
def tree(c, d):
    for r in c.v.listdir(d):
        if r['type'] == 1:
            yield from tree(c, d + '/' + r['name'])
        else:
            yield d + '/' + r['name']
def plan(c, args):
    if '--made' in args:
        for d in (C, I):
            if not c.look(d):
                c.folder(d, 501, 501, 0o755)
        for k, n in enumerate(%r):
            c.file(I + '/' + n, bytes([k + 1]) * (14000 + k), 501, 501, 0o644)
        return 'made-up stored icons'
    if '--touch' in args:
        c.file(L + 'org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    names = [*tree(c, C), *tree(c, L.rstrip('/')), *tree(c, '/Applications/HD2Maps.app'), *tree(c, '/Applications/Weather.app')]
    json.dump({p: hashlib.sha256(c.v.read_file(p)).hexdigest() for p in names}, open(os.environ['HASHES'], 'w'))
    return None
s.run('', plan, ('--touch', '--made'))
''' % (W, OUT + STAY)


def py(*a, need='', **env):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = r.returncode == 0 and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), *[os.path.basename(x) for x in a[1:]], '|', t[-420 if ok else -1500:].replace('\n', ' / '), flush=True)


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def true(text, ok, more=''):
    global good
    good &= bool(ok)
    print('OK   ' if ok else 'WRONG', text, more, flush=True)


def hashes(name):
    py(into, 'run', HELP, T, need='already', HASHES=D + '\\' + name)
    with open(D + '\\' + name) as f:
        return json.load(f)


os.makedirs(I)
try:
    with open(HELP, 'w', encoding='utf-8') as f:
        f.write(CODE)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    root = sha(T)
    py(PERSIST, 'create', I, '--mb', '320', '--write')
    py(into, 'run', MAPS, T, '--write', need=W_OK, HD2_UNDO=D + r'\maps.undo')
    py(into, 'run', STEP, T, need='nothing to take out')
    py(into, 'run', HELP, T, '--made', '--write', need=W_OK, HD2_UNDO=D + r'\made.undo')
    was, data = hashes('was.json'), sha(DATA)
    py(into, 'run', STEP, T, need='PLAN OK: 4 stored icons out')
    true('plan wrote nothing', sha(DATA) == data)
    py(into, 'run', STEP, T, '--write', need=W_OK, HD2_UNDO=D + r'\a.undo')
    py(into, 'run', STEP, T, need='nothing to take out')
    now = hashes('now.json')
    true('exactly the 4 stored icons went, the rest as before', set(was) - set(now) == {FOLDER + n for n in OUT} and all(now[p] == was[p] for p in now)
         and all(FOLDER + n in now for n in STAY), '%d files' % len(now))
    py(PERSIST, 'check', I, need=' 0 damaged')
    py(into, 'undo', D + r'\a.undo', T, '--write', need='undone')
    true('undo byte for byte', sha(DATA) == data)
    py(into, 'run', HELP, T, '--touch', '--write', need=W_OK, HD2_UNDO=D + r'\touch.undo')
    py(into, 'run', STEP, T, '--write', need=W_OK, HD2_UNDO=D + r'\b.undo')
    py(PERSIST, 'check', I, need=' 0 damaged')
    true('ROOTFS.HFS as before', sha(T) == root)
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST' if good else 'NOT ALL RIGHT')
sys.exit(0 if good else 1)
