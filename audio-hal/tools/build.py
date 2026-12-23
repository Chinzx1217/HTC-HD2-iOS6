#!/usr/bin/env python3
"""Windows build of the HTC HD2 CoreAudio HAL plug-in (.pdev) for iOS 6.

Reuses work/wifi-panel/tools/build.py (NDK clang, ld64, stub dylibs made from
the phone's own dyld cache index, the author's legacy ad-hoc signer); nothing
of it is copied.

  build.py null   the plug-in as a drop-in for NullHALPlugin.pdev: same bundle
                  identifier, executable name, device UID "Null", transport
                  'null'. Must fit the 16384 bytes allocated to the original
                  executable in ROOTFS.HFS (two 8192-byte blocks).
  build.py own    the same code as its own bundle HD2AudioHAL.pdev
                  (org.htcleo.audio.hal, UID "HD2Speaker", transport 'bltn').
Output: work/audio-hal/out/<target>/<Bundle>.pdev + BUILD.json
"""
import hashlib
import importlib.util
import json
import plistlib
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
HAL = HERE.parent
ROOT = HAL.parents[1]
KERNEL = ROOT / 'work' / 'xnu-hd2' / 'xnu' / 'iokit' / 'Drivers' / 'KernelBuiltIn' / 'ARM' / 'AppleARMPlatform'

spec = importlib.util.spec_from_file_location('wifi_build', ROOT / 'work' / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)

LIBS = ['/usr/lib/libSystem.B.dylib',
        '/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation',
        '/System/Library/Frameworks/CoreAudio.framework/CoreAudio',
        '/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit']
EXPORTS = ['Initialize', 'Teardown', 'ObjectHasProperty', 'ObjectIsPropertySettable', 'ObjectGetPropertyDataSize',
           'ObjectGetPropertyData', 'ObjectSetPropertyData', 'GetZeroTimeStamp', 'BeginIOCycle', 'AcquireIOBufferForStream',
           'ReadFromStream', 'WriteToStream', 'ReleaseIOBufferForStream', 'EndIOCycle', 'PerformDeviceConfigChange']
# The author's signer only signs identifiers it owns; the signing identifier is independent of the bundle identifier.
SIGN_IDENT = 'org.htcleo.audio.hal'
TARGETS = {
    'null': dict(bundle='NullHALPlugin.pdev', exe='NullHALPlugin', ident='com.apple.audio.NullHALPlugin', uid='Codec',
                 transport='0x626c746e', limit=16384),          # 'null'
    'own': dict(bundle='HD2AudioHAL.pdev', exe='HD2AudioHAL', ident='org.htcleo.audio.hal', uid='HD2Speaker',
                transport='0x626c746e', limit=None),            # 'bltn'
}


def defined_exports(data):
    out = set()
    for cmd, p, _n in wb.legacy.commands(data):
        if cmd == 2:
            so, count, st, _ = struct.unpack_from('<4I', data, p + 8)
            for i in range(count):
                ix, t, _sect, _desc, _value = struct.unpack_from('<IBBHI', data, so + 12 * i)
                if ix and not t & 0xE0 and t & 0x0E == 0x0E and t & 1:
                    out.add(data[st + ix:data.index(0, st + ix)].decode())
    return out


