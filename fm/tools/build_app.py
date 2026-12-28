"""build_app.py [test [SOURCE.m]]    the FM radio app for the HD2 -> fm/out/Radio.app (armv7, iOS 6). Nothing is put on a card.
As youtube\\tools\\build_app.py: every import and selector is looked up in the phone's own iOS 6 cache. The icon is drawn here.
test: only the program, with times in the log (-DFMLOG) -> fm/out/test/Radio, for the emulator."""
import ctypes
import json
import plistlib
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
k = ctypes.windll.kernel32                                      # idle, for the compiler too
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402
from PIL import Image, ImageDraw, ImageFilter  # noqa: E402

NAME, IDENT = 'Radio', 'org.htcleo.radio'
FW = '/System/Library/Frameworks/%s.framework/%s'
wb.LIBS += [x for x in (FW % (n, n) for n in ('AVFoundation', 'MediaPlayer', 'QuartzCore')) if x not in wb.LIBS]
out = HERE / 'out'
app, stubs, src = out / (NAME + '.app'), out / 'stubs', HERE / 'app/main.m'
TEST = sys.argv[1:2] == ['test']
if TEST:
    app, stubs, src = out / 'test', out / 'test/stubs', Path((sys.argv[2:] or [src])[0]).resolve()


def program(text):
    log, obj = [], (app if TEST else out) / 'main.o'
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
            '-isysroot', wb.SDK_HEADERS, '-ffile-prefix-map=%s=.' % HERE, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness',
            '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-sign-compare', '-Wno-missing-field-initializers',
            *(['-DFMLOG'] if TEST else []), '-fobjc-arc', '-fobjc-exceptions', '-fblocks', '-c', src, '-o', obj], log)
    exports, cache_selectors = wb.load_index()
    wanted = wb.undefined([obj], log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).add('dyld_stub_binder')
    libs = [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
    unsigned = (app if TEST else out) / 'main.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-dead_strip', '-x', '-e', '_main', '-headerpad', '0x200',
            '-o', unsigned, obj] + libs, log)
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
    """Own drawing: a tuning scale with its needle and two waves. Square; see tile()."""
    s = 912
    im = Image.new('RGB', (s, s))
    d = ImageDraw.Draw(im)
    for y in range(s):
        t = 1 - abs(y / s - 0.55) * 1.6
        d.line([(0, y), (s, y)], fill=(int(4 + 14 * t), int(24 + 66 * t), int(32 + 72 * t)))
    for i, r in enumerate((110, 190, 270)):                     # waves from the tip of the aerial
        c = (150 - 26 * i, 235 - 40 * i, 222 - 38 * i)
        d.arc([456 - r, 300 - r, 456 + r, 300 + r], 145, 215, fill=c, width=34)
        d.arc([456 - r, 300 - r, 456 + r, 300 + r], -35, 35, fill=c, width=34)
    d.ellipse([410, 254, 502, 346], fill=(245, 250, 250))
    d.rectangle([443, 330, 469, 560], fill=(245, 250, 250))
    d.rectangle([0, 560, s, s], fill=(236, 236, 240))
    d.rectangle([0, 560, s, 572], fill=(40, 145, 135))
    for i in range(-6, 7):
        x = 456 + i * 68
        long = i % 3 == 0
        d.rectangle([x - 7, 620, x + 7, 620 + (150 if long else 90)], fill=(70, 74, 80) if long else (140, 144, 150))
    d.polygon([(420, 572), (492, 572), (466, 830), (446, 830)], fill=(230, 74, 40))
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


def main():
    shutil.rmtree(app, ignore_errors=True)                      # our own product
    for d in (app, stubs):
        d.mkdir(parents=True, exist_ok=True)
    text = src.read_text(encoding='utf-8')
    program(text)
    if TEST:
        return
    art = icon()
    for s, end in ((1, '.png'), (2, '@2x.png')):
        tile(art, s).save(app / ('Icon' + end))                 # home screen
        rounded(art, 29 * s, 5 * s).save(app / ('Icon-Small' + end))        # search and Settings
    start = Image.new('RGB', (320, 480))                        # what is there before the first picture: the two halves
    d = ImageDraw.Draw(start)
    d.rectangle([0, 20, 319, 229], fill=(8, 44, 52))
    d.rectangle([0, 230, 319, 437], fill=(237, 235, 240))
    start.save(app / 'Default.png')
    words = json.loads((HERE / 'app/words.json').read_text(encoding='utf-8'))
    used = {x.replace('\\u2026', '\u2026') for x in re.findall(r'\bL\(@"((?:[^"\\]|\\.)*)"\)', text)}
    titles = {'en': 'Radio', 'zh-Hans': '收音机', 'zh-Hant': '收音機', 'ja': 'ラジオ'}
    for lang, table in words.items():
        assert used == set(table), (lang, used ^ set(table))
        folder = app / (lang + '.lproj')
        folder.mkdir()
        (folder / 'Localizable.strings').write_bytes(plistlib.dumps(table, fmt=plistlib.FMT_BINARY))
        (folder / 'InfoPlist.strings').write_bytes(plistlib.dumps({'CFBundleDisplayName': titles[lang]}, fmt=plistlib.FMT_BINARY))
    info = dict(CFBundleIdentifier=IDENT, CFBundleName=NAME, CFBundleDisplayName=NAME, CFBundleExecutable=NAME, CFBundlePackageType='APPL', CFBundleSignature='????',
                CFBundleInfoDictionaryVersion='6.0', CFBundleDevelopmentRegion='en', CFBundleLocalizations=list(words), CFBundleVersion='3', CFBundleShortVersionString='1.1', LSRequiresIPhoneOS=True,
                CFBundleSupportedPlatforms=['iPhoneOS'], MinimumOSVersion='6.0', UIDeviceFamily=[1], DTPlatformName='iphoneos', DTSDKName='iphoneos6.1', DTPlatformVersion='6.1',
                UIBackgroundModes=['audio'], UIStatusBarStyle='UIStatusBarStyleBlackOpaque', UISupportedInterfaceOrientations=['UIInterfaceOrientationPortrait'], UIPrerenderedIcon=True,
                CFBundleIconFile='Icon.png', CFBundleIconFiles=['Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'])
    (app / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
    files = [q for q in app.rglob('*') if q.is_file()]
    print(len(files), 'files', sum(q.stat().st_size for q in files), 'bytes')


main()
