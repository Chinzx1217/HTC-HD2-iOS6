#!/usr/bin/env python3
"""Windows build of armv7 iOS 6 PreferenceBundles for the HTC HD2 port.

No Mac, no Xcode: NDK clang 12 + cctools-port ld64-274.2 (E:\\Tools\\xnu-win)
+ the port author's own legacy ad-hoc signer (legacy_sign.py, pure Python).
The phone's dyld shared cache (sdk/ios6-index.json.gz, made by dyldcache.py
out of ROOTFS.HFS) plays the role of the SDK for linking:

  two-level (default)  every imported symbol is looked up in the cache index
                       and tiny stub dylibs (install name + those symbols)
                       are generated and linked, so each import is bound to
                       the library that really exports it on the phone.
  --flat               the author's RUN55 method: only a libSystem stub and
                       `-undefined dynamic_lookup`; imports are still checked
                       against the cache index.

Targets:
  build.py author [--flat]   the author's HD2WiFiSettings source, unchanged
  build.py panel  [--flat] [--backend stub]   the new Wi-Fi panel (src/)
Output: out/<target>[-flat]/HD2WiFiSettings.bundle + BUILD.json
"""
import argparse
import gzip
import hashlib
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PANEL = HERE.parent                                   # work/wifi-panel
ROOT = PANEL.parents[1]                               # HTC-HD2-iOS6-FINAL
AUTHOR = ROOT / 'source' / 'xnu-hd2' / 'tools'
LLVM = Path(r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin')
LD = Path(r'E:\Tools\xnu-win\ldbin\ld.exe')
MSYS_BIN = r'E:\Tools\msys64\usr\bin'                 # msys-2.0.dll for ld.exe
SDK_HEADERS = Path(r'E:\Tools\ios-sdk\iPhoneOS9.3.sdk')   # headers only; never linked against
INDEX = PANEL / 'sdk' / 'ios6-index.json.gz'
INSTALL = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle/HD2WiFiSettings'
IDENT = 'org.htcleo.preferences.wifi'
COMMON = ['-target', 'armv7-apple-ios6.0', '-marm', '-fPIC', '-fno-stack-protector', '-O1', '-Wall', '-Wextra', '-Werror']

# Libraries a bundle may import from, in priority order (first exporter wins).
# libSystem stands for itself plus everything it re-exports on the phone.
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib',
        '/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation',
        '/System/Library/Frameworks/Foundation.framework/Foundation',
        '/System/Library/Frameworks/UIKit.framework/UIKit',
        '/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics',
        '/System/Library/Frameworks/QuartzCore.framework/QuartzCore',
        '/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit',
        '/System/Library/PrivateFrameworks/Preferences.framework/Preferences']


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


legacy = module('legacy_sign', AUTHOR / 'leo-rootfs' / 'audio-unavailable' / 'legacy_sign.py')


def run(cmd, log, quiet=False):
    cmd = [str(c) for c in cmd]
    log.append(cmd)
    env = dict(os.environ, PATH=MSYS_BIN + os.pathsep + os.environ['PATH'])
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    noise = ("directory not found for option '-F/System", '-undefined dynamic_lookup is deprecated')
    for line in (r.stderr if quiet else r.stdout + r.stderr).splitlines():
        if line.strip() and not any(n in line for n in noise):
            print('   ', line)
    if r.returncode:
        raise SystemExit('FAILED: ' + ' '.join(cmd))
    return r.stdout


def load_index():
    idx = json.load(gzip.open(INDEX, 'rt', encoding='utf-8'))
    exports = {}
    for lib in LIBS:
        members = [lib] + idx['reexports'].get(lib, [])
        seen, queue = set(), list(members)
        while queue:                                   # re-exports of re-exports
            m = queue.pop()
            if m in seen:
                continue
            seen.add(m)
            queue += idx['reexports'].get(m, [])
        for m in seen:
            for sym in idx['images'][m]:
                exports.setdefault(sym, lib)
    return exports, set(idx['selectors'])


def undefined(objects, log):
    out = set()
    defined = set()
    for o in objects:
        for line in run([LLVM / 'llvm-nm.exe', '-g', o], log, quiet=True).splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[0] == 'U':
                out.add(parts[1])
            elif len(parts) == 3:
                defined.add(parts[2])
    return sorted(out - defined)


