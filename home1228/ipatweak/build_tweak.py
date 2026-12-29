"""build_tweak.py   out\\HD2TestGood.dylib only, with the functions of cydia\\tweaks\\build.py. One core, Idle."""
import ctypes
import hashlib
import shutil
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(-1), 8)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parents[1]
OLD = W / 'compass/smooth/out'
FW = '/System/Library/Frameworks/'
sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()  # noqa: E731
assert sha(OLD / 'leo-back.dylib').startswith('315955db')
out = H / 'out'
out.mkdir(exist_ok=True)


tool = W / 'keyvib/build.py'
text = tool.read_text(encoding='utf-8')
text = text[:text.index("header = (W / 'search-smooth'")]
text = text[:text.index('for job in JOBS:')] if 'for job in JOBS:' in text else text
g = {'__file__': str(tool), '__name__': 'tool'}
exec(compile(text, str(tool), 'exec'), g)
wb, log = g['wb'], []
C, SUB, CS = FW + 'CoreFoundation.framework/CoreFoundation', '/usr/lib/libsubstrate.dylib', '/Library/Frameworks/CydiaSubstrate.framework/CydiaSubstrate'
SYS = ['/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib', C]
APP = SYS + [FW + 'Foundation.framework/Foundation', FW + 'UIKit.framework/UIKit']
OURS = {'_MSHookMessageEx', '_MSHookMessage', '_MSGetImageByName', '_MSFindSymbol'}


def make(name, install, ident, source, libs, extra=()):
    d = out / 'work' / name
    (d / 'stubs').mkdir(parents=True, exist_ok=True)
    o = d / 'x.o'
    more = ['-fno-objc-arc', '-fobjc-exceptions'] if source.suffix == '.m' else ['-std=gnu99']
    wb.run([wb.LLVM / 'clang.exe', *wb.COMMON, '-Os', *more, '-fvisibility=hidden', '-Wno-nullability-completeness', '-Wno-expansion-to-defined',
            '-Wno-deprecated-declarations', '-Wno-unguarded-availability', '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unused-parameter',
            '-isysroot', wb.SDK_HEADERS, '-ffile-prefix-map=%s=.' % H, '-c', source, '-o', o], log)
    wb.LIBS[:] = libs
    index, known = wb.load_index()
    index.update({s: SUB for s in extra})
    wanted = wb.undefined([o], log)
    missing = [s for s in wanted if s not in index]
    assert not missing, missing
    per = {libs[0]: {'dyld_stub_binder'}}
    for s in wanted:
        per.setdefault(index[s], set()).add(s)
    raw = d / 'x.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', install, '-current_version', '1.0.0',
            '-compatibility_version', '1.0.0', *[wb.make_stub(d / 'stubs', lib, per[lib], log) for lib in [*libs, SUB] if lib in per], '-o', raw, o], log)
    data = bytes(wb.legacy.sign_helper(raw.read_bytes(), ident))
    assert wb.legacy.verify_legacy(data)['identifier'] == ident and struct.unpack_from('<I', data, 12)[0] == 6
    p = wb.parse(data)
    for sym, n in p['imports']:
        assert p['dylibs'][n - 1] == index[sym], (sym, n)
    (out / name).write_bytes(data)
    print('%-22s %6d bytes %s  selectors iOS 6 does not know: %s' % (name, len(data), sha(out / name)[:8].upper(), sorted(p['selectors'] - known) or 'none'))
    return p


TESTS = '/Library/MobileSubstrate/DynamicLibraries/'
make('HD2TestGood.dylib', TESTS + 'HD2TestGood.dylib', 'org.htcleo.testgood', H / 'src/testgood.m', APP, OURS)
shutil.rmtree(out / 'work')
