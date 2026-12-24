"""build.py   keyvib\\out\\leo-back.dylib and leo-search.dylib = the unchanged source of back-key / search-smooth + src\\keyvib.c,
and leo_search_identity.h for the kernel. Same compiler, stubs and signature as their own build scripts. Idle priority."""
import ctypes
import hashlib
import importlib.util
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
W = HERE.parent
sys.path[:0] = [str(W / 'wifi-panel' / 'tools'), str(W / 'search-smooth' / 'tools')]
import machotypes  # noqa: E402

spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)
IMAGE = W.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'
FW = '/System/Library/Frameworks/'
BASE = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib', FW + 'CoreFoundation.framework/CoreFoundation']
JOBS = [('leo-back', 'org.htcleo.back', W / 'back-key' / 'src' / 'leoback.c', BASE + [FW + 'IOKit.framework/Versions/A/IOKit']),
        ('leo-search', 'org.htcleo.search', W / 'search-smooth' / 'src' / 'leosearch.c', BASE)]
out, log = HERE / 'out', []
MINE = HERE / 'src' / 'keyvib.c'
rows = [('-', c, s, t) for c, s, t in re.findall(r'own_method\("(\w+)", "([\w:]+)", "([^"]+)"\)', MINE.read_text(encoding='utf-8'))]
assert len(rows) == 2
machotypes.check(IMAGE, rows)
exports, _ = wb.load_index()


def make(name, ident, source, libs):
    d = out / name
    (d / 'stubs').mkdir(parents=True, exist_ok=True)
    objs = []
    for src in (source, MINE):
        objs.append(d / (src.stem + '.o'))
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra',
                '-Werror', '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1',
                '-isysroot', wb.SDK_HEADERS, '-I', HERE / 'kernel', '-c', src, '-o', objs[-1]], log)
    wb.LIBS[:] = libs
    index, _s = wb.load_index()
    wanted = wb.undefined(objs, log)
    missing = [s for s in wanted if s not in index]
    assert not missing, missing
    per = {libs[0]: {'dyld_stub_binder'}}
    for s in wanted:
        per.setdefault(index[s], set()).add(s)
    raw = d / (name + '.unsigned')
    wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', '/usr/lib/%s.dylib' % name,
            '-current_version', '1.0.0', '-compatibility_version', '1.0.0',
            *[wb.make_stub(d / 'stubs', lib, per[lib], log) for lib in libs if lib in per], '-o', raw, *objs], log)
    data = bytes(wb.legacy.sign_helper(raw.read_bytes(), ident))
    assert wb.legacy.verify_legacy(data)['identifier'] == ident and struct.unpack_from('<I', data, 12)[0] == 6
    p = wb.parse(data)
    for sym, n in p['imports']:
        assert p['dylibs'][n - 1] == index[sym], (sym, n)
    (out / (name + '.dylib')).write_bytes(data)
    print('%s.dylib: %d bytes, sha256 %s' % (name, len(data), hashlib.sha256(data).hexdigest()))
    print('   imports', *[n for n, _o in p['imports']])
    return data


for job in JOBS:
    data = make(*job)
header = (W / 'search-smooth' / 'out' / 'leo_search_identity.h').read_text(encoding='utf-8')
hexes = lambda b: ','.join('0x%02x' % x for x in b)  # noqa: E731
for pattern, new in ((r'(LEO_SEARCH_BYTES )\d+', str(len(data))), (r'(leo_search_sha256\[32\]=\{)[^}]*', hexes(hashlib.sha256(data).digest())),
                     (r'(leo_search_cdhash\[20\]=\{)[^}]*', hexes(machotypes.cdhash(data)))):
    header, n = re.subn(pattern, lambda m: m[1] + new, header)
    assert n == 1, pattern
(out / 'leo_search_identity.h').write_text(header.replace('search-smooth/tools/build.py', 'keyvib/build.py'), encoding='utf-8', newline='\n')
