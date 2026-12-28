r"""build.py lib4   home1228\lib4\leo-search.dylib = all sources of winkey\screen (unchanged) + src\extras.c + wifi-1228\home\wifilink.c + htc-clock\src\htcclock.c (the clock, new against lib3), and leo_search_identity.h for the kernel.
Every method named in the sources is compared with the phone's own SpringBoard and frameworks. Idle, one compiler at a time, a few seconds.
out\ (2E39261C), next\ (F87DF277) and lib3\ (EA70B7EF), the last two with their sources in src\, are final and known to a kernel by hash: they are not built again."""
import ctypes
import hashlib
import importlib.util
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parent
KEY = W / 'winkey'
sys.path[:0] = [str(W / 'wifi-panel' / 'tools'), str(W / 'search-smooth' / 'tools')]
import dyldcache  # noqa: E402
import machotypes  # noqa: E402

spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)
FW = '/System/Library/Frameworks/'
IOKIT = FW + 'IOKit.framework/Versions/A/IOKit'
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib', FW + 'CoreFoundation.framework/CoreFoundation', IOKIT]
IDENT, INSTALL = 'org.htcleo.search', '/usr/lib/leo-search.dylib'
SOURCES = [W / 'search-smooth' / 'src' / 'leosearch.c', KEY / 'screen' / 'src' / 'winkey.c', KEY / 'src' / 'homevoice.c',
           W / 'voice' / 'src' / 'voicepanel.c', W / 'keyvib' / 'src' / 'keyvib.c', W / 'folderkeys' / 'src' / 'foldername.c',
           H / 'src' / 'extras.c', W / 'wifi-1228' / 'home' / 'wifilink.c']
if sys.argv[1:] != ['lib4']:
    sys.exit(__doc__)
SOURCES += [H / 'src' / 'swipe.c', H / 'src' / 'uninstall.c', H / 'src' / 'locklyrics.c', W / 'lyrics' / 'lrc.c', W / 'htc-clock' / 'src' / 'htcclock.c']
LIBS += [FW + 'CoreGraphics.framework/CoreGraphics', FW + 'UIKit.framework/UIKit']
out, log = H / 'lib4', []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)

own = machotypes.springboard((W / 'search-smooth' / 'ref' / 'SpringBoard.bin').read_bytes())
cache = dyldcache.Cache(str(W.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'))
fw = [cache.classes(cache.find(n)[1]) for n in ('/UIKit', '/QuartzCore')]


def types(kind, cls, sel):
    if cls.startswith('SB') or cls == 'SpringBoard':
        return own.get((kind, cls, sel))
    for c in fw:
        name = cls
        while name in c:
            i = cache.class_info(c[name])
            for n, t, _imp in i['class_methods' if kind == '+' else 'instance_methods']:
                if n == sel:
                    return t
            name = i['superclass']
    return None


rows = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", ''.join(p.read_text(encoding='utf-8') for p in SOURCES))
for kind, cls, sel, t in rows:
    assert types(kind, cls, sel) == t, (kind, cls, sel, types(kind, cls, sel))
print("%d methods: as on the phone" % len(rows))

objs = []
for src in SOURCES:
    objs.append(out / (src.stem + '.o'))
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra',
            '-Werror', '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-Wno-availability', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1',
            '-isysroot', wb.SDK_HEADERS, '-I', KEY / 'kernel', '-I', W / 'xnu-hd2' / 'xnu' / 'bsd' / 'kern', '-I', W / 'keyvib' / 'kernel', '-c', src, '-o', objs[-1]], log)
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
(out / 'leo_search_identity.h').write_text(header.replace('search-smooth/tools/build.py', 'home1228/build.py'), encoding='utf-8', newline='\n')
(out / 'SHA256').write_text(hashlib.sha256(data).hexdigest())
print('leo-search.dylib: %d bytes, sha256 %s' % (len(data), hashlib.sha256(data).hexdigest()))
