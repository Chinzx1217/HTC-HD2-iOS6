"""build_airplane.py   PC test of the logic, then statusbar\\out\\leo-airplane with wifi-panel's build_dhcpd.py, which stays as it is
(same compiler and signature as leo-wifi-dhcp, own identifier, no entitlements). cf_abi.h, runtime_abi.h and entry.c are copied from
hd2-settings\\mem\\daemon-src (only read). BUILD.lock as in hd2-settings\\tools\\buildlock.py. Idle, one compiler at a time."""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(B)
sys.path[:0] = [W + r'\hd2-settings\tools', W + r'\wifi-panel\tools']
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
SRC, OUT = B + r'\out\src', B + r'\out'
os.makedirs(SRC, exist_ok=True)
os.makedirs(OUT + r'\test', exist_ok=True)
for name in ('airplane.c', 'airplane.h'):
    shutil.copyfile(B + '\\daemon\\' + name, SRC + '\\' + name)
for name in ('cf_abi.h', 'runtime_abi.h', 'entry.c'):
    shutil.copyfile(W + '\\hd2-settings\\mem\\daemon-src\\' + name, SRC + '\\' + name)

GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
k = dict(env=env, creationflags=0x40 | 0x08000000)
exe = OUT + r'\test\test_airplane.exe'
subprocess.run([GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-DLEO_AIR_TEST', '-I', SRC, '-static', '-o', exe, B + r'\test\test_airplane.c', SRC + r'\airplane.c'], check=True, **k)
r = subprocess.run([exe], capture_output=True, text=True, timeout=60, **k)
print(r.stdout.strip())
if r.returncode:
    sys.exit('the logic test failed, nothing built for the phone')

tool = W + r'\wifi-panel\tools\build_dhcpd.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in (("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", 'SRC = Path(%r)' % SRC),
             ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.airplane\\0'"),
             ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
             ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('airplane.c', 'entry.c')"),
             ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-airplane').write_bytes(data)"),
             ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-airplane.unsigned'")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, OUT]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
with open(OUT + r'\leo-airplane', 'rb') as f:
    print('leo-airplane sha256', hashlib.sha256(f.read()).hexdigest())
