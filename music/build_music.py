"""Build the HD2 Music player -> out/Music~iphone and leo-music-import -> out/atc (armv7, iOS 6)."""
import importlib.util
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

F = '/System/Library/Frameworks/%s.framework/%s'
wb.LIBS[8:] = [F % (n, n) for n in ('AVFoundation', 'AudioToolbox', 'MediaPlayer')] + [
    '/System/Library/PrivateFrameworks/MusicLibrary.framework/MusicLibrary']


def build(source, target, LIMIT, IDENT):
    """LIMIT = bytes allocated in the image to the file it takes the place of."""
    out = HERE / 'out'
    stubs = out / 'stubs'
    stubs.mkdir(parents=True, exist_ok=True)
    log, obj = [], out / 'music.o'
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
            '-isysroot', wb.SDK_HEADERS, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness',
            '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-fno-objc-arc', '-fobjc-exceptions', '-c', HERE / 'src' / source, '-o', obj], log)
    exports, cache_selectors = wb.load_index()
    wanted = wb.undefined([obj], log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).add('dyld_stub_binder')
    libs = [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
    unsigned = out / 'music.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-e', '_main', '-headerpad', '0x200',
            '-o', unsigned, obj] + libs, log)
    raw = bytearray(unsigned.read_bytes())           # the signer takes MH_DYLIB; put MH_EXECUTE back and redo page 0
    assert struct.unpack_from('<I', raw, 12)[0] == 2
    struct.pack_into('<I', raw, 12, 6)
    # Link-time versions of iOS 6.1. UIKit reads them: with 0 the app counts as older than
    # multitasking and is ended by the home key.
    linked = {'UIKit': 2380 << 16 | 17 << 8, 'Foundation': 993 << 16, 'CoreFoundation': 793 << 16, 'libSystem.B.dylib': 173 << 16 | 8 << 8}
    at = 28
    for _ in range(struct.unpack_from('<I', raw, 16)[0]):
        cmd, size = struct.unpack_from('<II', raw, at)
        if cmd == 0x25:
            struct.pack_into('<I', raw, at + 12, 0x60100)
        elif cmd == 0xc:
            name = bytes(raw[at + struct.unpack_from('<I', raw, at + 8)[0]:at + size]).rstrip(b'\0').decode().rsplit('/', 1)[1]
            if name in linked:
                struct.pack_into('<I', raw, at + 16, linked[name])
        at += size
    signed = bytearray(wb.legacy.sign_helper(bytes(raw), IDENT))
    struct.pack_into('<I', signed, 12, 2)
    data = wb.legacy.rehash_existing(bytes(signed))
    wb.legacy.verify_legacy(data)
    p = wb.parse(data)
    for sym, ordinal in p['imports']:
        assert p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
    own = {m[m.index(' ') + 1:-1] for m, _t, _v in p['methods']}
    print('selectors not in the phone cache:', sorted(p['selectors'] - cache_selectors - own))
    assert len(data) <= LIMIT, len(data)
    (out / target).write_bytes(data)
    print(len(data), 'bytes', wb.summary(data)['load_commands'])


build('music.m', 'Music~iphone', 106496, 'org.htcleo.music')
build('import.m', 'atc', 450560, 'com.apple.atc')
