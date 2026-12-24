"""build_panel.py   HD2Settings.bundle and the row's icon with the compass calibration -> hd2-settings\\b8\\out\\panel, from b8\\made\\panel (make_panel.py). Uses wifi-panel\\tools\\build.py, which stays as it is.
Idle; refuses while out\\BUILD.lock exists."""
import ctypes
import os
import plistlib
import re
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parents[1]
W = H.parent.parent
sys.path[:0] = [str(H / 'made' / 'panel')]
import texts  # noqa: E402

sys.path.insert(0, str(H.parent / 'tools'))
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
tool, src = W / 'wifi-panel' / 'tools' / 'build.py', H / 'made' / 'panel'
text = tool.read_text(encoding='utf-8')
for a, b in (("INDEX = PANEL / 'sdk'", "INDEX = Path(%r) / 'sdk'" % str(W / 'wifi-panel')),
             ("PANEL = HERE.parent  ", "PANEL = Path(%r)  " % str(H)),
             ("ROOT = PANEL.parents[1]  ", "ROOT = Path(%r)  " % str(W.parent)),
             ("IDENT = 'org.htcleo.preferences.wifi'", "IDENT = 'org.htcleo.preferences.hd2'"),
             ("if __name__ == '__main__':", "if __name__ == 'never':")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
text = text.replace('HD2WiFiSettings', 'HD2Settings')
b = {'__file__': str(tool), '__name__': 'panel_build'}
exec(compile(text, str(tool), 'exec'), b)

work = H / 'out' / 'made'
work.mkdir(parents=True, exist_ok=True)
info = work / 'Info.plist'
info.write_bytes(plistlib.dumps(dict(CFBundleExecutable='HD2Settings', CFBundleIdentifier='org.htcleo.preferences.hd2', CFBundleName='HD2Settings',
                                     CFBundlePackageType='BNDL', CFBundleShortVersionString='1.0', CFBundleVersion='1', CFBundleDevelopmentRegion='English',
                                     NSPrincipalClass='HD2SettingsController')))
b['build']('panel', [src / 'HD2SettingsController.m', src / 'hd2s_model.c', src / 'hd2s_more.c', src / 'hd2s_fit.c'], [src, H.parent / 'next' / 'daemon-src'], False, own_selectors=[], resources=[info],
           extra_flags=['-Oz', '-isysroot', b['SDK_HEADERS'], '-Wno-deprecated-declarations', '-Wno-unused-parameter',
                        '-Wno-nullability-completeness', '-Wno-objc-root-class'], min_methods=45)
bundle = H / 'out' / 'panel' / 'HD2Settings.bundle'
used = set(re.findall(r'@"([A-Z][A-Z_]+)"', (src / 'HD2SettingsController.m').read_text(encoding='utf-8')))
used |= set(re.findall(r'"((?:NOTE|BY|USB)_[A-Z_]+)"', (src / 'hd2s_model.c').read_text(encoding='utf-8') + (src / 'hd2s_more.c').read_text(encoding='utf-8')))
assert used == set(texts.KEYS), used ^ set(texts.KEYS)
for lang, table in texts.TABLES.items():
    d = bundle / (lang + '.lproj')
    d.mkdir()
    (d / 'HD2Settings.strings').write_bytes(plistlib.dumps(table, fmt=plistlib.FMT_BINARY))

# the row's icon, 29 x 29 as Apple's: a plain phone, drawn here
from PIL import Image, ImageDraw  # noqa: E402
S = 8
i = Image.new('RGBA', (29 * S, 29 * S))
d = ImageDraw.Draw(i)
for y in range(29 * S):
    t = y / (29 * S)
    d.line([(0, y), (29 * S, y)], fill=(int(120 - 62 * t), int(134 - 64 * t), int(152 - 66 * t), 255))
mask = Image.new('L', i.size)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, 29 * S - 1, 29 * S - 1], 5 * S, fill=255)
d.rounded_rectangle([8 * S, 4 * S, 21 * S - 1, 25 * S - 1], int(1.8 * S), fill=(245, 247, 250, 255))
d.rectangle([int(9.2 * S), 6 * S, int(19.8 * S) - 1, 21 * S - 1], fill=(38, 92, 160, 255))
for k in range(5):
    x = 9.4 + 2.15 * k
    d.rounded_rectangle([int(x * S), int(22.3 * S), int((x + 1.5) * S), int(23.6 * S)], S // 3, fill=(70, 80, 95, 255))
i.putalpha(mask)
icon = H / 'out' / 'panel' / 'HD2Settings.png'
i.resize((29, 29), Image.LANCZOS).save(icon, optimize=True)
print('icon', os.path.getsize(icon), 'bytes;', ', '.join(texts.TABLES))
