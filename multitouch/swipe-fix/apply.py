"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   boot argument leo_touch_slow=1: a slow drag is not
made longer by the tap filter. Without the argument the touch code behaves as before. Check only by default.
Refuses while out\\BUILD.lock exists, unless `my-lock` says the lock is yours."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
TAP, HID = 'leo_touch_tap.h', 'IOS7LeoHIDTouch.cpp'
EDITS = [  # file, old text, new text
    (TAP, 'static inline uint32_t leo_tap_sqrt(uint32_t v)\n',
     '''/* leo_touch_slow=1: a drag that starts late (after LEO_TAP_SLOW_NS) goes on from the
 * finger's real place. Otherwise its first points become an offset and the finger has
 * to travel most of them a second time before UIKit sees its 10 points. */
static uint32_t leoTapSlowDirect;
static inline uint32_t leo_tap_sqrt(uint32_t v)
'''),
    (TAP, '  if(d<=limit)keep=d;', '  if(d<=limit)keep=leoTapSlowDirect?0:d;'),
    (HID, 'tapLimit=(int)leo_tap_limit(v);}\n',
     'tapLimit=(int)leo_tap_limit(v);\n'
     '  v=0;(void)PE_parse_boot_argn("leo_touch_slow",&v,sizeof(v));leoTapSlowDirect=v==1U;}\n'),
]


def build(undo=False):
    texts = {}
    for name in (TAP, HID):
        with open(A + name, 'rb') as f:
            texts[name] = f.read()
    for name, old, new in EDITS:
        t = texts[name]
        end = b'\r\n' if b'\r\n' in t[:3000] else b'\n'
        a, b = (s.encode().replace(b'\n', end) for s in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            sys.exit('NOTHING WRITTEN: no single match in %s: %r' % (name, a[:60]))
        texts[name] = t.replace(a, b)
    return texts


if __name__ == '__main__':
    args = sys.argv[1:] or ['check']
    if args[0] not in ('check', 'write', 'undo', 'out') or (args[0] == 'out' and len(args) != 2):
        sys.exit(__doc__)
    files = build(args[0] == 'undo')
    where = A
    if args[0] == 'out':
        where = args[1] + '\\'
        os.makedirs(where, exist_ok=True)
    elif args[0] in ('write', 'undo') and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if args[0] != 'check':
        for n, t in files.items():
            with open(where + n, 'wb') as f:
                f.write(t)
    print(args[0], 'OK: %d files, %d places' % (len(files), len(EDITS)))
