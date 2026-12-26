"""build_app.py    Wi-Fi Share for the HD2 -> wifishare/out/WiFiShare.app (armv7, iOS 6). Nothing is put on a card. From fm\\tools\\build_app.py:
every import and selector is looked up in the phone's own iOS 6 cache. The icon is drawn here."""
import ctypes
import json
import plistlib
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
k = ctypes.windll.kernel32                                      # below normal, for the compiler too
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x4000)
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402
from PIL import Image, ImageDraw, ImageFilter  # noqa: E402

NAME, IDENT = 'WiFiShare', 'org.htcleo.share'
FW = '/System/Library/Frameworks/%s.framework/%s'
wb.LIBS += [x for x in (FW % (n, n) for n in ('AssetsLibrary', 'ImageIO', 'AVFoundation')) if x not in wb.LIBS]
out = HERE / 'out'
app, stubs, sources = out / (NAME + '.app'), out / 'stubs', [HERE / 'app/main.m', HERE / 'app/share.c']


def program(text):
    log, objs = [], []
    for src in sources:
        obj = out / (src.stem + '.o')
        objs.append(obj)
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
                '-isysroot', wb.SDK_HEADERS, '-ffile-prefix-map=%s=.' % HERE, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness',
                '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-sign-compare', '-Wno-missing-field-initializers',
                '-fblocks'] + (['-fobjc-arc', '-fobjc-exceptions'] if src.suffix == '.m' else ['-std=gnu11', '-D_FORTIFY_SOURCE=0']) + ['-c', src, '-o', obj], log)
    exports, cache_selectors = wb.load_index()
    wanted = wb.undefined(objs, log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).add('dyld_stub_binder')
    libs = [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
    unsigned = out / 'main.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-dead_strip', '-x', '-e', '_main', '-headerpad', '0x200',
            '-o', unsigned] + objs + libs, log)
    raw = bytearray(unsigned.read_bytes())
    assert struct.unpack_from('<I', raw, 12)[0] == 2
    struct.pack_into('<I', raw, 12, 6)
    linked = {'UIKit': 2380 << 16 | 17 << 8, 'Foundation': 993 << 16, 'CoreFoundation': 793 << 16, 'libSystem.B.dylib': 173 << 16 | 8 << 8}
    at = 28
    for _ in range(struct.unpack_from('<I', raw, 16)[0]):
        cmd, size = struct.unpack_from('<II', raw, at)
        if cmd == 0x25:
            struct.pack_into('<I', raw, at + 12, 0x60100)
        elif cmd == 0xc:
            name = bytes(raw[at + struct.unpack_from('<I', raw, at + 8)[0]:at + size]).rstrip(b'\0').decode().rsplit('/', 1)[1]
            if name in linked:
                struct.pack_into('<I', raw, at + 16, linked[name])
        at += size
    signed = bytearray(wb.legacy.sign_helper(bytes(raw), IDENT))
    struct.pack_into('<I', signed, 12, 2)
    data = wb.legacy.rehash_existing(bytes(signed))
    wb.legacy.verify_legacy(data)
    p = wb.parse(data)
    for sym, ordinal in p['imports']:
        assert p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
    props, own = {n for q in re.findall(r'@property\s*(?:\([^)]*\))?([^;]*;)', text) for n in re.findall(r'(\w+)\s*[,;]', q)}, set()
    for m in re.finditer(r'^[-+]\s*\([^{;]*?\)\s*([^{;]+?)\s*[{;]', text, re.M):
        parts = re.findall(r'(\w+)\s*:', m.group(1))
        own.add(''.join(x + ':' for x in parts) or m.group(1).split()[0])
    own |= props | {'set%s%s:' % (x[0].upper(), x[1:]) for x in props}
    strange = sorted(p['selectors'] - cache_selectors - own)
    assert not strange, strange
    assert b'Users' not in data and b'USER' not in data and b'Ai Project' not in data
    (app / NAME).write_bytes(data)
    print(NAME, len(data), 'bytes', [d.rsplit('/', 1)[1] for d in p['dylibs']])


def icon():
    """Own drawing: a sheet of paper that goes up into the air, with the waves of a radio beside it"""
    s = 912
    im = Image.new('RGB', (s, s))
    d = ImageDraw.Draw(im)
    for y in range(s):
        t = y / s
        d.line([(0, y), (s, y)], fill=(int(92 - 66 * t), int(196 - 76 * t), int(116 - 62 * t)))
    for i, r in enumerate((250, 345, 440)):                     # waves to both sides
        c = (214 - 34 * i, 244 - 16 * i, 220 - 32 * i)
        d.arc([456 - r, 440 - r, 456 + r, 440 + r], 150, 210, fill=c, width=42)
        d.arc([456 - r, 440 - r, 456 + r, 440 + r], -30, 30, fill=c, width=42)
    shade = Image.new('L', (s, s))
    ImageDraw.Draw(shade).rounded_rectangle([292, 226, 636, 706], 30, fill=120)
    im.paste((8, 60, 24), (0, 0), shade.filter(ImageFilter.GaussianBlur(16)))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([286, 206, 626, 686], 30, fill=(250, 251, 250))
    d.polygon([(456, 270), (566, 392), (496, 392), (496, 520), (416, 520), (416, 392), (346, 392)], fill=(38, 140, 72))
    for y in (566, 610):
        d.rounded_rectangle([336, y, 576, y + 18], 9, fill=(188, 200, 192))
    return im


