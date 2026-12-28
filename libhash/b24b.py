"""b24b.py NEWLIB SHA256 [NAME]   out\\zImage-B24-phone -> out\\zImage-NAME (B24b-phone): NEWLIB in the second free place, nothing else changed. No build."""
import hashlib
import os
import subprocess
import sys
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\tools']
sys.dont_write_bytecode = True
import kargs  # noqa: E402
if len(sys.argv) < 3 or len(sys.argv[2]) != 64:
    sys.exit(__doc__)
lib, want = sys.argv[1], sys.argv[2].upper()
src, out = W + r'\out\zImage-B24-phone', W + '\\out\\zImage-' + (sys.argv[3] if sys.argv[3:] else 'B24b-phone')


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest().upper()


if sha(src) != 'FF23A38436BA66EAFD3307F3E4940D0C2C89EAAFF981D61D55E34F5394293C1A' or sha(lib) != want or os.path.exists(out):
    sys.exit('STOP: B24-phone or the library is not the expected file, or %s is there already' % out)
r = subprocess.run([sys.executable, '-X', 'utf8', '-B', W + r'\libhash\libhash.py', 'fill', src, out, lib], capture_output=True, text=True, creationflags=0x08000040)
print(r.stdout + r.stderr)
if r.returncode:
    sys.exit('STOP: not filled')
a, b = open(src, 'rb').read(), open(out, 'rb').read()
at, slot = kargs.find(b)
diff = [i for i in range(len(a)) if a[i] != b[i]]
place = a.find(b'LEO-LIB-PLACE-1\0') + 76
assert len(a) == len(b) and place <= diff[0] and diff[-1] < place + 76 and a[at:at + slot] == b[at:at + slot]
assert bytes.fromhex('2e39261c86c15572abacd553e73d3bfe41c4272a4cdecf289cfc07b7c4e6e835') in b and bytes.fromhex(want) in b
print('only the second place differs; boot words the same (leo_modem2=1: %s)' % (b' leo_modem2=1' in b[at:at + slot]))
print(out, sha(out))
