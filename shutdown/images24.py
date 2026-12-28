"""images24.py   out\\zImage-B24n -> zImage-B24-phone (leo_modem2=1) and zImage-B24-phone2 (leo_modem2=2): B22's boot words, home's library
2E39261C in the first free place; then checks: every text of the patches is in it, only the words and the place differ from B24n."""
import hashlib
import os
import subprocess
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\tools']
import kargs  # noqa: E402

O = W + '\\out\\zImage-'
LIB = W + r'\home1228\out\leo-search.dylib'
TEXTS = ('LEONIGHT', 'standby night', 'LEOSHUT', 'leo-cell: automatic step', 'ready by itself', 'LEO-LIB-PLACE-1', '/usr/lib/leo-search2.dylib',
         'leo-search: SpringBoard starts with', 'leo_modem2')


def words(path):
    with open(path, 'rb') as f:
        z = f.read()
    at, slot = kargs.find(z)
    return z, at, slot, z[at:at + slot].split(b'\0')[0].decode()


def run(*a):
    r = subprocess.run([sys.executable, '-X', 'utf8', '-B', *a], capture_output=True, text=True, creationflags=0x08000040)
    if r.returncode:
        sys.exit('STOP: %s\n%s%s' % (a, r.stdout, r.stderr))
    return r.stdout.strip()


old = words(O + 'B22-phone')[3]
assert old.split().count('leo_modem2=1') == 1 and old.split().count('leo_sd_wide=0') == 1
tmp = O + 'B24-lib.tmp'
print(run(W + r'\libhash\libhash.py', 'fill', O + 'B24n', tmp, LIB))
base = words(O + 'B24n')[0]
for name, line in (('B24-phone', old), ('B24-phone2', old.replace('leo_modem2=1', 'leo_modem2=2')),
                   ('B24-SD4BIT-TEST', old.replace('leo_sd_wide=0', 'leo_sd_wide=1'))):
    run(W + r'\tools\kargs.py', tmp, O + name, line)
    z, at, slot, have = words(O + name)
    assert have == line, 'boot words'
    assert len(z) == len(base), 'size'
    changed = [i for i in range(0, len(z), 4096) if z[i:i + 4096] != base[i:i + 4096]]
    place = z.find(b'LEO-LIB-PLACE-1\0')
    allowed = set(range(at // 4096, (at + slot - 1) // 4096 + 1)) | {place // 4096, (place + 75) // 4096}
    other = [i // 4096 for i in changed if i // 4096 not in allowed]
    print('%s %s\n   %d words, other pages changed: %s\n   texts missing: %s' % (
        name, hashlib.sha256(z).hexdigest().upper(), len(line.split()), other or 'none', [t for t in TEXTS if t.encode() not in z] or 'none'))
os.remove(tmp)
