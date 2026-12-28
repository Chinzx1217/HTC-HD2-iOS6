"""rehearse_old.py   on a copy of release-pack\\ref + 320 MB storage: radio, maps, weather, wifi written; one more change as the phone would make it;
undo by bytes must now be refused; then --old / --back of each, and every file compared with before. The copy is deleted at the end"""
import ctypes
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
D = r'D:/scratch\emu-apps\card'
I, into = D + r'\ios6', W + r'\cell\calls\card\into_storage.py'
T = I + r'\ROOTFS.HFS'
STEPS = [(W + r'\fm\tools\card_radio_update.py', '--old'), (W + r'\maps\next\tools\card_maps_update.py', '--old'),
         (W + r'\weather\yahoo\card_yahoo.py', '--back'), (W + r'\wifi-1228\card_wifi.py', '--old')]
good = True

# a card script of its own: "hash FILE" writes the hash of every file under the four places, "touch" makes one small file like the phone would
HELP = D + r'\helper_step.py'
CODE = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
W = %r
sys.path[:0] = [W + r'\\cell\\calls\\ios', W + r'\\music']
import steps as s
WEATHER = list(json.load(open(W + r'\\weather\\yahoo\\FILES.json')))
B = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle/'
def tree(c, d):
    for r in c.v.listdir(d):
        if r['type'] == 1:
            yield from tree(c, d + '/' + r['name'])
        else:
            yield d + '/' + r['name']
def plan(c, args):
    if '--touch' in args:
        c.file('/private/var/mobile/Library/Preferences/org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    names = [*tree(c, '/Applications/Radio.app'), *tree(c, '/Applications/HD2Maps.app'), *WEATHER, B + 'HD2WiFiSettings', B + 'Info.plist', s.DAEMON, '/Applications/Preferences.app/Settings.plist']
    json.dump({p: hashlib.sha256(c.v.read_file(p)).hexdigest() for p in names}, open(os.environ['HASHES'], 'w'))
    return None
s.run('', plan, ('--touch',))
''' % W


def py(*a, need='', bad=False, **env):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = (r.returncode != 0) == bad and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[2]) if a[2:] else os.path.basename(a[0]), *a[4:], '|', t[-330 if ok else -1500:].replace('\n', ' / '), flush=True)


def hashes(name):
    import json
    py(into, 'run', HELP, T, need='already', HASHES=D + '\\' + name)
    with open(D + '\\' + name) as f:
        return json.load(f)


def same(word, was, now):
    global good
    diff = [p for p in was if now.get(p) != was[p]]
    good &= not diff
    print('OK   ' if not diff else 'WRONG', word, diff or 'all %d files as before' % len(was), '; new files that stay:', [p for p in now if p not in was], flush=True)


os.makedirs(I)
try:
    with open(HELP, 'w', encoding='utf-8') as f:
        f.write(CODE)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    py(W + r'\cydia\tools\persist.py', 'create', I, '--mb', '320', '--write')
    was = hashes('was.json')
    for turn in ('from the files kept at the writing', 'from release-pack'):
        n = 'ab'[turn == 'from release-pack']
        for k, (step, _w) in enumerate(STEPS):
            py(into, 'run', step, T, '--write', need='WRITTEN AND READ BACK OK', HD2_UNDO=D + r'\%s%d.undo' % (n, k))
        if n == 'a':
            py(into, 'run', HELP, T, '--touch', '--write', need='WRITTEN AND READ BACK OK', HD2_UNDO=D + r'\touch.undo')
            py(into, 'undo', D + r'\a3.undo', T, '--write', need='written since', bad=True)
        for k, (step, word) in enumerate(STEPS):
            kept = {'HD2_OLD': D + r'\a%d.undo.old' % k} if n == 'a' and word == '--old' else {}
            py(into, 'run', step, T, word, '--write', need='WRITTEN AND READ BACK OK', HD2_UNDO=D + r'\back-%s%d.undo' % (n, k), **kept)
            py(into, 'run', step, T, word, need='already', **kept)
        same('old versions back, ' + turn, was, hashes('now-%s.json' % n))
    py(W + r'\cydia\tools\persist.py', 'check', I, need=' 0 damaged')
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST' if good else 'NOT ALL RIGHT')
