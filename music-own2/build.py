r"""build.py   src\music-own.m, lyrics.m (own copy with the large words) + lyrics3\lrc.c -> music-own2\out\Music~own. One core, Idle. ONLY when the compile place is free.
build.py --syntax   only the compiler's look at the two .m files, nothing is written; seconds.
Everything it makes stays in music-own2\out: version 1 and the player of the phone are only read. music\build_music.py does the work."""
import ctypes
import hashlib
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parent
kernel = ctypes.windll.kernel32
kernel.GetCurrentProcess.restype = ctypes.c_void_p
kernel.SetProcessAffinityMask(ctypes.c_void_p(kernel.GetCurrentProcess()), ctypes.c_size_t(8))
path = W / 'music/build_music.py'
LYRICS = W / 'lyrics3'                    # parser and sizes, C89AA3DF as in lib10
b = path.read_text(encoding='utf-8')
OLDER, MEASURE = '--measure-old' in sys.argv, '--measure' in sys.argv or '--measure-old' in sys.argv
MAIN, WORDS = ('music-own-e179.m', 'lyrics-e179.m') if OLDER else ('music-own.m', 'lyrics.m')       # e179: the player of 29 December, 02:33, only for comparing
more = [str(H / 'src' / WORDS), str(LYRICS / 'lrc.c')]
OUT = 'out-measure-old' if OLDER else 'out-measure' if MEASURE else 'out-fix8' if '--fix8' in sys.argv else 'out-fix7' if '--fix7' in sys.argv else 'out-fix6' if '--fix6' in sys.argv else 'out-fix5' if '--fix5' in sys.argv else 'out-fix4' if '--fix4' in sys.argv else 'out-fix3' if '--fix3' in sys.argv else 'out-fix2' if '--fix2' in sys.argv else 'out-fix' if '--fix' in sys.argv else 'out'     # --fix: beside out, whose files stay as they are
for old, new in (
        ("out = HERE / 'out'", "out = HERE / %r" % OUT),
        ("HERE = Path(__file__).resolve().parent\n", "HERE = Path(%r)\nMORE = [Path(x) for x in %r]\nLYRICS_DIR = %r\n" % (str(H), more, str(LYRICS))),
        ("str(HERE.parent / 'wifi-panel' / 'tools')", repr(str(W / 'wifi-panel/tools'))),
        ("    exports, cache_selectors = wb.load_index()\n", """    objs = [obj]
    for src in MORE:
        o = out / (src.stem + '.o')
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
                '-isysroot', wb.SDK_HEADERS, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness', '-Wno-availability',
                '-Wno-incompatible-sysroot', '-Wno-unguarded-availability', *(['-fno-objc-arc', '-fobjc-exceptions'@MEASURE@] if src.suffix == '.m' else ['-std=gnu11', '-D_FORTIFY_SOURCE=0']),
                '-ffile-prefix-map=%s=.' % src.parent, '-I', LYRICS_DIR, '-c', src, '-o', o], log)
        objs.append(o)
    exports, cache_selectors = wb.load_index()
""".replace('@MEASURE@', ", '-DMEASURE'" if MEASURE else '')),
        ("wb.undefined([obj], log)", "wb.undefined(objs, log)"),
        ("'-o', unsigned, obj] + libs", "'-o', unsigned] + objs + libs"),
        ("'-fobjc-exceptions', '-c',", "'-fobjc-exceptions', '-I', %r, %s'-c'," % (str(LYRICS), "'-DMEASURE', " if MEASURE else ''))):
    if b.count(old) != 1:
        raise SystemExit('build_music.py has changed: %r' % old[:80])
    b = b.replace(old, new)
if '--check' in sys.argv:
    compile(b, str(path), 'exec')
    sys.exit('source and build script are ready, nothing compiled')
if '--syntax' in sys.argv:
    import re, subprocess
    g = {'__name__': 'music-own', '__file__': str(path)}
    exec(compile(b, str(path), 'exec'), g)
    wb, bad = g['wb'], 0
    for f in (MAIN, WORDS):
        r = subprocess.run([str(x) for x in [wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fsyntax-only', '-Wall', '-Wextra', '-Wno-deprecated-declarations',
            '-Wno-unused-parameter', '-Wno-nullability-completeness', '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability',
            '-fno-objc-arc', '-fobjc-exceptions', '-isysroot', wb.SDK_HEADERS, '-I', LYRICS, *(['-DMEASURE'] if MEASURE else []), H / 'src' / f]], capture_output=True, text=True, creationflags=0x40)
        print(f, r.returncode); print(r.stderr[-7000:]); bad |= r.returncode
    sys.exit(bad)
g = {'__name__': 'music-own', '__file__': str(path)}
exec(compile(b, str(path), 'exec'), g)
g['build'](MAIN, 'Music~own', 300000, 'org.htcleo.music')
h = hashlib.sha256((H / OUT / 'Music~own').read_bytes()).hexdigest()
(H / OUT / 'SHA256').write_text(h)
print(h)
