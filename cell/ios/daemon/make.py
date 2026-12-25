"""make.py   PC test, then cell\\ios\\out\\leo-cell with wifi-panel's build_dhcpd.py, which stays as it is (same compiler and signature as
leo-wifi-dhcp, own identifier, no entitlements). cf_abi.h, runtime_abi.h and entry.c are only read from b13\\d\\daemon-src. Waits for nobody:
ends if out\\BUILD.lock is there. Idle, one compiler at a time."""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
IOS = os.path.dirname(HERE)
CELL, W = os.path.dirname(IOS), os.path.dirname(os.path.dirname(IOS))
sys.path[:0] = [W + r'\hd2-settings\tools', W + r'\wifi-panel\tools']
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
OUT = IOS + r'\out'
SRC = OUT + r'\src'
os.makedirs(SRC, exist_ok=True)
for name in ('cell.c', 'cell.h', 'main.c'):
    shutil.copyfile(HERE + '\\' + name, SRC + '\\' + name)
for name in ('cf_abi.h', 'runtime_abi.h', 'entry.c'):
    shutil.copyfile(W + '\\hd2-settings\\b13\\d\\daemon-src\\' + name, SRC + '\\' + name)
shutil.copyfile(CELL + r'\leo_cell_abi.h', SRC + r'\leo_cell_abi.h')

GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
k = dict(env=env, creationflags=0x40 | 0x08000000)
exe = OUT + r'\test_cell.exe'
subprocess.run([GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-I', SRC, '-static', '-o', exe, IOS + r'\test\test_cell.c', SRC + r'\cell.c'], check=True, **k)
r = subprocess.run([exe], capture_output=True, text=True, timeout=60, **k)
print('test_cell:', r.stdout.strip())
if r.returncode:
    sys.exit('the logic test failed, nothing built for the phone')

tool = W + r'\wifi-panel\tools\build_dhcpd.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in (("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", "SRC = Path(%r)\nwb.LIBS += ['/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration']" % SRC),
             ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.cell\\0'"),
             ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
             ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('cell.c', 'main.c', 'entry.c')"),
             ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-cell').write_bytes(data)"),
             ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-cell.unsigned'")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, OUT]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
with open(OUT + r'\leo-cell', 'rb') as f:
    print('leo-cell sha256', hashlib.sha256(f.read()).hexdigest())
