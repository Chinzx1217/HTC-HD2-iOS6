"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   room for the surfaces that QuartzCore makes when it draws with GL.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Only IOS7LeoDisplay.cpp. Places are found by their text.

With GL QuartzCore makes a surface around the memory of each image. Seen in the emulator on 24 Dec 2026: 64 entries in use, 24 MB charged,
and each further surface waited 1.5 s and was refused, so the screen all but stopped.
  - an image's memory is there already: only its control page is charged; all such images together have a limit of their own (24 MB)
  - no waiting for them: refused at once, QuartzCore then uploads a copy
  - 192 entries of its own, behind the 64 that all others keep
All of it only for the backboardd that "gpu ios on" has started (ios6leo_gl_owns). For everybody else, and with the GPU desktop off,
charging, waiting and the first 64 entries are as before."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
F = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS7LeoDisplay.cpp'
EDITS = [
    ('enum { IOS7LAB_MAX_OFFSCREEN = 64 };\n', 'enum { IOS7LAB_MAX_OFFSCREEN = 256 };\n'),
    ('allocationSize, pixelFormat, scanoutPhysical,chargedBytes;\n', 'allocationSize, pixelFormat, scanoutPhysical,chargedBytes,wrappedBytes;\n'),
    ('static uint32_t offscreenHeapBytes;\n',
     'static uint32_t offscreenHeapBytes;\n'
     'static uint32_t offscreenWrappedBytes; /* images of clients: wired, but no new memory */\n'
     'enum { LEO_WRAPPED_LIMIT = 24U*1024U*1024U, LEO_SURFACE_SLOTS = 64 }; /* SLOTS: for everybody; the rest of the table only for the GL backboardd */\n'
     'extern "C" int ios6leo_gl_owns(int pid);  /* IOS6LeoGLSwitch.cpp: the backboardd that draws with GL */\n'
     'extern "C" int proc_selfpid(void);\n'),
    ('retired=*v;offscreenHeapBytes-=v->chargedBytes;', 'retired=*v;offscreenHeapBytes-=v->chargedBytes;offscreenWrappedBytes-=v->wrappedBytes;'),
    ('retired=*leased;offscreenHeapBytes-=leased->chargedBytes;', 'retired=*leased;offscreenHeapBytes-=leased->chargedBytes;offscreenWrappedBytes-=leased->wrappedBytes;'),
    ('if (!surface->scanoutPhysical) offscreenHeapBytes -= surface->chargedBytes;\n',
     'if (!surface->scanoutPhysical) { offscreenHeapBytes -= surface->chargedBytes; offscreenWrappedBytes -= surface->wrappedBytes; }\n'),
    ('    uint32_t charge=(uint32_t)((covered+4095U)&~4095ULL)+4096U;\n',
     '    uint32_t charge=(uint32_t)((covered+4095U)&~4095ULL)+4096U,wrapped=0;\n'
     '    bool gl=ios6leo_gl_owns(proc_selfpid())!=0;\n'
     '    if(gl && userBuffer){wrapped=charge-4096U;charge=4096U;}\n'),
    ('    why=leo_surface_shortage(charge,geometry->allocationSize,attempt>=LEO_SURFACE_TRIES);\n',
     '    why=leo_surface_shortage(charge,geometry->allocationSize,wrapped || attempt>=LEO_SURFACE_TRIES);\n'
     '    if(!why && wrapped && (wrapped>LEO_WRAPPED_LIMIT || offscreenWrappedBytes>LEO_WRAPPED_LIMIT-wrapped))why=LEO_SURFACE_BUDGET;\n'),
    ('    for (unsigned i = 0; why == LEO_SURFACE_TABLE && i < IOS7LAB_MAX_OFFSCREEN; ++i) {\n',
     '    for (unsigned i = gl ? LEO_SURFACE_SLOTS : 0; why == LEO_SURFACE_TABLE && i < (gl ? (unsigned)IOS7LAB_MAX_OFFSCREEN : (unsigned)LEO_SURFACE_SLOTS); ++i) {\n'),
    ('        offscreenSurfaces[i].chargedBytes = charge;\n', '        offscreenSurfaces[i].chargedBytes = charge;\n        offscreenSurfaces[i].wrappedBytes = wrapped;\n'),
    ('        offscreenHeapBytes += charge;\n', '        offscreenHeapBytes += charge;\n        offscreenWrappedBytes += wrapped;\n'),
    ('    if(!why || attempt>=LEO_SURFACE_TRIES || (userBuffer && why==LEO_SURFACE_ALLOC)){\n',
     '    if(!why || attempt>=LEO_SURFACE_TRIES || wrapped || (userBuffer && why==LEO_SURFACE_ALLOC)){\n'),
]


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    with open(F, encoding='utf-8', newline='') as f:
        text = f.read()
    end = '\r\n' if '\r\n' in text else '\n'
    edits = [(a.replace('\n', end), b.replace('\n', end)) for a, b in EDITS]
    there = [text.count(b) == 1 for a, b in edits]
    if any(there) and not all(there):
        sys.exit('NOTHING WRITTEN: half of it is there already')
    if mode == 'undo' and not all(there):
        sys.exit('NOTHING WRITTEN: not applied')
    if mode != 'undo' and all(there):
        print('applied already')
        return
    for a, b in edits:
        if mode == 'undo':
            a, b = b, a
        if text.count(a) != 1:
            sys.exit('NOTHING WRITTEN: %d times: %r' % (text.count(a), a[:70]))
        text = text.replace(a, b)
    print('%d places found' % len(edits))
    if mode == 'check':
        return
    if mode == 'out':
        os.makedirs(sys.argv[2], exist_ok=True)
        target = os.path.join(sys.argv[2], os.path.basename(F))
    else:
        target = F
        if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    with open(target, 'w', encoding='utf-8', newline='') as o:
        o.write(text)
    print('WRITTEN' if mode != 'undo' else 'UNDONE')


main()