def make_stub(out, lib, symbols, log):
    """A dylib that only carries an install name and exported symbol names."""
    name = lib.rsplit('/', 1)[1].replace('.', '_')
    asm = out / (name + '.s')
    body = ['.text', '.align 2']
    for s in sorted(symbols):
        body += ['.globl %s' % s, '%s:' % s]
    body += ['.long 0', '']
    asm.write_text('\n'.join(body), newline='\n')
    obj = out / (name + '.o')
    run([LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-c', asm, '-o', obj], log)
    dylib = out / (name + '.dylib')
    run([LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-install_name', lib,
         '-current_version', '1.0.0', '-compatibility_version', '1.0.0', '-o', dylib, obj], log)
    return dylib


def parse(data):
    """sections, dylibs, undefined imports (name, ordinal), own methods (name, thumb), selectors, load command names."""
    sections, dylibs, cmds, sym = [], [], [], None
    for cmd, p, n in legacy.commands(data):
        cmds.append(cmd)
        if cmd == 1:
            for i in range(struct.unpack_from('<I', data, p + 48)[0]):
                q = p + 56 + 68 * i
                sections.append((data[q:q + 16].split(b'\0')[0].decode(), *struct.unpack_from('<3I', data, q + 32)))
        elif cmd == 2:
            sym = struct.unpack_from('<4I', data, p + 8)
        elif cmd in (0xC, 0x80000018):
            off = struct.unpack_from('<I', data, p + 8)[0]
            dylibs.append(data[p + off:data.index(b'\0', p + off)].decode())
    imports, methods = [], []
    so, count, st, _ = sym
    for i in range(count):
        ix, t, sect, desc, value = struct.unpack_from('<IBBHI', data, so + 12 * i)
        if t & 0xE0 or not ix:
            continue
        name = data[st + ix:data.index(0, st + ix)].decode()
        if t & 0x0E == 0:
            imports.append((name, (desc >> 8) & 0xFF))
        elif t & 0x0E == 0x0E and name[:2] in ('-[', '+['):
            methods.append((name, bool(desc & 8), value))
    # selectors this binary actually sends (__objc_selrefs), minus the ones its own classes implement
    selectors = set()
    for name, _addr, size, offset in sections:
        if name == '__objc_selrefs':
            for i in range(size // 4):
                ptr = struct.unpack_from('<I', data, offset + 4 * i)[0]
                for _n, a, sz, off in sections:
                    if a <= ptr < a + sz:
                        selectors.add(data[off + ptr - a:data.index(0, off + ptr - a)].decode())
    selectors -= {m[m.index(' ') + 1:-1] for m, _t, _v in methods}
    return dict(sections=sections, dylibs=dylibs, imports=imports, methods=methods, selectors=selectors, commands=cmds)


def summary(data):
    p = parse(data)
    names = {1: 'SEGMENT', 2: 'SYMTAB', 0xB: 'DYSYMTAB', 0xC: 'LOAD_DYLIB', 0xD: 'ID_DYLIB', 0x1B: 'UUID', 0x1D: 'CODE_SIGNATURE',
             0x1E: 'SEGMENT_SPLIT_INFO', 0x21: 'ENCRYPTION_INFO', 0x80000022: 'DYLD_INFO_ONLY', 0x25: 'VERSION_MIN_IPHONEOS',
             0x26: 'FUNCTION_STARTS', 0x29: 'DATA_IN_CODE', 0x2A: 'SOURCE_VERSION', 0x80000018: 'LOAD_WEAK_DYLIB'}
    return dict(bytes=len(data), sha256=hashlib.sha256(data).hexdigest(),
                load_commands=[names.get(c, hex(c)) for c in p['commands']], dylibs=p['dylibs'],
                sections={n: s for n, _a, s, _o in p['sections']},
                imports=sorted(n for n, _ in p['imports']),
                methods=sorted(n for n, _t, _v in p['methods']), selectors=sorted(p['selectors']))


def build(name, sources, includes, flat, own_selectors=None, resources=(), extra_flags=(), min_methods=1):
    out = PANEL / 'out' / (name + ('-flat' if flat else ''))
    if out.exists():
        shutil.rmtree(out)                             # only ever our own out/<target> folder
    stubs = out / 'stubs'
    stubs.mkdir(parents=True)
    log, objects = [], []
    for src in sources:
        obj = out / (src.name + '.o')
        cmd = [LLVM / 'clang.exe'] + COMMON + list(extra_flags)
        for inc in includes:
            cmd += ['-I', inc]
        cmd += ['-fno-objc-arc', '-fobjc-exceptions'] if src.suffix == '.m' else ['-std=c99']
        run(cmd + ['-c', src, '-o', obj], log)
        objects.append(obj)
    exports, cache_selectors = load_index()
    wanted = undefined(objects, log)
    missing = [s for s in wanted if s not in exports]
    if missing:
        raise SystemExit('imports that the iOS 6 cache does not export: %s' % missing)
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(LIBS[0], set()).add('dyld_stub_binder')
    unsigned = out / 'HD2WiFiSettings.unsigned'
    link = [LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-headerpad', '0x80',
            '-install_name', INSTALL, '-current_version', '1.0.0', '-compatibility_version', '1.0.0']
    if flat:
        link += ['-undefined', 'dynamic_lookup', make_stub(stubs, LIBS[0], {'dyld_stub_binder'}, log)]
    else:
        link += [make_stub(stubs, lib, per_lib[lib], log) for lib in LIBS if lib in per_lib]
    run(link + ['-o', unsigned] + objects, log)

    data = legacy.sign_helper(unsigned.read_bytes(), IDENT)
    info = legacy.verify_legacy(data)
    assert info['special'] == 0 and set(info['blobs']) == {0, 65536} and info['identifier'] == IDENT
    p = parse(data)
    # every import must exist on the phone, and (two-level) in the library it is bound to
    for sym, ordinal in p['imports']:
        assert sym in exports, sym
        if not flat:
            assert 1 <= ordinal <= len(p['dylibs']) and p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
        else:
            assert ordinal == 0xFE or sym == 'dyld_stub_binder', (sym, ordinal)
    thumb = [m for m, t, _ in p['methods'] if t]
    assert not thumb, ('Objective-C callbacks must be ARM mode', thumb)
    assert len(p['methods']) >= min_methods, p['methods']
    unknown = sorted(p['selectors'] - cache_selectors)
    if own_selectors is not None:
        assert set(unknown) <= set(own_selectors), ('selectors unknown to the iOS 6 cache', sorted(set(unknown) - set(own_selectors)))
    bundle = out / 'HD2WiFiSettings.bundle'
    bundle.mkdir()
    (bundle / 'HD2WiFiSettings').write_bytes(data)
    for res in resources:
        shutil.copyfile(res, bundle / res.name)
    report = dict(target=name, link='flat dynamic_lookup (author method)' if flat else 'two-level, stub dylibs from the phone cache',
                  binary=summary(data), cdhash=hashlib.sha1(info['blobs'][0]).hexdigest(),
                  legacy_sha1_adhoc_zero_entitlements=True, code_pages=info['pages'],
                  imports_by_library={lib: sorted(per_lib[lib]) for lib in per_lib},
                  selectors_not_in_cache=unknown,
                  resources={r.name: hashlib.sha256(r.read_bytes()).hexdigest() for r in resources},
                  commands=log, runtime_tested=False)
    (out / 'BUILD.json').write_text(json.dumps(report, indent=1) + '\n', newline='\n')
    print('%s: %d bytes, %d imports, %d methods, cdhash %s' % (bundle / 'HD2WiFiSettings', len(data), len(p['imports']), len(p['methods']), report['cdhash']))
    return report


def author(flat):
    src = AUTHOR / 'leo-wifi-settings'
    empty = PANEL / 'out' / 'empty-sysroot'
    empty.mkdir(parents=True, exist_ok=True)
    return build('author', [src / 'pane.m', src / 'model.c', AUTHOR / 'leo-wifi-dhcp' / 'policy.c'],
                 [src, AUTHOR / 'leo-wifi-dhcp'], flat, resources=[src / 'Info.plist', src / 'Root.plist'],
                 extra_flags=['-isysroot', empty, '-nostdinc', '-ffreestanding'], min_methods=7)


def panel(flat, backend):
    src = PANEL / 'src'
    sources = [src / 'HD2WiFiController.m', src / 'HD2WiFiPasswordController.m', src / 'HD2WiFiViews.m',
               src / 'hd2wifi.c', src / ('hd2wifi_transport_%s.c' % backend)]
    own = json.loads((src / 'own-selectors.json').read_text())
    return build('panel' if backend == 'stub' else 'panel-' + backend, sources, [src], flat, own_selectors=own, resources=[src / 'Info.plist'],
                 extra_flags=['-Oz', '-isysroot', SDK_HEADERS, '-Wno-deprecated-declarations', '-Wno-unused-parameter',
                              '-Wno-nullability-completeness', '-Wno-objc-root-class'], min_methods=10)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('target', choices=['author', 'panel'])
    ap.add_argument('--flat', action='store_true')
    ap.add_argument('--backend', default='stub')
    a = ap.parse_args()
    author(a.flat) if a.target == 'author' else panel(a.flat, a.backend)
