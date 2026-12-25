"""build_lib.py   PC test of lib\\choose.c, then leo-weather-place.dylib -> place\\out. Nothing is put on a card. Idle priority.
As camera\\next\\tools\\build_lib.py: every import and selector is looked up in the phone's own iOS 6 cache."""
import ctypes
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path

PLACE = Path(__file__).resolve().parents[1]
k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.dont_write_bytecode = True
sys.path.insert(0, str(PLACE.parents[1] / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

out, log, objects = PLACE / 'out', [], []
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)
clang = wb.LLVM / 'clang.exe'
GCC = r'E:\Tools\msys64\ucrt64\bin'
import os  # noqa: E402
env = dict(os.environ, PATH=GCC + os.pathsep + os.environ['PATH'])
exe = out / 'choose_test.exe'
subprocess.run([GCC + r'\gcc.exe', '-Wall', '-Wextra', '-Werror', '-O2', '-o', str(exe), str(PLACE / 'test/choose_test.c'), str(PLACE / 'lib/choose.c')], check=True, env=env)
subprocess.run([str(exe)], check=True, env=env)
exe.unlink()

NAME, IDENT = 'leo-weather-place', 'org.htcleo.weather-place'
wb.LIBS += ['/System/Library/Frameworks/CoreLocation.framework/CoreLocation']
SOURCES = [PLACE / 'lib/place.m', PLACE / 'lib/choose.c']
common = [clang, '-target', 'armv7-apple-ios6.0', '-marm', '-fPIC', '-fno-stack-protector', '-Wall', '-Wextra', '-Werror', '-isysroot', wb.SDK_HEADERS,
          '-ffile-prefix-map=%s=.' % PLACE, '-Wno-deprecated-declarations', '-Wno-nullability-completeness', '-Wno-availability',
          '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-unknown-warning-option']
for p in SOURCES:
    objects.append(out / (p.name + '.o'))
    more = ['-Os', '-fobjc-arc', '-fobjc-exceptions', '-fblocks'] if p.suffix == '.m' else ['-O2', '-std=gnu99']
    wb.run(common + more + ['-c', p, '-o', objects[-1]], log)
exports, cache_selectors = wb.load_index()
wanted = wb.undefined(objects, log)
missing = [s for s in wanted if s not in exports]
assert not missing, ('not on the phone', missing)
per = {wb.LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per.setdefault(exports[s], set()).add(s)
raw = out / (NAME + '.unsigned')
wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', '/usr/lib/%s.dylib' % NAME, '-current_version', '1.0.0',
        '-compatibility_version', '1.0.0', *[wb.make_stub(stubs, lib, per[lib], log) for lib in wb.LIBS if lib in per], '-o', raw, *objects], log)
data = bytes(wb.legacy.sign_helper(raw.read_bytes(), IDENT))
assert wb.legacy.verify_legacy(data)['identifier'] == IDENT and struct.unpack_from('<I', data, 12)[0] == 6
p = wb.parse(data)
for sym, n in p['imports']:
    assert p['dylibs'][n - 1] == exports[sym], (sym, n)
strange = sorted(p['selectors'] - cache_selectors)
assert not strange, ('selectors that iOS 6 does not have', strange)
source = (PLACE / 'lib/place.m').read_text(encoding='utf-8')
for name in re.findall(r'\{(?:manager|updater), "([^"]+)"', source):
    assert name in cache_selectors, name
assert not any(w in data for w in (b'Users', b'USER', b'Ai Project'))
(out / (NAME + '.dylib')).write_bytes(data)
for x in [raw, *objects, *stubs.iterdir()]:
    x.unlink()
stubs.rmdir()
print('%s.dylib: %d bytes, sha256 %s' % (NAME, len(data), hashlib.sha256(data).hexdigest()))
print('   ', [d.rsplit('/', 1)[1] for d in p['dylibs']], len(p['imports']), 'imports')
