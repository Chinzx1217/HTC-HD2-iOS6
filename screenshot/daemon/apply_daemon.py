"""apply_daemon.py DAEMON-SRC [write]   photos.c and its two lines in daemon.c, for the common daemon. No "write" = only look.
The build's file list needs 'photos.c' too."""
import os
import sys

C = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) < 2 or sys.argv[2:] not in ([], ['write']):
    sys.exit(__doc__)
name = os.path.join(sys.argv[1], 'daemon.c')
with open(name, 'rb') as f:
    t = f.read()
eol = b'\r\n' if b'\r\n' in t else b'\n'
if b'leo_photos_tick' in t:
    sys.exit('already there')
lines = t.split(eol)
for after, line in ((b'extern void leo_switches_boot(void)', b'extern void leo_photos_tick(void); /* photos.c */'), (b'  leo_gps_tick();', b'  leo_photos_tick();')):
    at = [i for i, x in enumerate(lines) if x.startswith(after)]
    if len(at) != 1:
        sys.exit('NOTHING WRITTEN: no single %r' % after)
    lines.insert(at[0] + 1, line)
print('both places found')
if sys.argv[2:]:
    with open(C + r'\photos.c', 'rb') as f, open(os.path.join(sys.argv[1], 'photos.c'), 'wb') as g:
        g.write(f.read())
    with open(name, 'wb') as f:
        f.write(eol.join(lines))
    print('WRITTEN')
