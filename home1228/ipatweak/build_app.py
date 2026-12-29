r"""build_app.py   ipatweak\out\HD2-Test.ipa (pctool\testapp\build.py with W two folders up, and the corrected main.m): our own app for the first try of installing an .ipa. Compiled and signed as torch\tools\build_app.py does it
(that file is only read). One core, Idle."""
import ctypes
import plistlib
import shutil
import sys
import zipfile
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(-1), 8)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parents[1]
NAME, IDENT = 'HD2Test', 'org.htcleo.hd2test'
tool = W / 'torch/tools/build_app.py'
text = tool.read_text(encoding='utf-8')
text = text[:text.index('\nprogram()\nicon(57')] + '\nprogram()\n'
for old, new in (("NAME, IDENT = 'Flashlight', 'org.htcleo.flashlight'", 'NAME, IDENT = %r, %r' % (NAME, IDENT)), ('HERE = Path(__file__).resolve().parents[1]', 'HERE = Path(%r)' % str(H)),
                 ("str(HERE.parent / 'wifi-panel' / 'tools')", repr(str(W / 'wifi-panel/tools')))):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
g = {'__file__': str(tool), '__name__': 'app'}
exec(compile(text, str(tool), 'exec'), g)
app = g['app']
for size, name in ((57, 'Icon.png'), (114, 'Icon@2x.png')):       # own drawing: HD2 on blue
    s = 456
    im = g['Image'].new('RGB', (s, s))
    d = g['ImageDraw'].Draw(im)
    for y in range(s):
        d.line([(0, y), (s, y)], fill=(30, 110 - y // 8, 200 - y // 6))
    w = 26
    for line in ([(60, 140), (60, 316)], [(140, 140), (140, 316)], [(60, 228), (140, 228)], [(186, 153), (240, 153), (270, 185), (270, 271), (240, 303), (199, 303), (199, 153)],
                 [(316, 160), (340, 146), (376, 146), (396, 170), (390, 205), (318, 303), (402, 303)]):
        d.line(line, fill=(255, 255, 255), width=w, joint='curve')
    im.resize((size, size), g['Image'].LANCZOS).save(app / name)
info = dict(CFBundleName='HD2 Test', CFBundleDisplayName='HD2 Test', CFBundleIdentifier=IDENT, CFBundleExecutable=NAME, CFBundlePackageType='APPL', CFBundleSignature='????',
            CFBundleVersion='1.1', CFBundleShortVersionString='1.1', CFBundleInfoDictionaryVersion='6.0', CFBundleIconFile='Icon.png', CFBundleIconFiles=['Icon.png', 'Icon@2x.png'],
            CFBundleDevelopmentRegion='English', CFBundleSupportedPlatforms=['iPhoneOS'], DTPlatformName='iphoneos', DTSDKName='iphoneos6.1', DTPlatformVersion='6.1',
            MinimumOSVersion='6.0', UIDeviceFamily=[1], LSRequiresIPhoneOS=True, UISupportedInterfaceOrientations=['UIInterfaceOrientationPortrait'])
(app / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
(app / 'PkgInfo').write_bytes(b'APPL????')
ipa = H / 'out/HD2-Test.ipa'
with zipfile.ZipFile(ipa, 'w', zipfile.ZIP_DEFLATED) as z:
    for n in (NAME, 'Icon.png', 'Icon@2x.png', 'Info.plist', 'PkgInfo'):
        i = zipfile.ZipInfo('Payload/%s.app/%s' % (NAME, n), (2026, 12, 28, 0, 0, 0))
        i.compress_type, i.create_system, i.external_attr = zipfile.ZIP_DEFLATED, 3, (0o100755 if n == NAME else 0o100644) << 16
        z.writestr(i, (app / n).read_bytes())
for p in (app, g['stubs']):
    shutil.rmtree(p)
for n in ('main.o', 'main.unsigned'):
    (H / 'out' / n).unlink()
sys.path.insert(0, str(W / 'pctool/src'))
import apps  # noqa: E402    the same checks as when it is installed
a = apps.Ipa(str(ipa))
assert a.ident == IDENT and a.signed == 0, 'the tool would sign it again'
print(ipa.name, ipa.stat().st_size, 'bytes,', a.name, a.version, g['wb'].hashlib.sha256(ipa.read_bytes()).hexdigest()[:8].upper())
