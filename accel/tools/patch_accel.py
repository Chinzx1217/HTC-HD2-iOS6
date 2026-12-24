"""patch_accel.py [--apply | --undo | --out DIR]   serial command `accel` and its reading mode.
Without an option: check only. IOS6LeoAccel.h is replaced only if the tree still has the version this was made from.
Hold out\\BUILD.lock for --apply / --undo. Independent of torch\\tools\\patch_torch.py (either order)."""
import hashlib
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TREE = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoAccel.h'
NEW, OLD = W + r'\accel\src\IOS6LeoAccel.h', W + r'\accel\src\IOS6LeoAccel.h.before'
SERIAL = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
A = 'void ios6leo_vib_command(int ms,char *out,unsigned cap);\n'
H = '  usb_printf(" wifi            Wi-Fi state, network, RSSI\\n'
D = ' }else if(word(line,"vib",&rest)){\n'
EDITS = [
    (A, A + 'void ios6leo_accel_command(bool read,char *out,unsigned cap);\n'),
    (H, '  usb_printf(" accel [read]    accelerometer x/y/z; read = sample for 30 s\\n");\n' + H),
    (D, ''' }else if(word(line,"accel",&rest)){
  while(*rest==' ')rest++;
  char text[420];ios6leo_accel_command(*rest=='r',text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
''' + D)]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


undo, apply = '--undo' in sys.argv, '--apply' in sys.argv
old, new, tree = read(OLD), read(NEW), read(TREE)
bad = 0
if tree != (new if undo else old):
    print('IOS6LeoAccel.h in the tree is not the expected one', hashlib.sha256(tree).hexdigest()[:12])
    bad = 1
text = read(SERIAL)
crlf = b'\r\n' in text
for a, b in EDITS:
    a, b = (b, a) if undo else (a, b)
    a, b = a.encode(), b.encode()
    if crlf:
        a, b = a.replace(b'\n', b'\r\n'), b.replace(b'\n', b'\r\n')
    if text.count(a) != 1 or (not undo and text.count(b)):
        print('no single match:', a[:60])
        bad = 1
    text = text.replace(a, b)
if bad:
    sys.exit('NOTHING WRITTEN')
print('all anchors match')
if '--out' in sys.argv:
    d = sys.argv[sys.argv.index('--out') + 1]
    os.makedirs(d, exist_ok=True)
    for name, data in (('IOS6LeoAccel.h', new), ('IOS6LeoUSBSerial.cpp', text)):
        open(os.path.join(d, name), 'wb').write(data)
if apply or undo:
    open(TREE, 'wb').write(old if undo else new)
    open(SERIAL, 'wb').write(text)
    print('UNDONE' if undo else 'APPLIED')
