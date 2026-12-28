"""rehearse_page.py   card_page2.py on a copy of release-pack\\ref + 320 MB storage in a temporary folder, through into_storage.py, as on the card.
The copy gets the page of the phone (6A7A512A) first. Then: plan, write, again, one change in between, byte undo (must be refused), --old, again, storage check.
All five files are compared each time. The copy is deleted at the end. Run it through cell\\auto\\v2\\turn.py."""
import ctypes
import json
import os
import subprocess
import shutil
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
D = r'D:/scratch\emu-sim\card'
I, T = D + r'\ios6', D + r'\ios6\ROOTFS.HFS'
INTO, PERSIST, STEP = W + r'\cell\calls\card\into_storage.py', W + r'\cydia\tools\persist.py', S + r'\card_page2.py'
NAMES = list(json.load(open(S + r'\TESTED.json')))
HELP = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, %r)
import steps as s
B = '/System/Library/PreferenceBundles/HD2Settings.bundle/'
def plan(c, args):
    if '--touch' in args:
        c.file('/private/var/mobile/Library/Preferences/org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    if '--phone' in args:
        for n in %r:
            c.put(B + n.replace(chr(92), '/'), open(%r + n, 'rb').read())
        return 'the page of the phone'
    json.dump({n: hashlib.sha256(c.v.read_file(B + n.replace(chr(92), '/'))).hexdigest() for n in %r}, open(os.environ['HASHES'], 'w'))
    return None
s.run('', plan, ('--touch', '--phone'))
''' % (W + r'\cell\calls\ios', NAMES, S + '\\out\\panel\\HD2Settings.bundle\\', NAMES)
good = True


def py(*a, need='', bad=False, **env):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = (r.returncode != 0) == bad and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), *[os.path.basename(x) for x in a[1:]], '|', t[-300 if ok else -1500:].replace('\n', ' / '), flush=True)


def page_is(folder, word):
    global good
    py(INTO, 'run', H, T, need='already', HASHES=D + r'\now.json')
    with open(D + r'\now.json') as f:
        now = json.load(f)
    with open(folder + r'\TESTED.json') as f:
        ok = json.load(f) == now
    good &= ok
    print('OK   ' if ok else 'WRONG', 'all five files are', word, now['HD2Settings'][:8].upper(), flush=True)


H = D + r'\helper_step.py'
os.makedirs(I)
try:
    with open(H, 'w', encoding='utf-8') as f:
        f.write(HELP)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    py(PERSIST, 'create', I, '--mb', '320', '--write')
    py(INTO, 'run', H, T, '--phone', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u0')
    page_is(S, 'those of the phone')
    py(INTO, 'run', STEP, T, need='PLAN OK')
    page_is(S, 'still those of the phone')
    py(INTO, 'run', STEP, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\u1')
    page_is(W + r'\cydia\apn-sim', 'the new ones')
    py(INTO, 'run', STEP, T, need='already installed')
    py(INTO, 'run', H, T, '--touch', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u2')
    py(INTO, 'undo', D + r'\u1', T, '--write', need='written since', bad=True)
    page_is(W + r'\cydia\apn-sim', 'still the new ones')
    py(INTO, 'run', STEP, T, '--old', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u3')
    page_is(S, 'those of the phone again')
    py(INTO, 'run', STEP, T, '--old', need='already installed')
    py(PERSIST, 'check', I, need=' 0 damaged')
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST' if good else 'NOT ALL RIGHT')
sys.exit(not good)
