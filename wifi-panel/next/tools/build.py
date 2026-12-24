"""build.py [iokit|stub]   next\\src -> next\\out\\panel-iokit or \\panel. Uses wifi-panel\\tools\\build.py, which stays as it is. Idle."""
import ctypes
import json
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
N = Path(__file__).resolve().parents[1]
P = N.parent
tool = P / 'tools' / 'build.py'
text = tool.read_text(encoding='utf-8')
for a, b in (("INDEX = PANEL / 'sdk'", "INDEX = Path(%r) / 'sdk'" % str(P)),
             ("PANEL = HERE.parent  ", "PANEL = Path(%r)  " % str(N)),
             ("ROOT = PANEL.parents[1]  ", "ROOT = Path(%r)  " % str(P.parents[1])),
             ("LIBS = [", "LIBS = ['/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration', "),
             ("if __name__ == '__main__':", "if __name__ == 'never':")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
# libSystem stays first: LIBS[0] is the one the stub binder comes from
text = text.replace("LIBS = ['/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration', '/usr/lib/libSystem.B.dylib',",
                    "LIBS = ['/usr/lib/libSystem.B.dylib', '/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration',")
b = {'__file__': str(tool), '__name__': 'panel_build'}
exec(compile(text, str(tool), 'exec'), b)
backend, src = (sys.argv[1:] or ['iokit'])[0], N / 'src'
b['build']('panel' if backend == 'stub' else 'panel-' + backend,
           [src / x for x in ('HD2WiFiController.m', 'HD2WiFiDetailController.m', 'HD2WiFiPasswordController.m', 'HD2WiFiViews.m', 'hd2wifi.c',
                              'hd2wifi_transport_%s.c' % backend)],
           [src], False, own_selectors=json.loads((src / 'own-selectors.json').read_text()), resources=[src / 'Info.plist'],
           extra_flags=['-Oz', '-isysroot', b['SDK_HEADERS'], '-Wno-deprecated-declarations', '-Wno-unused-parameter',
                        '-Wno-nullability-completeness', '-Wno-objc-root-class'], min_methods=30)