def rounded(im, side, radius):
    """a square picture of `side` pixels with clear corners"""
    m = Image.new('L', (side * 8, side * 8))
    ImageDraw.Draw(m).rounded_rectangle([0, 0, side * 8 - 1, side * 8 - 1], radius * 8, fill=255)
    out = im.resize((side, side), Image.LANCZOS).convert('RGBA')
    out.putalpha(m.resize((side, side), Image.LANCZOS))
    return out


def tile(im, s):
    """59 x 60 points, as Apple's own icons in /Applications: iOS puts no mask on those, so the corners and the shadow are in the picture"""
    r = rounded(im, 57 * s, 10 * s)
    out = Image.new('RGBA', (59 * s, 60 * s))
    dark = Image.new('L', out.size)
    dark.paste(r.getchannel('A'), (s, 2 * s))
    out.putalpha(dark.filter(ImageFilter.GaussianBlur(.8 * s)).point(lambda v: int(v * .45)))
    out.alpha_composite(r, (s, 0))
    return out


USAGE = {'en': 'Pictures sent from a browser are saved to Photos, and your photos can be shown there.', 'zh-Hans': '浏览器发来的图片会存到“照片”，浏览器也可以显示你的照片。',
         'zh-Hant': '瀏覽器傳來的圖片會存到「照片」，瀏覽器也可以顯示你的照片。', 'ja': 'ブラウザから送られた写真を「写真」に保存し、写真をブラウザに表示します。'}


def main():
    shutil.rmtree(app, ignore_errors=True)                      # our own product
    for d in (app, stubs):
        d.mkdir(parents=True, exist_ok=True)
    text = sources[0].read_text(encoding='utf-8')
    program(text)
    art = icon()
    for s, end in ((1, '.png'), (2, '@2x.png')):
        tile(art, s).save(app / ('Icon' + end))                 # home screen
        rounded(art, 29 * s, 5 * s).save(app / ('Icon-Small' + end))        # search and Settings
    start = Image.new('RGB', (320, 480), (197, 204, 212))         # what is there before the first picture: bar and ground
    d = ImageDraw.Draw(start)
    for x in range(5, 320, 7):
        d.line([(x, 64), (x, 479)], fill=(203, 210, 216))
        d.line([(x + 1, 64), (x + 1, 479)], fill=(203, 210, 216))
    d.rectangle([0, 0, 319, 19], fill=(0, 0, 0))
    for y in range(44):
        a, z, t = ((176, 188, 205), (136, 155, 179), y / 22) if y < 22 else ((129, 149, 175), (109, 132, 162), y / 22 - 1)
        d.line([(0, 20 + y), (319, 20 + y)], fill=tuple(int(p + (q - p) * t) for p, q in zip(a, z)))
    d.line([(0, 63), (319, 63)], fill=(45, 54, 66))
    start.save(app / 'Default.png')
    shutil.copyfile(HERE / 'app/page.html', app / 'page.html')
    words = json.loads((HERE / 'app/words.json').read_text(encoding='utf-8'))
    used = {x.replace('\\u2026', '\u2026') for x in re.findall(r'\bL\(@"((?:[^"\\]|\\.)*)"\)', text)}
    titles = {lang: table['Wi-Fi Share'] for lang, table in words.items()}
    for lang, table in words.items():
        assert used == set(table), (lang, used ^ set(table))
        folder = app / (lang + '.lproj')
        folder.mkdir()
        (folder / 'Localizable.strings').write_bytes(plistlib.dumps(table, fmt=plistlib.FMT_BINARY))
        (folder / 'InfoPlist.strings').write_bytes(plistlib.dumps({'CFBundleDisplayName': titles[lang], 'NSPhotoLibraryUsageDescription': USAGE[lang]}, fmt=plistlib.FMT_BINARY))
    info = dict(NSPhotoLibraryUsageDescription=USAGE['en'], CFBundleIdentifier=IDENT, CFBundleName=NAME, CFBundleDisplayName='Wi-Fi Share', CFBundleExecutable=NAME, CFBundlePackageType='APPL', CFBundleSignature='????',
                CFBundleInfoDictionaryVersion='6.0', CFBundleDevelopmentRegion='en', CFBundleLocalizations=list(words), CFBundleVersion='1', CFBundleShortVersionString='1.0', LSRequiresIPhoneOS=True,
                CFBundleSupportedPlatforms=['iPhoneOS'], MinimumOSVersion='6.0', UIDeviceFamily=[1], DTPlatformName='iphoneos', DTSDKName='iphoneos6.1', DTPlatformVersion='6.1',
                UISupportedInterfaceOrientations=['UIInterfaceOrientationPortrait'], UIPrerenderedIcon=True,
                CFBundleIconFile='Icon.png', CFBundleIconFiles=['Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'])
    (app / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
    files = [q for q in app.rglob('*') if q.is_file()]
    print(len(files), 'files', sum(q.stat().st_size for q in files), 'bytes')


main()
