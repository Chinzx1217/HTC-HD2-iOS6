"""build.py [import] [extras] [apple] [door]   Idle, one core. Results in music\\ios6\\bin:
import  src\\import.m -> leo-music (/usr/sbin)
extras  src\\extras.m + lyrics\\lrc.c -> leo-music.dylib (/usr/lib)
apple   Apple's own Music program of RUN55 (5DEF4074) + one load command for the library -> Music~iphone; its entitlements stay
watch   extras with log lines about what Music sees -> leo-music-watch.dylib, test card only
smooth, smoothwatch   the same two under names of their own, as long as 496C852C / 23DB1553 are being tested
proof   first\\extras-496C852C.m -> must be 496C852C again
quiet   the importer that waits while a song plays, and first\\extras.m (= 496C852C + saying whether one plays) -> leo-music-quiet, leo-music-quiet.dylib,
        leo-music-quiet-watch.dylib
door    src\\testdoor.m -> leo-testdoor, for the emulator's test card only (tools\\card_testdoor.py)"""
import ctypes
import hashlib
import os
import struct
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(D))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\music']
import build_music as bm  # noqa: E402
from pathlib import Path  # noqa: E402
wb = bm.wb
BIN = D + r'\bin'
OBJ = Path(D + r'\obj')
NAME = '/usr/lib/leo-music.dylib'
F = '/System/Library/Frameworks/%s.framework/%s'


def save(name, data):
    os.makedirs(BIN, exist_ok=True)
    with open(BIN + '\\' + name, 'wb') as f:
        f.write(data)
    print(name, len(data), hashlib.sha256(data).hexdigest())


def program(source, name, ident):
    bm.HERE = Path(D)
    os.makedirs(D + r'\out', exist_ok=True)
    bm.build(source, name, 65536, ident)
    with open(D + r'\out' + '\\' + name, 'rb') as f:
        save(name, f.read())


def importer():
    program('import.m', 'leo-music', 'org.htcleo.music-import')


def door():
    program('testdoor.m', 'leo-testdoor', 'org.htcleo.testdoor')


def extras(name='leo-music.dylib', more=(), source=D + r'\src\extras.m'):
    (OBJ / 'stubs').mkdir(parents=True, exist_ok=True)
    log, objs = [], []
    wb.LIBS[8:] = [F % (n, n) for n in ('MediaPlayer', 'AVFoundation')]
    for src, own in ((source, ['-fno-objc-arc', '-fobjc-exceptions', '-fblocks']), (W + r'\lyrics\lrc.c', ['-std=c99'])):
        objs.append(OBJ / (os.path.basename(src) + '.o'))
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIC', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
                '-isysroot', wb.SDK_HEADERS, '-I', W + r'\lyrics', '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness',
                '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', '-Wno-expansion-to-defined', *own, *more, '-c', src, '-o', objs[-1]], log)
    exports, selectors = wb.load_index()
    wanted = wb.undefined(objs, log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per = {wb.LIBS[0]: {'dyld_stub_binder'}}
    for s in wanted:
        per.setdefault(exports[s], set()).add(s)
    raw = OBJ / 'leo-music.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-headerpad', '0x80', '-install_name', NAME, '-current_version', '1.0.0',
            '-compatibility_version', '1.0.0', *[wb.make_stub(OBJ / 'stubs', lib, per[lib], log) for lib in wb.LIBS if lib in per], '-o', raw, *objs], log)
    data = bytes(wb.legacy.sign_helper(raw.read_bytes(), 'org.htcleo.music-extras'))
    wb.legacy.verify_legacy(data)
    p = wb.parse(data)
    for sym, n in p['imports']:
        assert p['dylibs'][n - 1] == exports[sym], (sym, n)
    print('selectors not in the phone cache:', sorted(p['selectors'] - selectors))
    save(name, data)


def apple():
    import hfs
    with open(os.path.join(os.path.dirname(W), r'RUN55\BOOT\ios6\ROOTFS.HFS'), 'rb'):
        pass
    b = bytearray(hfs.Volume(os.path.join(os.path.dirname(W), r'RUN55\BOOT\ios6\ROOTFS.HFS')).read_file('/Applications/Music~iphone.app/Music~iphone'))
    assert hashlib.sha256(b).hexdigest().startswith('5def4074'), hashlib.sha256(b).hexdigest()
    n, size = struct.unpack_from('<II', b, 16)
    text = NAME.encode() + b'\0'
    command = struct.pack('<6I', 0xC, 24 + (len(text) + 3 & ~3), 24, 2, 0x10000, 0x10000) + text
    command += bytes(struct.unpack_from('<I', command, 4)[0] - len(command))
    end = 28 + size
    first = min(o for name, _a, s, o in wb.parse(bytes(b))['sections'] if o)
    assert end + len(command) <= first and not any(b[end:end + len(command)]), (end, first)
    b[end:end + len(command)] = command
    struct.pack_into('<II', b, 16, n + 1, size + len(command))
    data = bytes(wb.legacy.rehash_existing(bytes(b)))
    assert wb.parse(data)['dylibs'][-1] == NAME
    changed = [k // 4096 for k in range(0, len(data), 4096) if data[k:k + 4096] != bytes(b)[k:k + 4096]]
    print('pages that differ after signing again:', changed, 'entitlements still there:', b'com.apple.itunesstored.private' in data)
    save('Music~iphone', data)


def quiet():
    program('import.m', 'leo-music-quiet', 'org.htcleo.music-import')
    extras('leo-music-quiet.dylib', (), D + r'\first\extras.m')
    extras('leo-music-quiet-watch.dylib', ['-DWATCH'], D + r'\first\extras.m')


for word, job in (('proof', lambda: extras('leo-music-proof.dylib', (), D + r'\first\extras-496C852C.m')), ('quiet', quiet), ('import', importer), ('extras', extras), ('apple', apple), ('door', door), ('watch', lambda: extras('leo-music-watch.dylib', ['-DWATCH'])),
                  ('smooth', lambda: extras('leo-music-smooth.dylib')), ('smoothwatch', lambda: extras('leo-music-smooth-watch.dylib', ['-DWATCH']))):
    if word in sys.argv[1:]:
        job()
