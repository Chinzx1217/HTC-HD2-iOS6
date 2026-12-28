"""build_dylib.py   web-sites\\tls\\leotls.c + repair\\inject.c with out\\repair.inc + web\\out\\tls\\libhd2tls.a (unchanged) -> web-sites\\out\\leo-tls.dylib (armv7, iOS 6, signed as our other libraries). Idle priority.
Every import is looked up in the phone's own iOS 6 cache."""
import hashlib
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE.parent / 'web' / 'tools'))

import build_tls as t                                       # sets the priority

wb = t.wb
FW = '/System/Library/Frameworks/'
LIBS = ['/usr/lib/libSystem.B.dylib', FW + 'CoreFoundation.framework/CoreFoundation', FW + 'Security.framework/Security', '/usr/lib/libobjc.A.dylib']
OUT = HERE / 'out'
work = OUT / 'dylib'
(work / 'stubs').mkdir(parents=True, exist_ok=True)
log = []
obj, lib = work / 'leotls.o', t.HERE / 'out' / 'tls' / 'libhd2tls.a'
wb.run([wb.LLVM / 'clang.exe', *t.FLAGS, '-mthumb', '-Os', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-Wno-availability',
        '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-c', '-ffile-prefix-map=%s=web' % HERE, HERE / 'tls' / 'leotls.c', '-o', obj], log)
extra = work / 'inject.o'
wb.run([wb.LLVM / 'clang.exe', *t.FLAGS, '-mthumb', '-Os', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-Wno-availability',
        '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-c', '-ffile-prefix-map=%s=web' % HERE, '-I', OUT, HERE / 'repair' / 'inject.c', '-o', extra], log)
one = work / 'one.o'
wb.run([wb.LD, '-arch', 'armv7', '-r', '-ios_version_min', '6.0', '-o', one, obj, extra, lib], log)
wb.LIBS[:] = LIBS
index, _ = wb.load_index()
wanted = wb.undefined([one], log)
missing = [s for s in wanted if s not in index]
assert not missing, missing
per = {LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per.setdefault(index[s], set()).add(s)
raw = work / 'leo-tls.unsigned'
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-x', '-install_name', '/usr/lib/leo-tls.dylib',
        '-current_version', '1.0.0', '-compatibility_version', '1.0.0', '-headerpad', '0x80', '-map', work / 'map.txt',
        *[wb.make_stub(work / 'stubs', x, per[x], log) for x in LIBS if x in per], '-o', raw, obj, extra, lib], log)
data = bytes(wb.legacy.sign_helper(raw.read_bytes(), 'org.htcleo.tls'))
assert wb.legacy.verify_legacy(data)['identifier'] == 'org.htcleo.tls' and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, n in p['imports']:
    assert p['dylibs'][n - 1] == index[sym], (sym, n)
assert b'Users' not in data and b'Ai Project' not in data
(OUT / 'leo-tls.dylib').write_bytes(data)
print('leo-tls.dylib:', len(data), 'bytes, sha256', hashlib.sha256(data).hexdigest())
print({k: v for k, v, in ((n, s) for n, _a, s, _o in p['sections'])})
print('imports', *[n for n, _ in p['imports']])
sys.exit()
