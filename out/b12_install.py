"""b12_install.py [G:] [--write] [--kernel air|full]
B12 over C + B11 + back (b10_install.py --kernel gps, b11_install.py, b11_add.py back): the kernel with leo_air=1, airplane mode, and the page and daemon with Hardware Check.
--kernel full = without airplane mode.
Without --write: check only, nothing changes. G: is the phone's card in Mass Storage. Stops at the first error.
Undo file: out/undo-b12-1-airplane.bin, undo-b12-2-page.bin; the lines for going back stand in out/B12-UNDO.txt; use them before any undo of B11."""
import ctypes
import hashlib
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = [
    (r'out\zImage-B12air', '7fccf0cc1159dadef7791b843479327800940ab79312949b8540c289bd0dc396'),
    (r'out\zImage-B12full', '98150fd77860ab9efa439fbd2f4fa5910820f792a5ad87546c6ee6e5b97f8525'),
    (r'statusbar\tools\card_airplane.py', 'b4b35823d08378a1b84ae501799b9348ebb0aab09217767a1cadd254819faa4d'),
    (r'out\zImage-B11full', '86390883ac545d89b960868d8bd5b12685908ba066c809e9cbc5e6d0f4b96e3c'),
    (r'out\b10_step.py', 'baf4dbbaa5cdcfa69761bda92c281a993916964037a243b0d8e95a98d5c8d13c'),
    (r'tools\sd_install.py', 'e395e3b0333a296bb8d4e170a1274409ffb9a0978a1d7f2c8a87c74acac52f82'),
    (r'tools\undo.py', '7d1e752be191c0f483878aa6bc17aeb27a724958458e5136c3f3745e50cb083c'),
    (r'music\hfs_add.py', '007ae9b49f31ecb43e25f4878d7515c1ce791a678140f85a98343b9abb0f4450'),
    (r'hd2-settings\next\tools\grow.py', '05c7f6c3c280f33ad9107659efae445dd8edd7061747f42be20904c1332960d6'),
    (r'hd2-settings\b8\tools\card_calibrate.py', '3d8ddade499c2cafc80bf72836b2bc9efced42ca279f68249c74258e19a8a378'),
    (r'hd2-settings\check\tools\card_page.py', '4cf23cbacfd2792372ee3b020ea60c96dfc2bcf16c7e45578e8164ffb9f6237d'),
    (r'wifi-panel\tools\rootfs_patch.py', '8efadc56d8dbaa449c843b2e91724817ca344e593cd96af6cd53aede87eb118b'),
    (r'hd2-settings\check\out\daemon\leo-wifi-dhcp', '67b399d18130a38d5455c3ec5e4dd5ad845d84ec96d8817915e952c352b0c458'),
    (r'hd2-settings\check\out\made\Info.plist', 'bc62cb007708a11f24d6595650cc34677fa86a12db60e04bcda592a3521543de'),
    (r'hd2-settings\check\out\panel\BUILD.json', '5d81595994c92784caa0f6973833d4d00f1d82049bf6720a8cd79903b7ef343e'),
    (r'hd2-settings\check\out\panel\HD2Settings.png', '19f79cfee13dd728e423b1e841e8b22beb1c6e887efd79de02ebdee19049e6ee'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\HD2Settings', '524fa74c37c9400e25afa62d342b09b401a68720605b97e8dbe94c584ee35cc9'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\Info.plist', 'bc62cb007708a11f24d6595650cc34677fa86a12db60e04bcda592a3521543de'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\English.lproj\HD2Settings.strings', '711db432d8b28285b2522397c5da9813ee35e3b6bd76f3847ab8dbfa7159db87'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\Japanese.lproj\HD2Settings.strings', 'eacc951f521ef4f2611b5964099483b1563cc546415f88be08fabcfcad3b820d'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\zh_CN.lproj\HD2Settings.strings', '9b7492dfd4318f8b5079fa914a7d4afbbaf80507d3595bfc9327cd60e4a2fb2c'),
    (r'hd2-settings\check\out\panel\HD2Settings.bundle\zh_TW.lproj\HD2Settings.strings', '1f93aabcc3481cfb1f53a438418ef1fc19e424f883db5d2a56dd830b34074b9a'),
]
KERNEL = {'air': 'zImage-B12air', 'full': 'zImage-B12full'}
KEEP = os.environ.get('B10_UNDO_DIR') or W + r'\out'                                 # another folder only for tests on a copy
ON_PHONE = '1d713c64fb3fd641838ad01c058b63c19261fc9cc9229a947d54276a581b9560'         # B8phm, 18:02:58
a = sys.argv[1:]
parts = a[a.index('with') + 1:] if 'with' in a else []
a = a[:a.index('with')] if 'with' in a else a
k = a[a.index('--kernel') + 1] if '--kernel' in a else 'air'
a = [x for i, x in enumerate(a) if x != '--kernel' and (not i or a[i - 1] != '--kernel')]
disk = (a and a[0][:2]) if a and not a[0].startswith('-') else 'G:'
write = '--write' in a
if set(a) - {'--write', disk} or k not in KERNEL or parts:
    sys.exit(__doc__)


def stop(text):
    sys.exit('STOP: ' + text)


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


zimage, rootfs = W + '\\out\\' + KERNEL[k], disk + r'\ios6\ROOTFS.HFS'
DONE = ('PLAN OK', 'already installed', 'nothing to do')
STEPS = ([('airplane', [W + r'\statusbar\tools\card_airplane.py', disk], DONE)] if k == 'air' else []) + [('page', [W + r'\hd2-settings\check\tools\card_page.py', disk], DONE)]


def run(args, undo=None):
    env = {**os.environ, 'PYTHONIOENCODING': 'utf-8'}
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B'] + ([W + r'\out\b10_step.py'] if undo else []) + args, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace')
    return r.returncode, (r.stdout + r.stderr).strip()


