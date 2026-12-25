"""make.py [SCRATCH]   PC test of phone.c, then for the phone: cell\\calls\\out\\leo-phone (root program) and cell\\calls\\out\\MobilePhone (screen).
Uses wifi-panel's build_dhcpd.py and music's build_music.py, which stay as they are (same compiler and signature as leo-cell and Music).
Ends if out\\BUILD.lock is there. Idle, one compiler at a time. Writes only into cell\\calls\\out (or SCRATCH). Nothing goes to a card."""
import ctypes
import hashlib
import importlib.util
import os
import shutil
import subprocess
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
CALLS = os.path.dirname(HERE)
W = os.path.dirname(os.path.dirname(CALLS))
sys.path[:0] = [W + r'\hd2-settings\tools', W + r'\wifi-panel\tools']
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
OUT = os.path.abspath(sys.argv[1]) if sys.argv[1:] else CALLS + r'\out'
SRC = OUT + r'\src'
os.makedirs(SRC, exist_ok=True)
for name in ('phone.c', 'main.c', 'leo_phone.h', 'phone_app.m'):
    shutil.copyfile(HERE + '\\' + name, SRC + '\\' + name)
for name in ('leo_sms.h', 'leo_call_abi.h'):
    shutil.copyfile(CALLS + '\\' + name, SRC + '\\' + name)
for name in ('cf_abi.h', 'runtime_abi.h', 'entry.c'):
    shutil.copyfile(W + '\\hd2-settings\\b13\\d\\daemon-src\\' + name, SRC + '\\' + name)

BIN = r'E:\Tools\msys64\ucrt64\bin'
k = dict(env=dict(os.environ, PATH=BIN + ';' + os.environ['SystemRoot'] + r'\system32'), creationflags=0x40 | 0x08000000)
subprocess.run([BIN + r'\gcc.exe', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-I', SRC, '-c', SRC + r'\phone.c', '-o', OUT + r'\phone_pc.o'], check=True, **k)
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-static', '-Wall', '-Wno-unused', '-Wno-misleading-indentation', '-I', CALLS, CALLS + r'\test\test_phone.cpp', OUT + r'\phone_pc.o', '-o', OUT + r'\test_phone.exe'], check=True, **k)
r = subprocess.run([OUT + r'\test_phone.exe'], capture_output=True, text=True, timeout=300, **k)
print('test_phone:', r.stdout.strip()[-2000:], flush=True)
if r.returncode:
    sys.exit('the logic test failed, nothing built for the phone')


def patched(tool, changes):
    with open(tool, encoding='utf-8') as f:
        text = f.read()
    for a, b in changes:
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    return text


tool = W + r'\wifi-panel\tools\build_dhcpd.py'
text = patched(tool, (
    ("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", "SRC = Path(%r)\nwb.LIBS += ['/System/Library/PrivateFrameworks/SpringBoardServices.framework/SpringBoardServices']" % SRC),
    ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.phone\\0'"),
    ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
    ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('phone.c', 'main.c', 'entry.c')"),
    ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-phone').write_bytes(data)"),
    ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-phone.unsigned'")))
sys.argv = [tool, OUT]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})

tool = W + r'\music\build_music.py'
text = patched(tool, (("HERE = Path(__file__).resolve().parent\n", "HERE = Path(__file__).resolve().parent\nOWN = Path(%r)\n" % OUT),
                      ("out = HERE / 'out'", 'out = OWN'), ("HERE / 'src' / source", "OWN / 'src' / source")))
space = {'__file__': tool, '__name__': 'phone_build'}
exec(compile(text, tool, 'exec'), space)
wb = space['wb']
for name in ('CoreGraphics', 'AddressBook', 'AddressBookUI'):
    lib = '/System/Library/Frameworks/%s.framework/%s' % (name, name)
    if lib not in wb.LIBS:
        wb.LIBS.append(lib)
space['build']('phone_app.m', 'MobilePhone', 671744, 'org.htcleo.phone-screen')
for name in ('leo-phone', 'MobilePhone'):
    with open(OUT + '\\' + name, 'rb') as f:
        b = f.read()
    print(name, len(b), 'bytes, sha256', hashlib.sha256(b).hexdigest())
