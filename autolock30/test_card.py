"""test_card.py    the card step exactly as on the card, on the folder card out\\card: dry run, write, again, read back, undo byte for byte, --apple"""
import hashlib
import os
import plistlib
import subprocess
import sys
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
C = S + r'\out\card\ios6'
R, D, U = C + r'\ROOTFS.HFS', C + r'\HD2DATA.BIN', S + r'\out\folder.undo'
sys.path[:0] = [W + r'\cydia\tools', W + r'\storage2', W + r'\tools', S, W + r'\hd2-settings\next\tools', W + r'\music']


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def go(*a, undo=None):
    env = dict(os.environ, PYTHONUTF8='1')
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = undo
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', env=env)
    print(r.returncode, (r.stdout + r.stderr).strip()[-700:], flush=True)
    return r.returncode, r.stdout


def look():
    import through as T
    from grow import Grow
    f, _ = T.open_target(R, None, False)
    v = Grow(f).v
    A = '/Applications/Preferences.app/'
    out = {'item': [x for x in plistlib.loads(v.read_file(A + 'General.plist'))['items'] if x.get('label') == 'AUTOLOCK'][0],
           'sb': plistlib.loads(v.read_file('/private/var/mobile/Library/Preferences/com.apple.springboard.plist'))}
    for l in ('English', 'zh_CN', 'zh_TW', 'Japanese', 'ar'):
        out[l] = {k[13:]: x for k, x in plistlib.loads(v.read_file(A + l + '.lproj/General~iphone.strings')).items() if k.startswith('HD2_')}
    p = '/private/var/mobile/Library/ConfigurationProfiles/PublicInfo'
    try:
        out['store'] = plistlib.loads(v.read_file(p + '/EffectiveUserSettings.plist')), v.perms(v.lookup(p + '/EffectiveUserSettings.plist')), v.perms(v.lookup(p))
    except FileNotFoundError:
        out['store'] = None
    f.close()
    return out


IN, STEP, P = W + r'\cell\calls\card\into_storage.py', S + r'\card_autolock.py', W + r'\cydia\tools\persist.py'
for x in (D, U):
    if os.path.exists(x):
        os.remove(x)
go(P, 'create', C, '--mb', '320', '--write')
base, was = sha(R), sha(D)
assert go(IN, 'run', STEP, R)[0] == 0 and sha(D) == was, 'dry run wrote'
assert go(IN, 'run', STEP, R, '--write', undo=U)[0] == 0 and sha(D) != was
for k, x in look().items():
    print(k, x)
assert 'already' in go(IN, 'run', STEP, R)[1]
assert go(P, 'check', C)[0] == 0
assert go(IN, 'undo', U, R, '--write')[0] == 0 and sha(D) == was, 'undo is not the same'
os.remove(U)
assert go(IN, 'run', STEP, R, '--write', undo=U)[0] == 0
os.remove(U)
assert go(IN, 'run', STEP, R, '--apple', '--write', undo=U)[0] == 0
x = look()
print('after --apple', x['item'], x['sb'], x['store'][0])
assert sha(R) == base
print('ALL AS IT MUST; ROOTFS.HFS untouched')
os.remove(U)
os.remove(D)