# ---- checks, nothing is written ----
for f, want in FILES:
    if sha(W + '\\' + f) != want:
        stop('%s is not the file that was tested; nothing written' % f)
print('files on the PC: all %d as tested' % len(FILES))
if not os.path.isfile(disk + r'\XNUNEW\zImage') or not os.path.isfile(rootfs):
    stop('%s is not the HD2 card' % disk)
if os.path.exists(disk + r'\ios6\HD2DATA.BIN'):
    stop('permanent storage is on the card')
there = sha(disk + r'\XNUNEW\zImage')
OLD = {'86390883ac545d89b960868d8bd5b12685908ba066c809e9cbc5e6d0f4b96e3c': 'zImage-B11full'}.get(there)
if not OLD:
    stop('the kernel on the card is not B11full: ' + there)
print('kernel on the card: ' + OLD)
undo_files = ['%s\\undo-b12-%d-%s.bin' % (KEEP, i + 1, n) for i, (n, _c, _o) in enumerate(STEPS)]
for u in undo_files:
    if os.path.exists(u):
        stop(u + ' exists already; nothing written')
for name, cmd, ok in STEPS:
    code, text = run(cmd)
    print('check %-8s %s' % (name, [x for x in text.splitlines() if x][-1:] or ''), flush=True)
    if code or not any(x in text for x in ok):
        stop('check of %s failed; nothing written\n%s' % (name, text[-1500:]))
if not write:
    print('ALL CHECKS OK, nothing written. The same line with --write installs.')
    sys.exit()

# ---- write: kernel, library, optional parts, page last ----
back = []


def note():
    with open(KEEP + r'\B12-UNDO.txt', 'w', encoding='utf-8') as f:
        f.write('Going back after b12_install.py, in this order, before anything else is written to ROOTFS.HFS (HD2_UNDO not set):\n'
                + '\n'.join(back[::-1]) + '\nIf undo.py says "changed by something else" (the phone wrote to it), put only the kernel back: B11full works\n'
                'with the new page and with the airplane files.\n')


code, text = run([W + r'\tools\sd_install.py', disk, 'XNUNEW=' + zimage])
back.append('python -B "%s\\tools\\sd_install.py" %s "XNUNEW=%s\\out\\%s"' % (W, disk, W, OLD))
note()
if code or sha(disk + r'\XNUNEW\zImage') != sha(zimage):
    stop('kernel: %s\nPut the old one back: %s' % (text[-1500:], back[0]))
print('kernel %s written, read back equal' % KERNEL[k], flush=True)
for (name, cmd, _ok), undo in zip(STEPS, undo_files):
    code, text = run(cmd + ['--write'], undo)
    if os.path.exists(undo):
        back.append('python -B "%s\\tools\\undo.py" "%s" %s --write' % (W, undo, rootfs))
        note()
    if code or not ('WRITTEN AND READ BACK OK' in text or 'already installed' in text):
        print('\n'.join(back[::-1]))
        stop('%s failed; the lines above go back\n%s' % (name, text[-1500:]))
    print('%-8s written, read back OK' % name, flush=True)
code, text = run(STEPS[-1][1])
if code or 'already installed' not in text:
    print('NOTE: the last look at the page says: ' + text[-300:])
print('INSTALLED. Undo list: ' + KEEP + r'\B12-UNDO.txt')
