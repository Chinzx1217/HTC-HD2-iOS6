"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   picture buffers of the GL driver on a phone with little free memory. No word: check only.
The driver refused a new buffer if fewer than 2048 pages (8 MB) stayed free. iOS keeps about 1400 free on the phone (target 563), so each
picture would be refused and each list drawn by the CPU. Now 256 pages; below that it wakes the pageout thread and waits up to 50 ms.
Refused ones are counted: "gpu opt". Only used after "gpu ios on" (or by hd2gltest)."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DRV = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoGLDriver.cpp'
ORIGINAL = W + r'\gpu-gl\kernel\IOS6LeoGLDriver.cpp'
EDITS = [
    ('KEEP_FREE_PAGES=2048,', 'KEEP_FREE_PAGES=256,'),
    ('extern "C" unsigned int vm_page_free_count;\n',
     'extern "C" unsigned int vm_page_free_count,vm_page_free_wanted;\nextern "C" kern_return_t thread_wakeup_prim(event_t event,boolean_t one_thread,wait_result_t result);\n'
     'static uint32_t glNoBuffer;                                                      /* buffers refused since the start */\n'),
    ('  r=kIOReturnNoMemory;\n  if(!b||', '''  r=kIOReturnNoMemory;
  for(i=0;b&&bytes<=HD2GL_MAX_BUFFER_BYTES-glBufferBytes&&i<5U&&vm_page_free_count<(bytes>>12)+KEEP_FREE_PAGES;i++){(void)thread_wakeup_prim((event_t)&vm_page_free_wanted,FALSE,THREAD_AWAKENED);IOSleep(10);}
  glNoBuffer++;                                                                 /* taken back below */
  if(!b||'''),
    ('  b->id=glNextBuffer;b->bytes=bytes;glBufferBytes+=bytes;\n', '  b->id=glNextBuffer;b->bytes=bytes;glBufferBytes+=bytes;glNoBuffer--;\n'),
    ('"read-only images %u; gpu opt %u:', '"picture buffers %u KB, refused %u; read-only images %u; gpu opt %u:'),
    ('  (unsigned)ios7lab_surface_read_only_count(),', '  (unsigned)(glBufferBytes>>10),(unsigned)glNoBuffer,(unsigned)ios7lab_surface_read_only_count(),'),
]


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    text = {}
    for f in (DRV, ORIGINAL):
        with open(f, encoding='utf-8', newline='') as i:
            t = i.read()
        for a, b in EDITS:
            if mode == 'undo':
                a, b = b, a
            for end in ('\r\n', '\n'):
                if t.count(a.replace('\n', end)):
                    break
            a, b = a.replace('\n', end), b.replace('\n', end)
            if t.count(a) != 1:
                sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (t.count(a), f, a[:80]))
            t = t.replace(a, b)
        text[f] = t
    print('2 files, all places found')
    if mode == 'check':
        return
    if mode == 'out':
        text = {os.path.join(sys.argv[2], 'IOS6LeoGLDriver.cpp'): text[DRV]}
    elif os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f in text:
        with open(f, 'w', encoding='utf-8', newline='') as o:
            o.write(text[f])
    print({'write': 'WRITTEN', 'undo': 'UNDONE', 'out': 'copy written'}[mode])


main()
