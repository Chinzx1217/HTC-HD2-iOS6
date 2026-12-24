"""make_daemon.py [src]   mem\\daemon-src = b8\\daemon-src (B7's daemon with "Renew Lease", only read) + mem\\daemon (GPS), then built with
next\\tools\\build_daemon.py into mem\\out\\daemon. src: only the source. Other parts that need the daemon: add their EDITS below. Idle."""
import ctypes
import os
import shutil
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
M = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = os.path.dirname(M)
sys.path[:0] = [M + r'\daemon', S + r'\tools']
import buildlock  # noqa: E402
import gps_edits  # noqa: E402

FROM, TO = S + r'\b8\daemon-src', M + r'\daemon-src'
os.makedirs(TO, exist_ok=True)
for name in os.listdir(FROM):
    with open(FROM + '\\' + name, 'rb') as f:
        t = f.read()
    eol = b'\r\n' if b'\r\n' in t else b'\n'
    for part in (gps_edits.EDITS,):
        for a, b in part.get(name, ()):
            a, b = a.encode().replace(b'\n', eol), b.encode().replace(b'\n', eol)
            assert t.count(a) == 1, (name, a)
            t = t.replace(a, b)
    with open(TO + '\\' + name, 'wb') as f:
        f.write(t)
shutil.copyfile(M + r'\daemon\gps.c', TO + r'\gps.c')
shutil.copyfile(M + r'\kernel\leo_gps.h', TO + r'\leo_gps.h')
print('made', TO)
if sys.argv[1:] == ['src']:
    sys.exit()
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
tool = S + r'\next\tools\build_daemon.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
a = "'plain.c', 'helpers.c'"
assert text.count(a) == 1
sys.argv = [tool, TO, M + r'\out\daemon']
exec(compile(text.replace(a, "'plain.c', 'gps.c', 'helpers.c'"), tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
