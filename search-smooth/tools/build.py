"""Windows build of /usr/lib/leo-search.dylib. Output: search-smooth/out/leo-search.dylib and
out/leo_search_identity.h (hashes for the kernel; patch_kernel.py puts it into the kernel tree).
Compiler, stub libraries, signature: wifi-panel/tools/build.py. Then compares need[] of the
source with the method tables of the phone's SpringBoard and UIKit."""
import hashlib
import importlib.util
import re
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent.parent
W = HERE.parent
sys.path[:0] = [str(W / 'wifi-panel' / 'tools'), str(HERE / 'tools')]
import machotypes  # noqa: E402

spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)
IMAGE = W.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'
INSTALL, IDENT = '/usr/lib/leo-search.dylib', 'org.htcleo.search'
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib',
        '/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation']

out, log = HERE / 'out', []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)
source, obj, unsigned = HERE / 'src' / 'leosearch.c', out / 'leosearch.o', out / 'leo-search.unsigned'

rows = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", source.read_text(encoding='utf-8'))
assert len(rows) == 15, len(rows)
machotypes.check(IMAGE, rows)

wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra',
        '-Werror', '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1',
        '-isysroot', wb.SDK_HEADERS, '-c', source, '-o', obj], log)
wb.LIBS[:] = LIBS
exports, _selectors = wb.load_index()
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
    assert p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal, p['dylibs'])
(out / 'leo-search.dylib').write_bytes(data)
sha, cd = hashlib.sha256(data).digest(), machotypes.cdhash(data)
row = lambda b: ','.join('0x%02x' % x for x in b)  # noqa: E731
(out / 'leo_search_identity.h').write_text('''/* written by work/search-smooth/tools/build.py, do not edit */
#ifndef LEO_SEARCH_IDENTITY_H
#define LEO_SEARCH_IDENTITY_H
/* the one leo-search.dylib that this kernel lets run inside SpringBoard */
#define LEO_SEARCH_FILE "%s"
#define LEO_SEARCH_BYTES %d
static const unsigned char leo_search_sha256[32]={%s};
static const unsigned char leo_search_cdhash[20]={%s};
#endif
''' % (INSTALL, len(data), row(sha), row(cd)), newline='\n')
print('leo-search.dylib: %d bytes, cdhash %s' % (len(data), cd.hex()))
print('imports:', ' '.join(n for n, _ in p['imports']))
