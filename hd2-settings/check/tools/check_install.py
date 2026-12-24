"""check_install.py G: [--write]   only the page "HTC HD2" with Hardware Check and its leo-wifi-dhcp, as an own step on top of B12 with B11's page.
Without --write: check only, nothing changes. G: is the phone's card in Mass Storage. The kernel stays as it is.
Undo file: out\\undo-check-page.bin; the way back is printed. Undo it before any undo of B12 or B11. Idle priority.
Not for the phone before the emulator test on B12 has passed."""
import ctypes
import hashlib
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(C))
KEEP = os.environ.get('B10_UNDO_DIR') or W + r'\out'                 # another folder only for tests on a copy
KERNELS = {'98150fd77860ab9efa439fbd2f4fa5910820f792a5ad87546c6ee6e5b97f8525': 'B12full'}
FILES = [(r'out\b10_step.py', 'baf4dbbaa5cdcfa69761bda92c281a993916964037a243b0d8e95a98d5c8d13c'),
         (r'tools\undo.py', '7d1e752be191c0f483878aa6bc17aeb27a724958458e5136c3f3745e50cb083c'),
         (r'music\hfs_add.py', '007ae9b49f31ecb43e25f4878d7515c1ce791a678140f85a98343b9abb0f4450'),
         (r'wifi-panel\tools\rootfs_patch.py', '8efadc56d8dbaa449c843b2e91724817ca344e593cd96af6cd53aede87eb118b'),
         (r'hd2-settings\next\tools\grow.py', '05c7f6c3c280f33ad9107659efae445dd8edd7061747f42be20904c1332960d6'),
         (r'hd2-settings\b8\tools\card_calibrate.py', '3d8ddade499c2cafc80bf72836b2bc9efced42ca279f68249c74258e19a8a378'),
         (r'hd2-settings\check\tools\card_page.py', '4cf23cbacfd2792372ee3b020ea60c96dfc2bcf16c7e45578e8164ffb9f6237d'),
         (r'hd2-settings\check\out\daemon\leo-wifi-dhcp', '67b399d18130a38d5455c3ec5e4dd5ad845d84ec96d8817915e952c352b0c458'),
         (r'hd2-settings\check\out\panel\HD2Settings.png', '19f79cfee13dd728e423b1e841e8b22beb1c6e887efd79de02ebdee19049e6ee'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\HD2Settings', '524fa74c37c9400e25afa62d342b09b401a68720605b97e8dbe94c584ee35cc9'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\Info.plist', 'bc62cb007708a11f24d6595650cc34677fa86a12db60e04bcda592a3521543de'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\English.lproj\HD2Settings.strings', '711db432d8b28285b2522397c5da9813ee35e3b6bd76f3847ab8dbfa7159db87'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\Japanese.lproj\HD2Settings.strings', 'eacc951f521ef4f2611b5964099483b1563cc546415f88be08fabcfcad3b820d'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\zh_CN.lproj\HD2Settings.strings', '9b7492dfd4318f8b5079fa914a7d4afbbaf80507d3595bfc9327cd60e4a2fb2c'),
         (r'hd2-settings\check\out\panel\HD2Settings.bundle\zh_TW.lproj\HD2Settings.strings', '1f93aabcc3481cfb1f53a438418ef1fc19e424f883db5d2a56dd830b34074b9a')]


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def run(args, undo=None):
    env = {**os.environ, 'PYTHONIOENCODING': 'utf-8'}
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B'] + args, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace')
    print((r.stdout + r.stderr).strip(), flush=True)
    return r.returncode, r.stdout


a = sys.argv[1:]
if not a or len(a[0].rstrip('\\')) != 2 or set(a[1:]) - {'--write'}:
    sys.exit(__doc__)
disk, undo, step = a[0][:2], KEEP + r'\undo-check-page.bin', C + r'\tools\card_page.py'
for f, want in FILES:
    if sha(W + '\\' + f) != want:
        sys.exit('STOP: %s is not the file that was tested; nothing written' % f)
print('files on the PC: all %d as tested' % len(FILES))
if not os.path.isfile(disk + r'\XNUNEW\zImage') or not os.path.isfile(disk + r'\ios6\ROOTFS.HFS'):
    sys.exit('STOP: %s is not the HD2 card' % disk)
if sha(disk + r'\XNUNEW\zImage') not in KERNELS:
    sys.exit('STOP: the kernel on the card is not B12full; nothing written')
if os.path.exists(disk + r'\ios6\HD2DATA.BIN') or os.path.exists(disk + r'\HD2DATA.BIN'):
    sys.exit('STOP: permanent storage is on the card')
code, text = run([step, disk])
if code or not ('PLAN OK' in text or 'already installed' in text):
    sys.exit('STOP: the check failed; nothing written')
if 'already installed' in text or '--write' not in a:
    print('nothing written')
    sys.exit()
if os.path.exists(undo):
    sys.exit('STOP: %s exists already; nothing written' % undo)
code, text = run([W + r'\out\b10_step.py', step, disk, '--write'], undo)
print('way back: python -B "%s\\tools\\undo.py" "%s" %s\\ios6\\ROOTFS.HFS --write' % (W, undo, disk))
if code or 'WRITTEN AND READ BACK OK' not in text:
    sys.exit('STOP: writing failed; use the line above')
code, text = run([step, disk])
if code or 'already installed' not in text:
    sys.exit('STOP: the last look does not say "already installed"; use the line "way back"')
print('INSTALLED: Hardware Check')
