"""look.py GROWDIR CARD...   only reads test cards: were the add-ons loaded, and what did HD2 Test save. The overlay lives in memory."""
import ctypes, sys, plistlib, hashlib, os
sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.environ['HD2_WORK']
growdir, cards = sys.argv[1], sys.argv[2:]
sys.argv = ['x', 'emulator']
sys.path[:0] = [growdir, W + r'\cydia\tweaks', W + r'\storage2', W + r'\compass\smooth', W + r'\home1228\assistive', W + r'\cydia\tools', W + r'\cell\calls\ios']
import emu_cydia as e, through
from grow import Grow
def look(card):
    print('#####', card)
    u, P = e.start(W + '\\cydia\\out\\emu\\' + card)
    v = Grow(through.Plain(P.open_view(e.RAW, True), True)).v
    def ls(p):
        try: return [r['name'] for r in v.listdir(p)]
        except Exception as x: return []
    def rd(p):
        try: return v.read_file(p)
        except Exception as x: return None
    for p in ('/usr/lib/leo-back.dylib','/usr/lib/leo-tweaks.dylib','/usr/lib/libsubstrate.dylib','/Library/Frameworks/CydiaSubstrate.framework/CydiaSubstrate','/usr/lib/leo-search.dylib'):
        b = rd(p); print(p, b and hashlib.sha256(b).hexdigest()[:8], b and len(b))
    A='/Library/MobileSubstrate/DynamicLibraries'
    print(A, ls(A))
    for n in ls(A):
        if n.endswith('.plist'): print(n, plistlib.loads(rd(A+'/'+n)))
        elif n.endswith('.dylib'): print(n, hashlib.sha256(rd(A+'/'+n)).hexdigest()[:8])
    p='/private/var/mobile/Library/Preferences'
    l=ls(p); print(len(l), [n for n in l if 'tweak' in n or 'hd2' in n.lower() or 'otes' in n])
    for n in l:
        if 'tweak' in n: print(n, rd(p+'/'+n)[:300])
    print('usr/lib', [n for n in ls('/usr/lib') if n.startswith('leo') or 'substrate' in n])
    q='/private/var/mobile/Applications'
    for a in ls(q):
        print(a, ls(q+'/'+a), ls(q+'/'+a+'/Documents'), ls(q+'/'+a+'/Library/Preferences'), rd(q+'/'+a+'/Documents/starts.txt'))
        for n in ls(q+'/'+a+'/Library/Preferences'):
            if n.endswith('.plist') and 'hd2' in n: print(n, plistlib.loads(rd(q+'/'+a+'/Library/Preferences/'+n)))
    for d in ('/private/var/log','/private/var/mobile/Library/Logs/CrashReporter'): print(d, ls(d))
for c in cards: look(c)
