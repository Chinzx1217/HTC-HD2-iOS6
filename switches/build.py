"""build.py   src -> out\\leo-switches.dylib and out\\leo_switches_identity.h (for the kernel). Compiler, stubs and signature are those of
wifi-panel\\tools\\build.py. Every method the library asks for is looked up in the phone's own SpringBoard and shared cache first. Idle."""
import ctypes
import hashlib
import importlib.util
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000 if 'fast' in sys.argv else 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
W = HERE.parent
sys.path[:0] = [str(W / 'wifi-panel' / 'tools'), str(W / 'search-smooth' / 'tools')]
import dyldcache  # noqa: E402
import machotypes  # noqa: E402

spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
wb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wb)
FW, PF = '/System/Library/Frameworks/', '/System/Library/PrivateFrameworks/'
IOKIT = FW + 'IOKit.framework/Versions/A/IOKit'
LIBS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib'] + [
    FW + '%s.framework/%s' % (n, n) for n in ('CoreFoundation', 'Foundation', 'UIKit', 'CoreGraphics')] + [
    IOKIT, PF + 'BackBoardServices.framework/BackBoardServices', PF + 'Celestial.framework/Celestial']
IDENT, INSTALL = 'org.htcleo.switches', '/usr/lib/leo-switches.dylib'
SOURCES = [HERE / 'src' / 'switches.m', HERE / 'src' / 'draw.c']
out, log = HERE / 'out', []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)

board = (W / 'search-smooth' / 'ref' / 'SpringBoard.bin').read_bytes()
own = machotypes.springboard(board)
cache = dyldcache.Cache(str(W.parent / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'))
rows = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\",\s*\"([^\"]+)\" \}", SOURCES[0].read_text(encoding='utf-8'))
assert len(rows) == 32, len(rows)
IMAGE = {'BluetoothManager': '/BluetoothManager', 'CLLocationManager': '/CoreLocation', 'AVSystemController': '/Celestial'}
for kind, cls, sel, types in rows:
    if cls in IMAGE:
        info = cache.class_info(cache.classes(cache.find(IMAGE[cls])[1])[cls])
        have = {n: t for n, t, _i in info['class_methods' if kind == '+' else 'instance_methods']}.get(sel)
    else:
        have = own.get((kind, cls, sel))
    assert have == types, (kind, cls, sel, have)
for lib in LIBS + [cache.find(i)[0] for i in IMAGE.values()]:
    if not lib.startswith('/usr/lib/lib'):
        assert lib.encode() in board or lib.endswith('/Foundation'), 'SpringBoard does not load ' + lib
print("%d methods: as in the phone's SpringBoard and shared cache; every library is one SpringBoard loads anyway" % len(rows))

objs = []
for src in SOURCES:
    objs.append(out / (src.name + '.o'))
    if 'link' in sys.argv and objs[-1].exists() and objs[-1].stat().st_mtime > src.stat().st_mtime:       # "build.py link": only what is older than its source
        continue
    flags = ['-marm', '-fno-objc-arc', '-fobjc-exceptions', '-Wno-deprecated-declarations', '-Wno-objc-root-class'] if src.suffix == '.m' else ['-mthumb', '-std=c99']
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-fPIC', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
            '-Wno-nullability-completeness', '-Wno-expansion-to-defined', *flags, '-isysroot', wb.SDK_HEADERS, '-c', src, '-o', objs[-1]], log)
wb.LIBS[:] = LIBS
index, selectors = wb.load_index()
wanted = wb.undefined(objs, log)
missing = [s for s in wanted if s not in index]
assert not missing, missing
per = {LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per.setdefault(index[s], set()).add(s)
raw = out / 'leo-switches.unsigned'
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', INSTALL,
        '-current_version', '1.0.0', '-compatibility_version', '1.0.0',
        *[wb.make_stub(stubs, lib, per[lib], log) for lib in LIBS if lib in per], '-o', raw, *objs], log)
data = bytes(wb.legacy.sign_helper(raw.read_bytes(), IDENT))
assert wb.legacy.verify_legacy(data)['identifier'] == IDENT and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, n in p['imports']:
    assert p['dylibs'][n - 1] == index[sym], (sym, n)
unknown = p['selectors'] - selectors - {r[2] for r in rows}
assert not unknown, ('selectors nobody on the phone has', unknown)
assert not [m for m, thumb, _v in p['methods'] if thumb], 'our methods must be ARM code'
(out / 'leo-switches.dylib').write_bytes(data)
hexes = lambda b: ','.join('0x%02x' % x for x in b)  # noqa: E731
(out / 'leo_switches_identity.h').write_text('''/* written by work/switches/build.py, do not edit */
#ifndef LEO_SWITCHES_IDENTITY_H
#define LEO_SWITCHES_IDENTITY_H
/* the one leo-switches.dylib that this kernel lets run inside SpringBoard */
#define LEO_SWITCHES_FILE "%s"
#define LEO_SWITCHES_BYTES %d
static const unsigned char leo_switches_sha256[32]={%s};
static const unsigned char leo_switches_cdhash[20]={%s};
#endif
''' % (INSTALL, len(data), hexes(hashlib.sha256(data).digest()), hexes(machotypes.cdhash(data))), encoding='utf-8', newline='\n')
print('leo-switches.dylib: %d bytes, sha256 %s' % (len(data), hashlib.sha256(data).hexdigest()))
print('imports:', *[n for n, _o in p['imports']])
