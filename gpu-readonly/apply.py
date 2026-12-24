"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   images in read-only memory for the GPU desktop. Without a word: check only.
QuartzCore wraps an IOSurface around its images. Many (icons, wallpaper) lie in memory that may only be read; asking for it to be written
fails, QuartzCore copies the picture itself and tries again with each frame. For the backboardd that draws with GL such memory is now taken
for reading only: read-only maps for kernel and task, and the GL driver refuses to draw into it (rule 22 of hd2gl_check).
Everybody else, and backboardd with Apple's renderer: exactly as before. After gpu-surfaces, gpu-speed and (if used) gpu-rows."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
DIS, DRV, HDR = A + 'IOS7LeoDisplay.cpp', A + 'IOS6LeoGLDriver.cpp', A + 'hd2gl_driver.h'
K = W + r'\gpu-gl\kernel' + '\\'
ORIGINAL = {DRV: K + 'IOS6LeoGLDriver.cpp', HDR: K + 'hd2gl_driver.h'}
EDITS = [
    (DIS, '    bool preparedUserBuffer;\n    IOMemoryDescriptor *pixels;\n', '    bool preparedUserBuffer;\n    bool readOnly;                         /* the client itself may only read it: no writable map, no GPU target */\n    IOMemoryDescriptor *pixels;\n'),
    (DIS, '        if (userBuffer && !preparedUserBuffer) {\n            if (pixels) pixels->release();\n',
     '''        bool readOnly = false;
        if (gl && userBuffer && !preparedUserBuffer) {
            if (pixels) pixels->release();
            pixels = IOMemoryDescriptor::withAddressRange((mach_vm_address_t)geometry->memoryAddressLow, geometry->allocationSize,
                kIODirectionOut, ownerTask);
            readOnly = preparedUserBuffer = pixels && pixels->prepare(kIODirectionOut) == kIOReturnSuccess;
        }
        if (userBuffer && !preparedUserBuffer) {
            if (pixels) pixels->release();
'''),
    (DIS, '        IOMemoryMap *kernelPixels = pixels ? pixels->map(kIOMapCopybackCache) : 0;\n',
     '        IOMemoryMap *kernelPixels = pixels ? pixels->map(readOnly ? kIOMapReadOnly : kIOMapCopybackCache) : 0;\n'),
    (DIS, '        offscreenSurfaces[i].preparedUserBuffer = preparedUserBuffer;\n',
     '        offscreenSurfaces[i].preparedUserBuffer = preparedUserBuffer;\n        offscreenSurfaces[i].readOnly = readOnly;\n        if (readOnly) ++surfaceReadOnly;\n'),
    (DIS, 'static uint32_t surfaceWaits,surfaceRefusals,surfaceLongestMs;\n',
     'static uint32_t surfaceWaits,surfaceRefusals,surfaceLongestMs;\nstatic uint32_t surfaceReadOnly;                 /* images taken for reading only, since the start */\n'),
    (DIS, '    IOMemoryMap *kernelControl = 0;\n    IOS7LabSimpleSurfaceRequest geometry;\n',
     '    IOMemoryMap *kernelControl = 0;\n    bool readOnly = false;\n    IOS7LabSimpleSurfaceRequest geometry;\n'),
    (DIS, '        geometry.width = offscreenSurfaces[i].width;\n', '        readOnly = offscreenSurfaces[i].readOnly;\n        geometry.width = offscreenSurfaces[i].width;\n'),
    (DIS, '        mapping->pixels = pixels->createMappingInTask(ownerTask, 0, kIOMapAnywhere | kIOMapCopybackCache);\n',
     '        mapping->pixels = pixels->createMappingInTask(ownerTask, 0, kIOMapAnywhere | (readOnly ? kIOMapReadOnly : kIOMapCopybackCache));\n'),
    (DIS, 'extern "C" void ios7lab_surface_drop(uint32_t id)',
     '''extern "C" int ios7lab_surface_read_only(uint32_t id)
{
    int r=0;
    IOLockLock(primaryLock);
    for(unsigned i=0;i<IOS7LAB_MAX_OFFSCREEN;i++)if(offscreenSurfaces[i].id==id){r=offscreenSurfaces[i].readOnly;break;}
    IOLockUnlock(primaryLock);
    return r;
}
extern "C" uint32_t ios7lab_surface_read_only_count(void){return surfaceReadOnly;}
extern "C" void ios7lab_surface_drop(uint32_t id)'''),
    (HDR, 'void ios7lab_surface_drop(uint32_t id);\n',
     'void ios7lab_surface_drop(uint32_t id);\nint ios7lab_surface_read_only(uint32_t id);                    /* its owner may only read it: so may the GPU */\nuint32_t ios7lab_surface_read_only_count(void);\n'),
    (DRV, ' for(i=0;i<glHeldCount;i++)if(glHeld[i].kind==kind&&glHeld[i].id==id)return glHeld[i].bytes;\n',
     ' for(i=0;i<glHeldCount;i++)if(glHeld[i].kind==kind&&glHeld[i].id==id){if(glHeld[i].readOnly)*access=HD2GL_READ;return glHeld[i].bytes;}\n'),
    (DRV, ' h->kind=kind;h->id=id;glHeldCount++;\n',
     ' h->readOnly=kind==HD2GL_IOSURFACE&&ios7lab_surface_read_only(id);if(h->readOnly)*access=HD2GL_READ;\n h->kind=kind;h->id=id;glHeldCount++;\n'),
    (DRV, 'bool written;IOMemoryDescriptor *m;};  /* from, end', 'bool written,readOnly;IOMemoryDescriptor *m;};  /* from, end'),
    (DRV, 'gpu opt %u: until now %u lists', 'read-only images %u; gpu opt %u: until now %u lists'),
    (DRV, '  (unsigned)hd2gl_try,(unsigned)c.lists,', '  (unsigned)ios7lab_surface_read_only_count(),(unsigned)hd2gl_try,(unsigned)c.lists,'),
]


def load(p):
    with open(p, encoding='utf-8', newline='') as i:
        return i.read()


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    text = {}
    for f, a, b in EDITS + [(ORIGINAL[f], a, b) for f, a, b in EDITS if f in ORIGINAL]:
        if f not in text:
            text[f] = load(f)
        if mode == 'undo':
            a, b = b, a
        for end in ('\r\n', '\n'):
            if text[f].count(a.replace('\n', end)):
                break
        a, b = a.replace('\n', end), b.replace('\n', end)
        if text[f].count(a) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(a), f, a[:80]))
        text[f] = text[f].replace(a, b)
    print('%d files, all places found' % len(text))
    if mode == 'check':
        return
    if mode == 'out':
        for f in text:
            if not f.startswith(K):
                with open(os.path.join(sys.argv[2], os.path.basename(f)), 'w', encoding='utf-8', newline='') as o:
                    o.write(text[f])
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f in text:
        with open(f, 'w', encoding='utf-8', newline='') as o:
            o.write(text[f])
    print('WRITTEN' if mode == 'write' else 'UNDONE')


main()