def build(name):
    t = TARGETS[name]
    out = HAL / 'out' / name
    if out.exists():
        shutil.rmtree(out)                             # only ever our own out/<target> folder
    stubs = out / 'stubs'
    stubs.mkdir(parents=True)
    log = []
    obj = out / 'leohal.o'
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os',
            '-Wall', '-Wextra', '-Werror', '-Wno-nullability-completeness', '-std=c99', '-isysroot', wb.SDK_HEADERS, '-I', KERNEL,
            '-DLEO_BUNDLE_ID="%s"' % t['ident'], '-DLEO_DEVICE_UID="%s"' % t['uid'], '-DLEO_TRANSPORT=%s' % t['transport'],
            *(['-DLEO_LOCKTRACE', '-fno-omit-frame-pointer'] if '--locktrace' in sys.argv else []), '-c', HAL / 'src' / 'leohal.c', '-o', obj], log)
    wb.LIBS[:] = LIBS
    exports, _selectors = wb.load_index()
    wanted = wb.undefined([obj], log)
    missing = [s for s in wanted if s not in exports]
    if missing:
        raise SystemExit('imports that the iOS 6 cache does not export: %s' % missing)
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(LIBS[0], set()).add('dyld_stub_binder')
    unsigned = out / (t['exe'] + '.unsigned')
    link = [wb.LD, '-arch', 'armv7', '-bundle', '-ios_version_min', '6.0', '-dead_strip']
    link += [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in LIBS if lib in per_lib]
    wb.run(link + ['-o', unsigned, obj], log)

    # sign_helper only takes MH_DYLIB input but does not otherwise depend on the file type: sign with the type
    # field set to 6, put MH_BUNDLE (8, as NullHALPlugin) back and let the author's rehash_existing redo page 0.
    raw = bytearray(unsigned.read_bytes())
    assert struct.unpack_from('<I', raw, 12)[0] == 8, 'not MH_BUNDLE'
    struct.pack_into('<I', raw, 12, 6)
    signed = bytearray(wb.legacy.sign_helper(bytes(raw), SIGN_IDENT))
    struct.pack_into('<I', signed, 12, 8)
    data = wb.legacy.rehash_existing(bytes(signed))
    info = wb.legacy.verify_legacy(data)
    assert info['special'] == 0 and set(info['blobs']) == {0, 65536} and info['identifier'] == SIGN_IDENT
    p = wb.parse(data)
    assert struct.unpack_from('<I', data, 12)[0] == 8, 'not MH_BUNDLE'
    for sym, ordinal in p['imports']:                  # every import exists on the phone, in the library it is bound to
        assert sym in exports, sym
        assert 1 <= ordinal <= len(p['dylibs']) and p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
    have = defined_exports(data)
    lacking = ['_PhysicalDevicePlugIn_' + e for e in EXPORTS if '_PhysicalDevicePlugIn_' + e not in have]
    assert not lacking, lacking
    if t['limit'] is not None and len(data) > t['limit']:
        raise SystemExit('%d bytes: does not fit the %d bytes allocated to the original executable' % (len(data), t['limit']))
    bundle = out / t['bundle']
    bundle.mkdir()
    (bundle / t['exe']).write_bytes(data)
    if name == 'own':                                  # the null target keeps Apple's own Info.plist in the image
        plist = dict(CFBundleExecutable=t['exe'], CFBundleIdentifier=t['ident'], CFBundleName=t['exe'], CFBundlePackageType='BNDL',
                     CFBundleInfoDictionaryVersion='6.0', CFBundleVersion='1', CFBundleShortVersionString='1.0',
                     CFBundleSupportedPlatforms=['iPhoneOS'], MinimumOSVersion='6.0', CFBundleSignature='????')
        (bundle / 'Info.plist').write_bytes(plistlib.dumps(plist, fmt=plistlib.FMT_BINARY))
    report = dict(target=name, binary=wb.summary(data), cdhash=hashlib.sha1(info['blobs'][0]).hexdigest(),
                  legacy_sha1_adhoc_zero_entitlements=True, code_pages=info['pages'], exports=sorted(have),
                  imports_by_library={lib: sorted(per_lib[lib]) for lib in per_lib}, size_limit=t['limit'],
                  commands=log, runtime_tested=False)
    (out / 'BUILD.json').write_text(json.dumps(report, indent=1) + '\n', newline='\n')
    print('%s: %d bytes, %d imports, %d exports, cdhash %s' % (bundle / t['exe'], len(data), len(p['imports']), len(have), report['cdhash']))


if __name__ == '__main__':
    for target in [a for a in sys.argv[1:] if a[:2] != '--'] or ['null', 'own']:
        build(target)
