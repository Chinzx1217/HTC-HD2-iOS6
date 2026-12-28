"""build_lib.py [--test N]   leo-camera.dylib (Apple's Camera app with the HD2's picture) -> next11\\out\\leo-camera.dylib. Nothing is put on a card.
--test N: for the EMULATOR ONLY, no kernel device: 1 moving colour bars, 2 never a picture, 3 stops after 5 s,
4 all of them by turns (lib/own.m) -> next\\out\\test-N\\leo-camera.dylib
As back-key\\tools\\build.py and youtube\\tools\\build_app.py: every import and selector is looked up in the phone's own iOS 6 cache. Idle priority."""
import ctypes
import hashlib
import re
import struct
import sys
from pathlib import Path

NEXT = Path(__file__).resolve().parents[1]
k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.dont_write_bytecode = True
sys.path.insert(0, str(NEXT.parents[1] / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

FW = '/System/Library/Frameworks/%s.framework/%s'
wb.LIBS += [FW % (n, n) for n in ('AudioToolbox', 'AVFoundation', 'ImageIO')]
test = int(sys.argv[2]) if sys.argv[1:2] == ['--test'] else 0
assert test in (0, 1, 2, 3, 4)
out = NEXT / 'out' / ('test-%d' % test if test else '')
stubs, log, objects = out / 'stubs', [], []
stubs.mkdir(parents=True, exist_ok=True)
SOURCES = [NEXT / 'lib/leocamera.m', NEXT / 'lib/own.m', NEXT / 'app/HD2CameraSource.m', NEXT / 'app/picture.c']
common = [wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIC', '-fno-stack-protector', '-Wall', '-Wextra', '-Werror', '-isysroot', wb.SDK_HEADERS,
          '-I', NEXT / 'app', '-I', NEXT / 'kernel', '-ffile-prefix-map=%s=.' % NEXT, '-DHD2_TEST_PATTERN=%d' % test, '-DHD2_REPORT=%d' % (test > 0), '-Wno-deprecated-declarations', '-Wno-unused-parameter',
          '-Wno-nullability-completeness', '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-sign-compare', '-Wno-arc-retain-cycles']
for p in SOURCES:
    objects.append(out / (p.name + '.o'))
    more = ['-Os', '-fobjc-arc', '-fobjc-exceptions', '-fblocks'] if p.suffix == '.m' else ['-O2', '-mcpu=cortex-a8', '-mfpu=neon', '-std=gnu99']
    wb.run(common + more + ['-c', p, '-o', objects[-1]], log)
exports, cache_selectors = wb.load_index()
wanted = wb.undefined(objects, log)
missing = [s for s in wanted if s not in exports]
assert not missing, ('not on the phone', missing)
per = {wb.LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per.setdefault(exports[s], set()).add(s)
raw = out / 'leo-camera.unsigned'
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', '/usr/lib/leo-camera.dylib', '-current_version', '1.0.0',
        '-compatibility_version', '1.0.0', *[wb.make_stub(stubs, lib, per[lib], log) for lib in wb.LIBS if lib in per], '-o', raw, *objects], log)
data = bytes(wb.legacy.sign_helper(raw.read_bytes(), 'org.htcleo.camera'))
assert wb.legacy.verify_legacy(data)['identifier'] == 'org.htcleo.camera' and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, n in p['imports']:
    assert p['dylibs'][n - 1] == exports[sym], (sym, n)
text = '\n'.join(q.read_text(encoding='utf-8') for q in SOURCES + [NEXT / 'app/HD2CameraSource.h', NEXT / 'app/main.m'])
own = {x for m in re.finditer(r'^\s*[-+]\s*\([^{;]*?\)\s*([^{;]+?)\s*[{;]', text, re.M) for x in [''.join(y + ':' for y in re.findall(r'(\w+)\s*:', m.group(1))) or m.group(1).split()[0]]}
props = {n for q in re.findall(r'@property\s*(?:\((?:[^()]|\([^)]*\))*\))?([^;]*;)', text) for n in re.findall(r'(\w+)\s*\)?\s*[,;(]', q)}
own |= props | {'set%s%s:' % (x[0].upper(), x[1:]) for x in props}
strange = sorted(p['selectors'] - cache_selectors - own)
assert not strange, ('selectors that neither iOS 6 nor we have', strange)
assert not any(w in data for w in (b'Users', b'USER', b'Ai Project'))
(out / 'leo-camera.dylib').write_bytes(data)
print('leo-camera.dylib%s: %d bytes, sha256 %s' % (' TEST %d, EMULATOR ONLY' % test if test else '', len(data), hashlib.sha256(data).hexdigest()))
print('   ', [d.rsplit('/', 1)[1] for d in p['dylibs']], len(p['imports']), 'imports')
