"""apply_daemon.py SRC-DIR [write | undo]   leo-wifi-dhcp also starts /usr/sbin/leo-xtra (satellite orbit data). For a copy of a daemon source
folder: G (b13\\g\\daemon-src), F2 and with or without cell\\ios\\bar\\apply.py. Only one line in helpers.c. No second word = only look.
Where the file is not on the card, or the kernel has no leo_gps=5, nothing happens: posix_spawn fails, or the program ends at once with 0."""
import os
import sys

OLD = '\t{ "/usr/sbin/leo-notify", 40, 0, 0 },\n'
NEW = OLD + '\t{ "/usr/sbin/leo-xtra", 50, 0, 0 },              /* orbit data for the GPS receiver, gps/xtra; ends at once without leo_gps=5 */\n'
args = sys.argv[1:]
if not args or args[1:] not in ([], ['write'], ['undo']):
    sys.exit(__doc__)
path = os.path.join(os.path.abspath(args[0]), 'helpers.c')
with open(path, 'rb') as f:
    t = f.read()
eol = '\r\n' if b'\r\n' in t else '\n'
a, b = (x.replace('\n', eol).encode() for x in ((NEW, OLD) if args[1:] == ['undo'] else (OLD, NEW)))
if t.count(a) != 1 or (args[1:] != ['undo'] and b'leo-xtra' in t):
    sys.exit('NOTHING WRITTEN: the place is not there once, or the line is there already')
print('place found')
if args[1:]:
    with open(path, 'wb') as f:
        f.write(t.replace(a, b))
    print('UNDONE' if args[1:] == ['undo'] else 'WRITTEN')
