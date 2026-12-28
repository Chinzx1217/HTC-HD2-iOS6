r"""back_2e39.py TARGET [--write]   /usr/lib/leo-search2.dylib on the card: F87DF277 back to 2E39261C (rows as before). TARGET = G: or a folder with
ios6\ROOTFS.HFS, ios6\HD2DATA.BIN and XNUNEW\zImage. Without --write: looks and checks, writes nothing.
The way that was rehearsed on 28 Dec: card_lib2.py --off --write with F87DF277, then card_lib2.py --write with 2E39261C, both through into_storage.py.
Each step is read back. Anything unexpected ends it. If it ends between the two, the phone starts with the old library 04D7F2FA; run it again to go on.
Undo files: undo-1228\back-1-TIME.undo and back-2-TIME.undo."""
import ctypes
import hashlib
import os
import subprocess
import sys
import time

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\cydia\tools', W + r'\wifi-panel\tools', W + r'\tools']
NEW = (H + r'\next\leo-search.dylib', 'f87df277d58b9e73928a4f11b7c11778d936ba4f0301ef9cfba43c83e5b3c3df')
BACK = (H + r'\out\leo-search.dylib', '2e39261c86c15572abacd553e73d3bfe41c4272a4cdecf289cfc07b7c4e6e835')
OFF = hashlib.sha256(b'switched off by card_lib2.py --off\n').hexdigest()
STEP, INTO, STORE = W + r'\libhash\card_lib2.py', W + r'\cell\calls\card\into_storage.py', W + r'\cydia\tools\persist.py'
UNDO = os.environ.get('HD2_BACK_UNDO') or W + r'\undo-1228'


def stop(text):
    sys.exit('STOP: ' + text)


def sha(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def on_card(target):
    """sha of the second and of the old library, as the phone would see them"""
    import hfs
    import persist as P
    place = P.Place(target)
    f = place.open()
    try:
        v = P.View(place.base(), f, journal=False)
        P.replay(v)
        vol, r = hfs.Volume(v), []
        for n in ('/usr/lib/leo-search2.dylib', '/usr/lib/leo-search.dylib'):
            try:
                r.append(hashlib.sha256(vol.read_file(n)).hexdigest())
            except FileNotFoundError:
                r.append('-')
        return r
    finally:
        f.close()


def call(want, *words, lib=None, undo=None):
    env = {k: v for k, v in os.environ.items() if k not in ('HD2_LIB2', 'HD2_LIB2_SHA', 'HD2_UNDO')}
    if lib:
        env['HD2_LIB2'], env['HD2_LIB2_SHA'] = lib
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B', '-X', 'utf8', *words], capture_output=True, text=True, encoding='utf-8', errors='replace', env=env,
                       creationflags=0x08000040)
    text = (r.stdout + r.stderr).strip()
    print(text[-700:], flush=True)
    if r.returncode or want not in text:
        stop('the step ended with %d, expected "%s"' % (r.returncode, want))


def main():
    a = sys.argv[1:]
    if not a or a[1:] not in ([], ['--write']):
        sys.exit(__doc__)
    write, t = a[1:] == ['--write'], a[0].rstrip('\\')
    for path, want in (NEW, BACK):
        if sha(path) != want:
            stop(path + ' is not the expected file')
    if not all(os.path.isfile(t + x) for x in (r'\XNUNEW\zImage', r'\ios6\ROOTFS.HFS', r'\ios6\HD2DATA.BIN')):
        stop('%s is not the HD2 card with HD2DATA.BIN' % t)
    with open(t + r'\XNUNEW\zImage', 'rb') as f:
        kernel = f.read()
    if any(bytes.fromhex(x[1]) not in kernel for x in (NEW, BACK)):
        stop('the kernel on the card does not know both libraries')
    here = t if len(t) == 2 else t + r'\ios6'                   # what persist.py calls the target
    image = t if len(t) == 2 else here + r'\ROOTFS.HFS'         # and into_storage.py
    lib, old = on_card(here)
    print('on the card now: leo-search2 %s, leo-search %s' % (lib[:8].upper(), old[:8].upper()), flush=True)
    if lib == BACK[1]:
        return print('ALL OK: 2E39261C is there already, nothing written')
    if lib not in (NEW[1], OFF):
        stop('leo-search2 is neither F87DF277 nor switched off')
    call('', STORE, 'check', here)
    now = time.strftime('%H%M%S')
    if lib == NEW[1]:
        call('PLAN OK', INTO, 'run', STEP, image, '--off', lib=NEW)
        if not write:
            return print('PLAN OK, nothing written. The second step can only be planned after the first. Now with --write')
        call('READ BACK OK', INTO, 'run', STEP, image, '--off', '--write', lib=NEW, undo=UNDO + r'\back-1-%s.undo' % now)
        if on_card(here) != [OFF, old]:
            stop('after the first step something else is on the card')
    call('PLAN OK', INTO, 'run', STEP, image)
    if not write:
        return print('PLAN OK, nothing written. Now with --write')
    call('READ BACK OK', INTO, 'run', STEP, image, '--write', undo=UNDO + r'\back-2-%s.undo' % now)
    if on_card(here) != [BACK[1], old]:
        stop('after the second step something else is on the card')
    call('', STORE, 'check', here)
    print('ALL OK: leo-search2 is 2E39261C again, leo-search %s untouched, storage checked, %s. Eject the card now.' % (old[:8].upper(), time.strftime('%H:%M:%S')))


main()
