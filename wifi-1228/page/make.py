r"""make.py [iokit|stub]   the Wi-Fi page of Settings with a page for the saved networks. Sources: page\src, the rest as wifi-join\page\make.py has it
(only read; its made\ is what is on the phone). stub: made-up networks for the emulator, and the page of the saved ones says "loading" as long as it is open (the wheel in the status bar).
Output: page\out\panel-iokit or page\out\panel \HD2WiFiSettings.bundle. Idle."""
import ctypes
import hashlib
import json
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
W = HERE.parents[1]
NEXT, OURS = W / 'wifi-panel' / 'next', HERE / 'src'
BEFORE = {'HD2WiFiPasswordController.m': W / 'wifi-join' / 'page' / 'made', 'hd2wifi_transport_iokit.c': W / 'switches' / 'wifipage' / 'made'}
for name, folder in (('HD2WiFiPasswordController.m', W / 'wifi-join' / 'page' / 'made'),):
    assert 'hd2Keyboard' in (folder / name).read_text(encoding='utf-8')
backend = (sys.argv[1:] or ['iokit'])[0]
tool = NEXT / 'tools' / 'build.py'
t = tool.read_text(encoding='utf-8')


def place(name):
    return next(f for f in (BEFORE.get(name, OURS), OURS, NEXT / 'src') if (f / name).is_file())


for a, b in (("backend, src = ", "OUT = Path(%r)\nb['PANEL'] = OUT\nbackend, src = " % str(HERE)),
             ("[src / x for x in (", "[place(x) / x for x in ('HD2WiFiSaved.m', "),
             ("           [src], False", "           [OURS, src], False")):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
if backend == 'stub':
    fake = HERE / 'out' / 'stub-src'
    fake.mkdir(parents=True, exist_ok=True)
    s, a = (OURS / 'HD2WiFiSaved.m').read_text(encoding='utf-8'), '	[self hd2Refresh];\n	if (!_timer) _timer'
    assert s.count(a) == 1
    (fake / 'HD2WiFiSaved.m').write_text(s.replace(a, '	[[UIApplication sharedApplication] setNetworkActivityIndicatorVisible:YES];\n' + a), encoding='utf-8', newline='\n')
    BEFORE['HD2WiFiSaved.m'] = fake
sys.argv = [str(tool), backend]
exec(compile(t, str(tool), 'exec'), {'__file__': str(tool), '__name__': 'page_build', 'place': place, 'OURS': OURS})
out = HERE / 'out' / ('panel' if backend == 'stub' else 'panel-' + backend)
b = (out / 'HD2WiFiSettings.bundle' / 'HD2WiFiSettings').read_bytes()
print('HD2WiFiSettings %s: %d bytes, sha256 %s' % (backend, len(b), hashlib.sha256(b).hexdigest()))
if backend == 'iokit':
    assert {'_notify_set_state', '_notify_get_state', '_notify_register_check', '_notify_post'} <= set(json.loads((out / 'BUILD.json').read_text())['binary']['imports'])
