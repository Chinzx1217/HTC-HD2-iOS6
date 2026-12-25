"""build.py   voice\\out2\\leo-search.dylib = the unchanged sources of search-smooth, winkey.c and homevoice.c (winkey\\src) + src\\voicepanel.c,
and leo_search_identity.h for the kernel. voice\\out (72CC8FFB) stays the file of the kernels B14g to B14v, winkey\\out2 that of B11 to B14f. Made from winkey\\build.py. Idle priority."""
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
KEY = W / 'winkey'
sys.path[:0] = [str(W / 'wifi-panel' / 'tools'), str(W / 'search-smooth' / 'tools')]
import machotypes  # noqa: E402

spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)
FW = '/System/Library/Frameworks/'
IOKIT = FW + 'IOKit.framework/Versions/A/IOKit'
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib', FW + 'CoreFoundation.framework/CoreFoundation', IOKIT]
IDENT, INSTALL = 'org.htcleo.search', '/usr/lib/leo-search.dylib'
SOURCES = [W / 'search-smooth' / 'src' / 'leosearch.c', KEY / 'src' / 'winkey.c', KEY / 'src' / 'homevoice.c', HERE / 'src' / 'voicepanel.c']
out, log = HERE / 'out2', []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)

# the methods winkey.c calls: exactly those of the phone's SpringBoard
board = (W / 'search-smooth' / 'ref' / 'SpringBoard.bin').read_bytes()
own = machotypes.springboard(board)
rows = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", ''.join(p.read_text(encoding='utf-8') for p in SOURCES[1:]))
assert len(rows) == 21, len(rows)
for kind, cls, sel, types in rows:
    assert own.get((kind, cls, sel)) == types, (kind, cls, sel, own.get((kind, cls, sel)))
assert IOKIT.encode() in board, 'SpringBoard does not load IOKit itself'
print('%d methods: as in the phone\'s SpringBoard; IOKit is loaded there anyway' % len(rows))

objs = []
for src in SOURCES:
    objs.append(out / (src.stem + '.o'))
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra',
            '-Werror', '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1',
            '-isysroot', wb.SDK_HEADERS, '-I', KEY / 'kernel', '-c', src, '-o', objs[-1]], log)
wb.LIBS[:] = LIBS
index, _s = wb.load_index()
wanted = wb.undefined(objs, log)
missing = [s for s in wanted if s not in index]
assert not missing, missing
per = {LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per.setdefault(index[s], set()).add(s)
raw = out / 'leo-search.unsigned'
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', INSTALL,
        '-current_version', '1.0.0', '-compatibility_version', '1.0.0',
        *[wb.make_stub(stubs, lib, per[lib], log) for lib in LIBS if lib in per], '-o', raw, *objs], log)
data = bytes(wb.legacy.sign_helper(raw.read_bytes(), IDENT))
assert wb.legacy.verify_legacy(data)['identifier'] == IDENT and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, n in p['imports']:
    assert p['dylibs'][n - 1] == index[sym], (sym, n)
(out / 'leo-search.dylib').write_bytes(data)
header = (W / 'search-smooth' / 'out' / 'leo_search_identity.h').read_text(encoding='utf-8')
hexes = lambda b: ','.join('0x%02x' % x for x in b)  # noqa: E731
for pattern, new in ((r'(LEO_SEARCH_BYTES )\d+', str(len(data))), (r'(leo_search_sha256\[32\]=\{)[^}]*', hexes(hashlib.sha256(data).digest())),
                     (r'(leo_search_cdhash\[20\]=\{)[^}]*', hexes(machotypes.cdhash(data)))):
    header, n = re.subn(pattern, lambda m: m[1] + new, header)
    assert n == 1, pattern
(out / 'leo_search_identity.h').write_text(header.replace('search-smooth/tools/build.py', 'voice/build.py'), encoding='utf-8', newline='\n')
print('leo-search.dylib: %d bytes, sha256 %s' % (len(data), hashlib.sha256(data).hexdigest()))
print('imports:', *[n for n, _o in p['imports']])
