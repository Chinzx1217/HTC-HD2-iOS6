"""where.py FILE   names for the places that leo-camera writes down while the screen stands still (/var/mobile/Media/leo-camera.txt).
Looks them up in the phone's own iOS 6 cache; only reads."""
import bisect
import re
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools'))
import cachesym as cs  # noqa: E402

images = sorted((cs.info(v)[1][0], cs.info(v)[1][1], v, n.rsplit('/', 1)[-1]) for v, n in cs.images)
known = {}


def symbols(v):
    if v not in known:
        known[v] = sorted(cs.symbols(v))
    return known[v]


def name(a):
    i = bisect.bisect_right(images, (a & ~1, 1 << 40)) - 1
    if i < 0 or a >= images[i][0] + images[i][1]:
        return 'not in the cache %x' % a
    s = symbols(images[i][2])
    k = bisect.bisect_right(s, (a & ~1, '~~')) - 1
    return '%s %s+0x%x' % (images[i][3], s[k][1], (a & ~1) - s[k][0]) if k >= 0 else '%s %x' % (images[i][3], a)


core = [i for i in images if i[3] == 'CoreFoundation'][0]
main = [a for a, n in symbols(core[2]) if n == '_CFRunLoopRunInMode'][0]
slide = 0
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = re.match(r'(\d{9}\.\d) (.*)', line)
    print(time.strftime('%d %b %H:%M:%S ', time.localtime(float(m[1]) + 978307200)) + m[2] if m else line.rstrip())
    m = re.search('CFRunLoopRunInMode=([0-9a-f]+)', line)
    if m:
        slide = (int(m[1], 16) & ~1) - (main & ~1)
    m = re.match(r'  [0-9.]+ s:((?: [0-9a-f]+)+)', line)
    if m:
        for a in m[1].split():
            print('        ', name(int(a, 16) - slide))
