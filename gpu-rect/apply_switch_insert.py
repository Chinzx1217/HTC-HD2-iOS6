"""IOS6LeoGLSwitch.cpp, after apply_switch_env.py: our engine comes in through DYLD_INSERT_LIBRARIES, because dlopen of
GLEngine.bundle always gives Apple's copy from the dyld shared cache.
usage: apply_switch_insert.py            check only
       apply_switch_insert.py write      gpu-gl\\kernel and the kernel tree; refuses while out\\BUILD.lock is there
       apply_switch_insert.py write my-lock"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = [os.path.join(W, 'gpu-gl', 'kernel', 'IOS6LeoGLSwitch.cpp'),
         os.path.join(W, 'xnu-hd2', 'xnu', 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform', 'IOS6LeoGLSwitch.cpp')]
EDITS = [
    (''' * GLEngine offers nothing without HD2_GL in the environment, so QuartzCore uses Apple's software renderer. (backboardd's plist has
 * CA_ENABLE_OGL=0, but launchd does not hand it over: read from the memory of a running system, 24 Dec 2026.)
 * When the switch is on, the next start of /usr/libexec/backboardd gets HD2_GL=gpu and CA_ENABLE_OGL=1 (kern_exec.c asks
''', ''' * At every start QuartzCore asks for GL, but Apple's GLEngine finds no GPU it knows, so Apple's software renderer is used.
 * (backboardd's plist has CA_ENABLE_OGL=0, but launchd does not hand it over; without the variable GL is allowed.)
 * When the switch is on, the next start of /usr/libexec/backboardd gets HD2_GL=gpu and our engine as an inserted library, because
 * GLEngine.bundle itself always comes out of the dyld shared cache: read from a running system, 24 Dec 2026 (kern_exec.c asks
'''),
    ('#define ENGINE "/System/Library/Frameworks/OpenGLES.framework/GLEngine.bundle/GLEngine"\n', '#define ENGINE "/usr/lib/leo-gl"\n'),
    ('"CA_ENABLE_OGL=1");       /* no gaps', '"DYLD_INSERT_LIBRARIES=" ENGINE);       /* no gaps'),
    ('"gpu ios: GLEngine is not on the card; nothing changed\\n"', '"gpu ios: " ENGINE " is not on the card; nothing changed\\n"'),
]
assert len('DYLD_INSERT_LIBRARIES=/usr/lib/leo-gl') < 40
done = []
for p in FILES:
    raw = open(p, encoding='utf-8', newline='').read()
    t = raw.replace('\r\n', '\n')
    if EDITS[1][1] in t:
        print('there already:', p)
        continue
    for a, b in EDITS:
        if t.count(a) != 1:
            sys.exit('%s: %d times: %r' % (p, t.count(a), a[:60]))
        t = t.replace(a, b)
    done.append((p, t.replace('\n', '\r\n') if '\r\n' in raw else t))
print('%d files to change, all places found' % len(done))
if sys.argv[1:2] == ['write']:
    if os.path.exists(os.path.join(W, 'out', 'BUILD.lock')) and sys.argv[2:] != ['my-lock']:
        sys.exit('BUILD.lock is there: nothing written')
    for p, t in done:
        open(p, 'w', encoding='utf-8', newline='').write(t)
    print('written')
