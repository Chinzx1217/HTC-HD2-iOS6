"""make_daemon.py [src]   check\\daemon-src = b11\\daemon-src (only read) with switches.c in place of settings.c and trial.c, then built with
next\\tools\\build_daemon.py into check\\out\\daemon. src: only the source. Idle."""
import ctypes
import os
import shutil
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = os.path.dirname(C)
sys.path[:0] = [C + r'\daemon', S + r'\tools']
import buildlock  # noqa: E402
import switches_edits  # noqa: E402

FROM, TO = S + r'\b11\daemon-src', C + r'\daemon-src'
os.makedirs(TO, exist_ok=True)
for name in os.listdir(FROM):
    if name in switches_edits.GONE:
        continue
    with open(FROM + '\\' + name, 'rb') as f:
        t = f.read()
    eol = b'\r\n' if b'\r\n' in t else b'\n'
    for a, b in switches_edits.EDITS.get(name, ()):
        a, b = a.encode().replace(b'\n', eol), b.encode().replace(b'\n', eol)
        assert t.count(a) == 1, (name, t.count(a), a)
        t = t.replace(a, b)
    with open(TO + '\\' + name, 'wb') as f:
        f.write(t)
for path in (C + r'\daemon\switches.c', C + r'\daemon\leo_clean.h', C + r'\daemon\stdint.h', C + r'\kernel\leo_check.h', os.path.dirname(S) + r'\light\next\src\leo_light_look.h'):
    shutil.copyfile(path, TO + '\\' + os.path.basename(path))
print('made', TO)
if sys.argv[1:] == ['src']:
    sys.exit()
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
tool = S + r'\next\tools\build_daemon.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in (("'settings.c', 'trial.c', 'plain.c', 'helpers.c'", "'switches.c', 'plain.c', 'gps.c', 'helpers.c'"), ("(src / 'settings.c')", "(src / 'switches.c')")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, TO, C + r'\out\daemon']
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
