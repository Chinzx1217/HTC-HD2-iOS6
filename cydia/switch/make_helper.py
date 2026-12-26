"""make_helper.py   helper\\cydia.c -> out\\leo-cydia (built and signed like leo-wifi-dhcp, no entitlements), its hash into HELPER.json"""
import ctypes
import hashlib
import json
import os
import shutil
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
sys.path[:0] = [W + r'\hd2-settings\tools', W + r'\wifi-panel\tools']
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
OUT, SRC = S + r'\out\helper', S + r'\out\helper\src'
os.makedirs(SRC, exist_ok=True)
shutil.copyfile(S + r'\helper\cydia.c', SRC + r'\cydia.c')
for n in ('cf_abi.h', 'runtime_abi.h'):
    shutil.copyfile(W + '\\hd2-settings\\b13\\f2\\daemon-src\\' + n, SRC + '\\' + n)
tool = W + r'\wifi-panel\tools\build_dhcpd.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
for a, b in (("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", 'SRC = Path(%r)' % SRC),
             ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.cydia-icon\\0'"),
             ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
             ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('cydia.c',)"),
             ("'_leo_dhcp_start'", "'_leo_cydia'"),
             ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-cydia').write_bytes(data)"),
             ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-cydia.unsigned'")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool, OUT]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
shutil.copyfile(OUT + r'\leo-cydia', S + r'\out\leo-cydia')
with open(S + r'\out\leo-cydia', 'rb') as f:
    h = hashlib.sha256(f.read()).hexdigest()
with open(S + r'\HELPER.json', 'w') as f:
    json.dump({'leo-cydia': h}, f)
print('leo-cydia sha256', h)
