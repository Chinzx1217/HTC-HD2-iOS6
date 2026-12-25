"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   The screen never goes to microP step 0 while iOS wants it lit. No argument = look.

With automatic brightness and the slider far left a dark room asks for level 1..3 of 1024, which was step 0 (0x00): never seen on the
phone, so nobody knows whether it can be read there. The lowest lit step is now 1 (0x10), as level 4..28 always had. Level 0 stays off."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FILE = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoBacklightProtocol.h'
OLD = b'{4,29,80,155,256,383,535,712,914};'
NEW = b'{1,29,80,155,256,383,535,712,914}; /* k=1 from 1: step 0 may be unreadable */'

args = sys.argv[1:]
if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
    sys.exit(__doc__)
with open(FILE, 'rb') as f:
    text = f.read()
a, b = (NEW, OLD) if args[:1] == ['undo'] else (OLD, NEW)
if text.count(a) != 1:
    sys.exit('NOTHING WRITTEN: place not found once')
text = text.replace(a, b)
print('place found, 1 file would change')
if args[:1] == ['out']:
    os.makedirs(args[1], exist_ok=True)
    with open(os.path.join(args[1], os.path.basename(FILE)), 'wb') as f:
        f.write(text)
elif args:
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    with open(FILE, 'wb') as f:
        f.write(text)
    print('UNDONE' if args[0] == 'undo' else 'WRITTEN')
