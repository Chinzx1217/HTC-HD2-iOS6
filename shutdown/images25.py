"""images25.py NEWLIB SHA8   (home's newest library, the first 8 or more places of its SHA-256)   out\\zImage-B25n -> four images, B22's boot words; both libraries (2E39261C and NEWLIB) in the two places:
B25-phone-wifimedia1          leo_modem2=1, leo_wifi_media=1   for the phone, only together with card_wifi_row.py --old
B25-phone-wifimedia0          leo_modem2=1, no leo_wifi_media  the way back
B25-phone-wifimedia1-modem2   leo_modem2=2, leo_wifi_media=1   for the SIM batch
B25-MWRITE-TEST               leo_modem2=1, leo_sd_mwrite=1, no leo_wifi_media   faster saving; emulator first, then one phone test alone
Then checks: every text of the patches is in it, only the words and the places differ from B25n."""
import hashlib
import os
import subprocess
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\tools']
import kargs  # noqa: E402

O = W + '\\out\\zImage-'
LIBS = ((W + r'\home1228\out\leo-search.dylib', '2E39261C'), (sys.argv[1], sys.argv[2].upper()))
assert len(LIBS[1][1]) >= 8
TEXTS = ('LEONIGHT', 'standby night', 'LEOSHUT', 'leo-cell: automatic step', 'ready by itself', 'LEO-LIB-PLACE-1', '/usr/lib/leo-search2.dylib',
         'leo-search: SpringBoard starts with', 'leo_modem2', 'leo-board: first backboardd waited', 'IOTRACE', 'leo_wifi_media', 'leo_sd_mwrite', 'not committed=')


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
assert 'leo_wifi_media' not in old and 'leo_iotrace' not in old and old.split().count('leo_modem2=1') == 1 and old.split().count('leo_sd_wide=0') == 1
one, tmp = O + 'B25-lib1.tmp', O + 'B25-lib2.tmp'
for path, start in LIBS:
    with open(path, 'rb') as f:
        assert hashlib.sha256(f.read()).hexdigest().upper().startswith(start), path
run(W + r'\libhash\libhash.py', 'fill', O + 'B25n', one, LIBS[0][0])
print(run(W + r'\libhash\libhash.py', 'fill', one, tmp, LIBS[1][0]))
base = words(O + 'B25n')[0]
wifi = old + ' leo_wifi_media=1'
for name, line in (('B25-phone-wifimedia1', wifi), ('B25-phone-wifimedia0', old),
                   ('B25-phone-wifimedia1-modem2', wifi.replace('leo_modem2=1', 'leo_modem2=2')),
                   ('B25-MWRITE-TEST', old + ' leo_sd_mwrite=1')):
    run(W + r'\tools\kargs.py', tmp, O + name, line)
    z, at, slot, have = words(O + name)
    assert have == line, 'boot words'
    assert len(z) == len(base), 'size'
    changed = [i for i in range(0, len(z), 4096) if z[i:i + 4096] != base[i:i + 4096]]
    place = z.find(b'LEO-LIB-PLACE-1\0')
    allowed = set(range(at // 4096, (at + slot - 1) // 4096 + 1)) | {place // 4096, (place + 151) // 4096}
    other = [i // 4096 for i in changed if i // 4096 not in allowed]
    print('%s %s\n   %d words, other pages changed: %s\n   texts missing: %s' % (
        name, hashlib.sha256(z).hexdigest().upper(), len(line.split()), other or 'none', [t for t in TEXTS if t.encode() not in z] or 'none'))
os.remove(one)
os.remove(tmp)
