"""check.py   compiles the two changed files as the phone's kernel build does, only here in next3\\out. Idle."""
import os
import shutil
import sys

N = os.path.dirname(os.path.abspath(__file__))
P = os.path.dirname(N) + r'\next\check.py'
with open(P, encoding='utf-8') as f:
    t = f.read()
t = t[:t.index("\nwith open(C + r'\\camera_test.cpp'")]
for a, b in (("('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp', 'kern_exec.c')", "('IOS6LeoPhotoIntegrity.cpp', 'ubc_subr.c')"),
             ("cmd += ['-I' + O % part,", "cmd += IDENT * (not c) + ['-I' + out, '-I' + O % part, '-idirafter', X + r'\\bsd',"), (r"r'\out\check'", r"r'\out'")):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
os.makedirs(N + r'\out\sys', exist_ok=True)
import subprocess  # noqa: E402
subprocess.run([sys.executable, '-B', N + r'\apply.py', 'out', N + r'\out'], check=True)
shutil.move(N + r'\out\leo_camera_identity.h', N + r'\out\sys\leo_camera_identity.h')
sys.argv = [P]
exec(compile(t, N + r'\check.py', 'exec'), {'__name__': '__main__', '__file__': N + r'\check.py'})
