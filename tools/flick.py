"""flick.py N x0 y0 x1 y1 MS OUT.png   a quick swipe without a stop before the finger lifts, on emulator N;
then pictures as fast as possible, joined in one strip with the time after the lift."""
import os
import sys
import time

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'qemu'))
import hd2  # noqa: E402

n, x0, y0, x1, y1, ms = (int(v) for v in sys.argv[1:7])
q = hd2.Qmp(4450 + n)
tmp = os.path.abspath(sys.argv[7]) + '.ppm'
q._move(x0, y0)
q.event('btn', button='left', down=True)
begin, steps = time.time(), max(3, ms // 8)
for i in range(1, steps + 1):
    q._move(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps)
    time.sleep(max(0, begin + i * ms / 1000 / steps - time.time()))
q.event('btn', button='left', down=False)
up, shots = time.time(), []
while time.time() < up + 2.2:
    t = time.time() - up
    q.cmd('screendump', filename=tmp.replace('\\', '/'))
    shots.append((t, Image.open(tmp).convert('RGB').resize((150, 250))))
os.unlink(tmp)
keep, last = [], None
for t, im in shots:
    raw = im.crop((0, 15, 150, 250)).tobytes()
    if raw != last:
        keep.append((t, im))
    last = raw
print('%d pictures, %d different, at ms: %s' % (len(shots), len(keep), [round(t * 1000) for t, _i in keep]))
keep = keep[:20]
out = Image.new('RGB', (155 * min(10, len(keep)), 270 * ((len(keep) + 9) // 10)))
for i, (t, im) in enumerate(keep):
    out.paste(im, (155 * (i % 10), 270 * (i // 10) + 18))
    ImageDraw.Draw(out).text((155 * (i % 10) + 4, 270 * (i // 10) + 3), '%d ms' % (t * 1000), fill='white')
out.save(sys.argv[7])
