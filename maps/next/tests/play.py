"""play.py "STEP; STEP; ..."      fingers and pictures for the running emulator of slot HD2_SLOT (default 5). All shots of a call lie side by side in out\\s.png
STEPs: tap X Y [MS] | twice X Y | drag X0 Y0 X1 Y1 [MS] | type WORD | key NAME | wait S | shot"""
import os
import sys
import time

H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(os.path.dirname(os.path.dirname(H))))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(H)), 'qemu'))
import hd2  # noqa: E402
from PIL import Image  # noqa: E402

q = hd2.Qmp(4450 + int(os.environ.get('HD2_SLOT', 5)))
ROWS = ('qwertyuiop', 24, 492), ('asdfghjkl', 48, 583), ('zxcvbnm', 96, 673)
shots = []


def button(down):
    q.event('btn', button='left', down=down)


for step in sys.argv[1].split(';'):
    word, *a = step.split()
    if word == 'type':
        for c in a[0]:
            row = next(r for r in ROWS if c in r[0])
            q.tap(row[1] + 48 * row[0].index(c), row[2], 600)
            time.sleep(4)                                   # five emulators on this PC: the guest runs at a fraction of real time
        continue
    n = [float(x) for x in a] if word != 'key' else a
    if word == 'tap':
        q.tap(n[0], n[1], n[2] if len(n) > 2 else 250)
    elif word == 'twice':
        q._move(n[0], n[1])
        for _ in range(2):
            button(True)
            time.sleep(.25)
            button(False)
            time.sleep(.25)
    elif word == 'drag':
        q.tap(n[0], n[1], n[4] if len(n) > 4 else 900, drag_to=(n[2], n[3]))
    elif word == 'key':
        q.key(n[0])
    elif word == 'wait':
        time.sleep(n[0])
    elif word == 'shot':
        name = os.path.join(H, 'out', 'p%d.png' % len(shots))
        q.shot(name)
        shots.append(name)
    else:
        sys.exit('unknown step: ' + step)
if shots:
    s = Image.new('RGB', (490 * len(shots), 800))
    for i, name in enumerate(shots):
        with Image.open(name) as im:
            s.paste(im, (490 * i, 0))
    s.save(os.path.join(H, 'out', 's.png'))
