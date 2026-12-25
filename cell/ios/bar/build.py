"""build.py   check.py, then leo-wifi-dhcp from cell\\ios\\out\\daemon-src (F2 + the patch) into cell\\ios\\out\\daemon, with the build of b13\\f2\\make.py
(its list of files; it stays as it is). First F2 itself is built from its own unchanged source: it has to come out as the daemon that is
known, else the tools have changed. Idle, one compiler; ends if out\\BUILD.lock is there."""
import ctypes
import hashlib
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
IOS = os.path.dirname(HERE)
W = os.path.dirname(os.path.dirname(IOS))
S = W + r'\hd2-settings'
sys.path.insert(0, S + r'\tools')
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
subprocess.run([sys.executable, '-B', HERE + r'\check.py'], check=True)
F2 = 'b8dc9a1e97fb9cd4b6f79570bab61d7ed78fec93894a947f544860e7daa56ea7'
PART = r'''
import sys
src, out, tool = sys.argv[1:4]
text = open(tool, encoding='utf-8').read()
for a, b in (("'settings.c', 'trial.c', 'plain.c', 'helpers.c'", "'switches.c', 'plain.c', 'gps.c', 'keychain.c', 'brightness.c', 'helpers.c'"), ("(src / 'settings.c')", "(src / 'switches.c')")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, src, out]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
'''
for src, name in ((S + r'\b13\f2\daemon-src', 'daemon-f2'), (IOS + r'\out\daemon-src', 'daemon')):
    out = IOS + '\\out\\' + name
    os.makedirs(out, exist_ok=True)
    subprocess.run([sys.executable, '-B', '-c', PART, src, out, S + r'\next\tools\build_daemon.py'], check=True)
    with open(out + r'\leo-wifi-dhcp', 'rb') as f:
        h = hashlib.sha256(f.read()).hexdigest()
    print(name, h, flush=True)
    if name == 'daemon-f2' and h != F2:
        sys.exit('F2 does not come out as it was: the tools or its source have changed; nothing built')
