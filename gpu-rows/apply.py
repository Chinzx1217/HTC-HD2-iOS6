"""apply.py [write [my-lock] | undo [my-lock]]   iOS surfaces with rows the GPU can read as they are. Without a word: check only.
Boot argument leo_surface_row=128: rows of new surfaces are a multiple of 128 bytes (32 pixels) in place of 64, so the GL engine need not copy
them for every list. Without the argument, or with 64: exactly as before. Only IOS7LeoDisplay.cpp. Goes in after gpu-surfaces and gpu-speed."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
F = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS7LeoDisplay.cpp'
EDITS = [
    ('static uint32_t surfaceWaitRule=1U;',
     'static uint32_t surfaceRow=64U;                  /* leo_surface_row=128: rows as the GPU wants them */\nstatic uint32_t surfaceWaitRule=1U;'),
    ('    (void)PE_parse_boot_argn("leo_surface_wait",&surfaceWaitRule,sizeof(surfaceWaitRule));\n',
     '    (void)PE_parse_boot_argn("leo_surface_wait",&surfaceWaitRule,sizeof(surfaceWaitRule));\n'
     '    (void)PE_parse_boot_argn("leo_surface_row",&surfaceRow,sizeof(surfaceRow));\n'
     '    if(surfaceRow!=128U)surfaceRow=64U;else IOLog("Leo display: surface rows are a multiple of 128 bytes (leo_surface_row=128)\\n");\n'),
    ('        IOS7LabSurfaceCapabilities capabilities = ios7lab_surface_capabilities();\n',
     '        IOS7LabSurfaceCapabilities capabilities = ios7lab_surface_capabilities();\n        capabilities.rowAlignmentMask = surfaceRow - 1U;\n'),
    ('        (void)ios6_surface_number(d, "IOSurfaceAllocSize", &input->allocationSize);\n',
     '        (void)ios6_surface_number(d, "IOSurfaceAllocSize", &input->allocationSize);\n'
     '        if (surfaceRow == 128U && !input->bytesPerRow && !input->allocationSize && input->bytesPerElement == 4 && input->width <= 2048U)\n'
     '            input->bytesPerRow = (input->width * 4U + 127U) & ~127U;\n'),
]


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    with open(F, encoding='utf-8', newline='') as i:
        t = i.read()
    for a, b in EDITS:
        if mode == 'undo':
            a, b = b, a
        for end in ('\r\n', '\n'):
            if t.count(a.replace('\n', end)):
                break
        a, b = a.replace('\n', end), b.replace('\n', end)
        if t.count(a) != 1 or (mode != 'undo' and t.count(b)):
            sys.exit('NOTHING WRITTEN: %d times: %r' % (t.count(a), a[:80]))
        t = t.replace(a, b)
    print('4 places found')
    if mode == 'check':
        if len(sys.argv) > 2:
            with open(sys.argv[2], 'w', encoding='utf-8', newline='') as o:
                o.write(t)
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    with open(F, 'w', encoding='utf-8', newline='') as o:
        o.write(t)
    print('WRITTEN' if mode == 'write' else 'UNDONE')


main()
