"""check.py NEW-SCRATCH-DIR   before apply only: undo round trip, PC test, phone compile of the three changed sources.
Writes only into the scratch folder, which must not exist. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(HERE)), os.path.abspath(sys.argv[1])
os.makedirs(out)
sys.path.insert(0, HERE)
import apply  # noqa: E402

new = apply.build()
back = dict(new)
for path, a, b in reversed(apply.EDITS):
    eol = b'\r\n' if back[path].count(b'\r\n') * 2 > back[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
    assert back[path].count(b) == 1, (path, b[:60])
    back[path] = back[path].replace(b, a)
assert all(open(p, 'rb').read() == t for p, t in back.items())
print('undo round trip: OK', flush=True)
for p, t in new.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)

text = new[apply.AL].decode().replace('\r\n', '\n')
light = text[text.index('enum{LED_OFF,'):text.index('#include "IOS6LeoKeyVib.h"')].replace('#include "leo_check.h"\n', '')
command = text[text.index('extern "C" void ios6leo_led_command('):text.index('void ios6leo_register_alerts(')]
switch = light.index('/* the settings page.')
light = light[:switch] + light[light.index('/* sysctl kern.leocheck'):]
os.makedirs(out + r'\pc')
with open(out + r'\pc\light.inc', 'w', encoding='utf-8') as f:
    f.write(light + command)
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + out + r'\pc', HERE + r'\led_test.cpp',
                '-o', out + r'\led.exe'], env=env, check=True)
failed = subprocess.run([out + r'\led.exe'], env=env).returncode
sys.stdout.flush()

# the compile commands of standby\check.py, for these files
source = open(W + r'\standby\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
names = ('IOS6LeoAlerts.cpp', 'IOS6LeoUSBSerial.cpp', 'leo_touch_transport.c')
part, n = re.subn(r"for name in \(.*?\):\n", lambda m: 'for name in %r:\n' % (names,), part, count=1, flags=re.S)
assert n == 1
X = W + r'\xnu-hd2\xnu'
ns = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
          R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, ns)
sys.exit('FAILED' if failed | ns['failed'] else print('ALL OK'))
