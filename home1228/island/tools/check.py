r"""check.py: the types of the methods against the phone's SpringBoard and UIKit, and both files compiled on their own (no library). Objects go to the folder given, which is emptied of them again."""
import ctypes, re, subprocess, sys
from pathlib import Path
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
O = Path(__file__).resolve().parents[1]; H = O.parent; W = H.parent
sys.path[:0] = [str(W / 'wifi-panel/tools'), str(W / 'search-smooth/tools')]
import dyldcache, machotypes
own = machotypes.springboard((W / 'search-smooth/ref/SpringBoard.bin').read_bytes())
cache = dyldcache.Cache(str(W.parent / 'RUN55/BOOT/ios6/ROOTFS.HFS'))
fw = [cache.classes(cache.find(n)[1]) for n in ('/UIKit', '/QuartzCore')]
def types(kind, cls, sel):
    if cls.startswith('SB') or cls == 'SpringBoard': return own.get((kind, cls, sel))
    for c in fw:
        n = cls
        while n in c:
            i = cache.class_info(c[n])
            for m in i['class_methods' if kind == '+' else 'instance_methods']:
                if m[0] == sel: return m[1]
            n = i['superclass']
L = Path(r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin')
out = Path(sys.argv[1]); bad = 0
for src in [O / 'src/island.c', O / 'src/islandapp.c', H / 'lib6/src/barspeed.c']:
    rows = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", src.read_text(encoding='utf-8'))
    for k, c, s, t in rows:
        if types(k, c, s) != t: bad = 1; print('TYPE', k, c, s, t, types(k, c, s))
    o = out / (src.stem + '.o')
    r = subprocess.run([str(x) for x in [L / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra', '-Werror', '-I', H / 'lib6/src', '-I', O / 'src',
        '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-Wno-availability', '-std=c99', '-DOBJC_OLD_DISPATCH_PROTOTYPES=1', '-isysroot', r'E:\Tools\ios-sdk\iPhoneOS9.3.sdk', '-c', src, '-o', o]], capture_output=True, text=True, creationflags=0x40)
    print(src.name, len(rows), 'methods', 'ok' if not r.returncode else 'FAILED'); print(r.stderr[:6000]); bad |= r.returncode
    if o.exists():
        n = subprocess.run([str(L / 'llvm-nm.exe'), '-u', str(o)], capture_output=True, text=True).stdout.split()
        print(' '.join(x for x in n if x != 'U')); print(subprocess.run([str(L / 'llvm-size.exe'), str(o)], capture_output=True, text=True).stdout); o.unlink()
sys.exit(1 if bad else 0)
