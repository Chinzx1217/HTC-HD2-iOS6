#!/usr/bin/env python3
"""Windows build of leo-back.dylib (the back key inside apps). Reuses
work/wifi-panel/tools/build.py. Output: work/back-key/out/leo-back.dylib"""
import importlib.util
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location('wifi_build', HERE.parent / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)

INSTALL, IDENT = '/usr/lib/leo-back.dylib', 'org.htcleo.back'
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib',
        '/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation',
        '/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit']

out, log = HERE / 'out', []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)
obj, unsigned = out / 'leoback.o', out / 'leo-back.unsigned'
wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra',
        '-Werror', '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1',
        '-isysroot', wb.SDK_HEADERS, '-c', HERE / 'src' / 'leoback.c', '-o', obj], log)
wb.LIBS[:] = LIBS
exports, selectors = wb.load_index()
wanted = wb.undefined([obj], log)
missing = [s for s in wanted if s not in exports]
assert not missing, missing
per_lib = {LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per_lib.setdefault(exports[s], set()).add(s)
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', INSTALL,
        '-current_version', '1.0.0', '-compatibility_version', '1.0.0',
        *[wb.make_stub(stubs, lib, per_lib[lib], log) for lib in LIBS if lib in per_lib], '-o', unsigned, obj], log)
data = bytes(wb.legacy.sign_helper(unsigned.read_bytes(), IDENT))
info = wb.legacy.verify_legacy(data)
assert info['identifier'] == IDENT and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, ordinal in p['imports']:
    assert p['dylibs'][ordinal - 1] == exports[sym],(sym, ordinal, p['dylibs'])
for name in ('currentBackButton', '_shouldPopForTouchAtPoint:', '_popForTouchAtPoint:', 'convertPoint:fromView:', 'hitTest:withEvent:',
             'isDescendantOfView:', 'isIgnoringInteractionEvents', 'applicationState', 'keyWindow'):
    print('%-30s %s' % (name, 'in the cache' if name in selectors else 'NOT in the index'))
(out / 'leo-back.dylib').write_bytes(data)
print('leo-back.dylib: %d bytes, imports %s' % (len(data), [n for n, _ in p['imports']]))
print(p['dylibs'], wb.summary(data)['load_commands'])
