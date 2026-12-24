"""apply2.py [check | write [my-lock] | out DIR]   from the tree with apply.py in it to the corrected state:
leo_touch_transport.c goes back exactly to its B2 text; IOS6LeoAccel.h and IOS6LeoCompass.h keep the recovery and are
only checked. Check only by default. Refuses while out\\BUILD.lock exists, unless `my-lock` says the lock is yours."""
import hashlib
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply  # noqa: E402

B2 = '8690b3b03501b949a5848f70a14662e540776fa85ed156ac6c79ecf9196691e8'  # sha256 of leo_touch_transport.c in b2\m

args = sys.argv[1:] or ['check']
if args[0] not in ('check', 'write', 'out') or (args[0] == 'out' and len(args) != 2):
    sys.exit(__doc__)
files = {}
for n in (apply.BUS, apply.ACC, apply.MAG):
    with open(apply.W + apply.A + n, 'rb') as f:
        files[n] = f.read()
for name, old, new in reversed(apply.EDITS):
    t = files[name]
    end = b'\r\n' if b'\r\n' in t[:3000] else b'\n'
    a, b = (s.encode().replace(b'\n', end) for s in (new, old))
    if t.count(a) != 1:
        sys.exit('NOTHING WRITTEN: %s is not in the state apply.py left it in: %r' % (name, a[:70]))
    if name == apply.BUS:
        files[name] = t.replace(a, b)
if hashlib.sha256(files[apply.BUS]).hexdigest() != B2:
    sys.exit('NOTHING WRITTEN: the result is not the B2 leo_touch_transport.c')
if args[0] == 'out':
    for n, t in files.items():
        with open(os.path.join(args[1], n), 'wb') as f:
            f.write(t)
elif args[0] == 'write':
    if os.path.exists(apply.W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    with open(apply.W + apply.A + apply.BUS, 'wb') as f:
        f.write(files[apply.BUS])
print(args[0], 'OK: leo_touch_transport.c = B2; both sensor headers keep the recovery')
