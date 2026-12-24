"""check2.py SCRATCH-DIR   tests apply.py without touching the tree: undo, old = new when leo_touch_slow is absent
(small_test output for every limit), the same test with leo_touch_slow=1, phone compile of IOS7LeoHIDTouch.cpp."""
import os
import re
import subprocess
import sys

sys.dont_write_bytecode = True
M = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, M)
import apply  # noqa: E402
import check  # noqa: E402

out = os.path.abspath(sys.argv[1])
new = apply.build()
back = dict(new)
for n, a, b in reversed(apply.EDITS):
    end = b'\r\n' if b'\r\n' in back[n][:3000] else b'\n'
    a, b = (s.encode().replace(b'\n', end) for s in (a, b))
    assert back[n].count(b) == 1
    back[n] = back[n].replace(b, a)
old = {n: open(apply.A + n, 'rb').read() for n in new}
print('undo gives the old files back:', back == old)


def result(name, files, defs=()):
    d = out + '\\' + name
    os.makedirs(d, exist_ok=True)
    # multi.h is copied too: its #include "leo_touch_tap.h" looks in its own folder first
    for n, t in ((apply.TAP, files[apply.TAP]), ('leo_touch_multi.h', open(apply.A + 'leo_touch_multi.h', 'rb').read()), (apply.HID, files[apply.HID])):
        with open(d + '\\' + n, 'wb') as f:
            f.write(t)
    exe = check.build(d, 'small_test.cpp', files[apply.HID], defs)
    r = subprocess.run([exe], env=check.env, capture_output=True, text=True, creationflags=0x40)
    if r.returncode or 'points/s' not in r.stdout:
        sys.exit('TEST FAILED ' + name + '\n' + r.stdout[-500:])
    return r.stdout


a, b, c = result('old', old), result('new', new), result('slow', new, ['-DSLOW=1'])
print('leo_touch_slow absent: all results as before:', a == b)
print('leo_touch_slow=1:\n' + c)

text = open(os.path.dirname(M) + r'\check.py', encoding='utf-8').read()
s = text[text.index('defs = '):text.index("env = dict(")]
s = s.replace("('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp')", "('IOS7LeoHIDTouch.cpp',)")
v = dict(CLANG=re.search(r"CLANG = r'(.*?)'", text)[1], IDLE=0x40, re=re, subprocess=subprocess, X=apply.W + r'\xnu-hd2\xnu', A=apply.A[:-1], out=out + r'\new')
v['E'], v['O'] = v['X'] + r'\BUILD\obj\EXPORT_HDRS', v['X'] + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
exec(s, v)
sys.exit('FAILED' if v['bad'] or a != b or back != old or a == c else print('ALL CHECKS OK'))
