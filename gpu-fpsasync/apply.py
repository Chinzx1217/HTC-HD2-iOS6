"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   the serial command "fps async 0|1" was never reached: the blank before "async" was not skipped.
No word: check only. One place in IOS6LeoUSBSerial.cpp."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
F = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoUSBSerial.cpp'
OLD = '  const char *mode;\n  if(word(rest,"async",&mode)){'
NEW = "  const char *mode;while(*rest==' ')rest++;\n  if(word(rest,\"async\",&mode)){"


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    with open(F, encoding='utf-8', newline='') as i:
        t = i.read()
    a, b = (NEW, OLD) if mode == 'undo' else (OLD, NEW)
    end = '\r\n' if t.count(a.replace('\n', '\r\n')) else '\n'
    a, b = a.replace('\n', end), b.replace('\n', end)
    if t.count(a) != 1:
        sys.exit('NOTHING WRITTEN: found %d times' % t.count(a))
    t = t.replace(a, b)
    print('1 file, the place found')
    if mode == 'check':
        return
    to = os.path.join(sys.argv[2], os.path.basename(F)) if mode == 'out' else F
    if mode != 'out' and os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    with open(to, 'w', encoding='utf-8', newline='') as o:
        o.write(t)
    print({'write': 'WRITTEN', 'undo': 'UNDONE', 'out': 'copy written'}[mode])


main()
