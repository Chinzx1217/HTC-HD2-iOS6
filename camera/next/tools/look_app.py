"""look_app.py   reads (only) Apple's Camera.app and the camera pictures of PhotoLibrary out of the test card's root file system -> next\\out\\apple. Stays on this PC."""
import ctypes
import os
import plistlib
import sys

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
NEXT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(NEXT))
sys.path[:0] = [W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music']
import fatfile  # noqa: E402
import hfs_add  # noqa: E402

v = hfs_add.Changes(fatfile.FatFile(W + r'\qemu\sd\virtual-sd.img', 'ios6/ROOTFS.HFS')).v
out = NEXT + r'\out\apple'
os.makedirs(out, exist_ok=True)
print([n for n in dir(v) if not n.startswith('__')])
for p in sys.argv[1:]:
    if p.endswith('/'):
        import inspect
        print(inspect.getsource(v.listdir)[:900])
        x = v.lookup(p[:-1])
        print(str(x)[:300])
        try:
            print(p, sorted(n if isinstance(n, str) else str(n)[:60] for n in v.listdir(p[:-1])))
        except Exception as bad:
            print(repr(bad))
            print(sorted(str(n)[:60] for n in v.listdir(x[1] if isinstance(x, tuple) else x)))
        continue
    d =v.read_file(p)
    with open(out + '\\' + p.rsplit('/', 1)[1], 'wb') as f:
        f.write(d)
    print(p, len(d))
    if p.endswith('.plist'):
        print(plistlib.loads(d))
