"""build_app.py [--check]          the map app for the HD2 -> maps/next/out/HD2Maps.app (armv7, iOS 6). Nothing is put on a card. --check: the app itself is not written.
Sources: our own files in app\\, Mbed TLS 3.6.8 (Apache-2.0) from out\\tls\\libhd2tls.a of the web folder.
From youtube\\tools\\build_app.py: every import and selector is looked up in the phone's own iOS 6 cache."""
import ctypes
import json
import plistlib
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
WORK = HERE.parents[1]
WEB = WORK / 'web'
TLS = WEB / 'out/tls/libhd2tls.a'
k = ctypes.windll.kernel32                                      # idle
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.dont_write_bytecode = True
sys.path.insert(0, str(WORK / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

NAME, IDENT = 'HD2Maps', 'org.htcleo.maps'
SHOWN = {'en': 'Maps', 'zh-Hans': '地图', 'zh-Hant': '地圖', 'ja': 'マップ'}
WHY = {'en': 'Your position is shown on the map and used for directions.', 'zh-Hans': '用于在地图上显示您的位置和规划路线。', 'zh-Hant': '用於在地圖上顯示您的位置和規劃路線。', 'ja': '地図に現在地を表示し、経路を調べるために使います。'}
FW = '/System/Library/Frameworks/%s.framework/%s'
wb.LIBS += [FW % (n, n) for n in ('CoreLocation', 'Security')]


def taken(out):
    """copies of our sources; only what is new is written, so that only that is compiled again"""
    src = out / 'src'
    src.mkdir(exist_ok=True)
    want = {p.name: p.read_bytes() for p in (HERE / 'app').glob('*.[mch]') if p.name != 'tls_none.c'}
    if '--test' in sys.argv:
        want['fake.m'] = (HERE / 'tests/fake.m').read_bytes()
    for p in src.iterdir():
        if p.name not in want:
            p.unlink()
    for name, data in want.items():
        if not (src / name).exists() or (src / name).read_bytes() != data:
            (src / name).write_bytes(data)
    return src


def main():
    out = HERE / 'out'
    test = '--test' in sys.argv                                  # with tests\\fake.m in it: made-up positions, only for the emulator
    out = out / 'test' if test else out
    app, stubs, objs = out / (NAME + '.app'), out / 'stubs', out / 'obj'
    for d in (app, stubs, objs):
        d.mkdir(parents=True, exist_ok=True)
    src, log, objects = taken(out), [], []
    common = [wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Wall', '-Wextra', '-Werror',
              '-isysroot', wb.SDK_HEADERS, '-I', src, '-I', WEB / 'tls', '-I', WEB / 'dl/mbedtls-3.6.8/include', '-DMBEDTLS_CONFIG_FILE=<hd2_mbedtls_config.h>', '-ffile-prefix-map=%s=.' % src, '-ffile-prefix-map=%s=.' % HERE,
              '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness', '-Wno-availability', '-Wno-incompatible-sysroot',
              '-Wno-unguarded-availability', '-Wno-sign-compare', '-Wno-missing-field-initializers']
    for p in sorted(src.glob('*.[mc]')):
        obj = objs / (p.name + '.o')
        objects.append(obj)
        if obj.exists() and obj.stat().st_mtime > max(q.stat().st_mtime for q in [p] + list(src.glob('*.h'))):
            continue
        more = ['-Oz', '-mthumb', '-fobjc-arc', '-fobjc-exceptions', '-fblocks'] if p.suffix == '.m' else ['-O2', '-mcpu=cortex-a8', '-mfpu=neon']
        wb.run(common + more + ['-c', p, '-o', obj], log)
    archives = [TLS]
    # everything into one object first: the imports are those of what is really used
    one = out / 'one.o'
    wb.run([wb.LD, '-arch', 'armv7', '-r', '-ios_version_min', '6.0', '-o', one] + objects + archives, log)
    exports, cache_selectors = wb.load_index()
    wanted = wb.undefined([one], log)
    missing = [s for s in wanted if s not in exports]
    if missing:
        sys.exit('not on the phone: %s' % missing)
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).add('dyld_stub_binder')
    libs = [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
    unsigned = out / 'main.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-dead_strip', '-x', '-e', '_main', '-headerpad', '0x200', '-o', unsigned]
           + objects + archives + libs, log)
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
    # selectors that Apple's cache does not have must be declared in our own sources
    text = '\n'.join(q.read_text(encoding='utf-8') for q in src.glob('*.[mh]'))
    props, own = {n for q in re.findall(r'@property\s*(?:\([^)]*\))?([^;]*;)', text) for n in re.findall(r'(\w+)\s*[,;]', q)}, set()
    for m in re.finditer(r'^[-+]\s*\([^{;]*?\)\s*([^{;]+?)\s*[{;]', text, re.M):
        parts = re.findall(r'(\w+)\s*:', m.group(1))
        own.add(''.join(x + ':' for x in parts) or m.group(1).split()[0])
    own |= props | {'set%s%s:' % (x[0].upper(), x[1:]) for x in props}
    unknown = sorted(p['selectors'] - cache_selectors)
    strange = [x for x in unknown if x not in own]
    print('selectors not in iOS 6, our own: %d; strange: %s' % (len(unknown), strange))
    (out / 'own-selectors.txt').write_text('\n'.join(unknown) + '\n', newline='\n')
    assert not strange
    bare = data.replace(b'USERTRUST', b'').replace(b'USERTrust', b'')     # the name of a certificate authority
    assert b'Users' not in bare and b'USER' not in bare and b'Ai Project' not in bare
    if sys.argv[1:] == ['--check']:
        print('compiled, linked, signed and checked:', len(data), 'bytes; no app made')
        return
    (app / NAME).write_bytes(data)
    for q in (HERE / 'art').glob('*.png'):
        shutil.copyfile(q, app / q.name)
    words = json.loads((HERE / 'app/words.json').read_text(encoding='utf-8'))
    used = {x.replace('\\u2026', '\u2026').replace('\\u00a9', '\u00a9') for x in re.findall(r'\bL\(@"((?:[^"\\]|\\.)*)"\)', text)}
    for lang, table in words.items():
        assert used <= set(table), (lang, used - set(table))
        folder = app / (lang + '.lproj')
        folder.mkdir(exist_ok=True)
        (folder / 'Localizable.strings').write_bytes(plistlib.dumps(table, fmt=plistlib.FMT_BINARY))
        (folder / 'InfoPlist.strings').write_bytes(plistlib.dumps({'CFBundleDisplayName': SHOWN[lang], 'NSLocationUsageDescription': WHY[lang]}, fmt=plistlib.FMT_BINARY))
    info = dict(CFBundleIdentifier=IDENT, CFBundleName='Maps', CFBundleDisplayName='Maps', NSLocationUsageDescription=WHY['en'], CFBundleExecutable=NAME, CFBundlePackageType='APPL', CFBundleSignature='????',
                CFBundleInfoDictionaryVersion='6.0', CFBundleDevelopmentRegion='en', CFBundleLocalizations=list(words), CFBundleVersion='3', CFBundleShortVersionString='1.2', LSRequiresIPhoneOS=True,
                CFBundleSupportedPlatforms=['iPhoneOS'], MinimumOSVersion='6.0', UIDeviceFamily=[1], DTPlatformName='iphoneos', DTSDKName='iphoneos6.1', DTPlatformVersion='6.1',
                UISupportedInterfaceOrientations=['UIInterfaceOrientationPortrait'], UIPrerenderedIcon=True, CFBundleIconFile='Icon.png', CFBundleIconFiles=['Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'], UIStatusBarStyle='UIStatusBarStyleDefault', UIBackgroundModes=['location'])
    (app / 'services.plist').write_bytes(plistlib.dumps(json.loads((HERE / 'app/services.json').read_text(encoding='utf-8')), fmt=plistlib.FMT_BINARY))
    (app / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
    files = [q for q in app.rglob('*') if q.is_file()]
    print(NAME, len(data), 'bytes', [d.rsplit('/', 1)[1] for d in p['dylibs']])
    print(len(files), 'files', sum(q.stat().st_size for q in files), 'bytes')


main()
