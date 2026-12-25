"""make.py [net]   PC test, then gps\\xtra\\out\\leo-xtra with wifi-panel's build_dhcpd.py, which stays as it is (same compiler and signature as
leo-wifi-dhcp, own identifier, no entitlements). `net` = also ask the four servers once, with the program's own question, and test their
answers. Ends if out\\BUILD.lock is there. Idle, one compiler at a time."""
import ctypes
import hashlib
import os
import re
import shutil
import socket
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, W + r'\hd2-settings\tools', W + r'\wifi-panel\tools']
import apply_xtra  # noqa: E402
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
OUT = HERE + r'\out'
SRC = OUT + r'\src'
os.makedirs(SRC, exist_ok=True)
for name in ('xtra.c', 'xtra.h', 'main.c'):
    shutil.copyfile(HERE + '\\src\\' + name, SRC + '\\' + name)
for name in ('cf_abi.h', 'runtime_abi.h', 'entry.c'):
    shutil.copyfile(W + '\\hd2-settings\\b13\\g\\daemon-src\\' + name, SRC + '\\' + name)
head = apply_xtra.read(apply_xtra.HEADS[0]).replace(b'\r\n', b'\n')       # with the patch, whether the tree has it or not
if b'leo_xtra_state' not in head:
    assert head.count(apply_xtra.HEAD_OLD.encode()) == 1
    head = head.replace(apply_xtra.HEAD_OLD.encode(), apply_xtra.HEAD_NEW.encode())
with open(SRC + r'\leo_gps.h', 'wb') as f:
    f.write(head)

GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
k = dict(env=env, creationflags=0x40 | 0x08000000)
exe, answers = OUT + r'\test_xtra.exe', []
subprocess.run([GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-I', SRC, '-static', '-o', exe, HERE + r'\test_xtra.c', SRC + r'\xtra.c'], check=True, **k)
if sys.argv[1:] == ['net']:
    with open(HERE + r'\src\main.c', encoding='utf-8') as f:
        t = f.read()
    ask = re.search(r'"(GET /xtra.bin.*?)", servers', t).group(1).replace('\\r\\n', '\r\n')
    for i, host in enumerate(re.findall(r'"([a-z0-9.]+\.net)"', t)):
        with socket.create_connection((host, 80), 20) as s:
            s.sendall((ask % host).encode())
            b = b''.join(iter(lambda: s.recv(65536), b''))
        answers.append(OUT + r'\answer%d.bin' % i)
        with open(answers[-1], 'wb') as f:
            f.write(b)
r = subprocess.run([exe] + answers, capture_output=True, text=True, timeout=60, **k)
for a in answers:
    os.remove(a)
print(r.stdout.strip())
if r.returncode:
    sys.exit('the test failed, nothing built for the phone')

tool = W + r'\wifi-panel\tools\build_dhcpd.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in (("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", "SRC = Path(%r)" % SRC),
             ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.xtra\\0'"),
             ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
             ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('xtra.c', 'main.c', 'entry.c')"),
             ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-xtra').write_bytes(data)"),
             ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-xtra.unsigned'")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, OUT]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
with open(OUT + r'\leo-xtra', 'rb') as f:
    print('leo-xtra sha256', hashlib.sha256(f.read()).hexdigest())
