"""flowtest.py POSE STEP ...   waits until the phone has just turned to POSE (landscape-left, portrait ...), then quick steps without settling:
tap:X:Y drag:X:Y:X2:Y2:MS wait:S raw:NAME (picture at once), all pictures end in out\\pics\\sheet.png"""
import os, sys, time, re
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); W = os.path.dirname(H)
sys.path[:0] = [r'X:\qemu']
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(W))
import hd2
from PIL import Image
LOG = r'X:\qemu\run-6\usb-serial.log'
P = H + r'\out\pics' + '\\'
def log(): return open(LOG, encoding='latin1').read()
n = log().count(sys.argv[1] + ' samples'); end = time.time() + 170
q = hd2.Qmp(4456)
if sys.argv[1] != 'now':
    while log().count(sys.argv[1] + ' samples') <= n:
        if time.time() > end: sys.exit('no turn')
        time.sleep(.3)
begin = len(log()); names = []; t0 = time.time()
def snap(name):
    f = P + name + '.png'
    q.cmd('screendump', filename=f.replace('\\', '/'), format='png')
    names.append(f)
for s in sys.argv[2:]:
    k, *v = s.split(':')
    if k == 'tap': q.tap(int(v[0]), int(v[1]), int(v[2]) if len(v) > 2 else 700)
    elif k == 'drag': q.tap(int(v[0]), int(v[1]), int(v[4]), drag_to=(int(v[2]), int(v[3])))
    elif k == 'wait': time.sleep(float(v[0]))
    elif k == 'raw': snap(v[0])
    elif k == 'burst':
        for i in range(int(v[1])): snap(v[0] + str(i)); time.sleep(float(v[2]))
    print('%.1f %s' % (time.time() - t0, s))
time.sleep(1)
print('\n'.join(x[:170] for x in log()[begin:].splitlines() if re.search('HD2|panic|exit|ACCEL', x)))
i = [Image.open(f).convert('RGB').resize((240, 400)) for f in names]
if i:
    o = Image.new('RGB', (240 * min(6, len(i)), 400 * -(-len(i) // 6)))
    for k, x in enumerate(i): o.paste(x, (240 * (k % 6), 400 * (k // 6)))
    o.save(P + 'sheet.png')
