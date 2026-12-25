"""GLEngine and hd2gltest for armv7, iOS 6 -> gpu-gl/out/ios. Nothing is put on a card or in an image.
--test: only GLEngine-test, with COVERAGE_COMPLETE=1, for the emulator's card (test/gl_emu.py). The same bytes are kept as
GLEngine-PHONE-AFTER-CLEAN-TRACE: what was tested is what the phone gets, but only once the test was clean (tools/card_gl.py --phone)."""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

out = HERE / 'out' / 'ios'
stubs = out / 'stubs'
stubs.mkdir(parents=True, exist_ok=True)
GLI = ['ChoosePixelFormat', 'DestroyPixelFormat', 'QueryRendererInfo', 'DestroyRendererInfo', 'CreateContext', 'CreateContextWithShared', 'DestroyContext',
       'AttachDrawable', 'AttachDrawableWithOptions', 'SetInteger', 'GetInteger', 'GetAttribute', 'SetAttribute', 'CopyAttributes', 'GetVersion', 'BindViewES',
       'PresentViewES', 'InitializeLibrary']


def build(name, sources, ident, executable, flags=()):
    log, objects = [], []
    for s in sources:
        o = out / (name + '-' + s.name + '.o')
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIC', '-fno-stack-protector', '-fvisibility=hidden', '-O2', '-std=gnu99', '-Wall',
                '-Wextra', '-Werror', '-Wno-multichar', '-Wno-sign-compare', '-Wno-incompatible-sysroot', '-D_FORTIFY_SOURCE=0', *flags, '-isysroot', wb.SDK_HEADERS,
                '-c', s, '-o', o], log)
        objects.append(o)
    exports, _ = wb.load_index()
    wanted = wb.undefined(objects, log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, ('not on the phone', missing)
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).add('dyld_stub_binder')
    unsigned = out / (name + '.unsigned')
    kind = ['-pie', '-no_encryption', '-e', '_main', '-headerpad', '0x200'] if executable else \
        ['-dylib', '-x', '-headerpad', '0x80', '-install_name', '/usr/lib/leo-gl']
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0'] + kind + ['-o', unsigned] + objects +
           [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib], log)
    raw = bytearray(unsigned.read_bytes())
    if executable:                                   # the signer wants a dylib; the type goes back afterwards, as in torch/tools/build_app.py
        assert struct.unpack_from('<I', raw, 12)[0] == 2
        struct.pack_into('<I', raw, 12, 6)
    data = bytearray(wb.legacy.sign_helper(bytes(raw), ident))
    if executable:
        struct.pack_into('<I', data, 12, 2)
        data = wb.legacy.rehash_existing(bytes(data))
    data = bytes(data)
    wb.legacy.verify_legacy(data)
    p = wb.parse(data)
    for sym, ordinal in p['imports']:
        assert p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
    (out / name).write_bytes(data)
    print(name, len(data), 'bytes;', p['dylibs'])
    print('  imports:', ' '.join(sorted(n for n, _ in p['imports'])))
    return log


E, K, T = HERE / 'engine', HERE / 'kernel', HERE / 'test'
NAME, FLAGS = ('GLEngine-test', ['-DCOVERAGE_COMPLETE=1']) if '--test' in sys.argv else ('GLEngine', [])
build(NAME, [E / 'gli_ios.c', E / 'hgl_core.c', E / 'hgl_shader.c', E / 'hgl_soft.c', E / 'hgl_fast.c', E / 'hgl_align.c', E / 'hgl_guard.c', E / 'hgl_watch.c', E / 'hgl_gpu.c', E / 'hgl_cost.c', K / 'hd2gl_check.c'], 'org.htcleo.glengine', False, FLAGS)
have = wb.run([wb.LLVM / 'llvm-nm.exe', '-g', '--defined-only', out / NAME], []).split()
lost = [g for g in GLI if '_gli' + g not in have]
assert not lost, lost
print('  all', len(GLI), 'functions of eagl_init are exported')
if FLAGS:
    (out / 'GLEngine-PHONE-AFTER-CLEAN-TRACE').write_bytes((out / NAME).read_bytes())
else:
    build('hd2gltest', [T / 'hd2gltest.c'], 'org.htcleo.hd2gltest', True)
