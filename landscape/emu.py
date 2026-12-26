"""emu.py start [WORDS] | attach | do STEP ... | cut     cydia\\tools\\emu_hand.py on slot 6 with our own card out\\al-sd.qcow2 and our own pictures out\\pics.
More steps for "do":  until:SECONDS  = no touch; tells on the phone's clock when the picture gets darker and when it is black"""
import os
import re
import shutil
import sys
import time
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
os.environ.update(HD2_PERSIST_CARD=r'..\..\..\landscape\out\ls-sd.qcow2', HD2_GL_SLOT='6', HD2_PERSIST_LOCK='EMU6.lock',
                  HD2_QEMU=r'X:\qemu\bin\qemu-system-arm-pair2.exe', PYTHONUTF8='1', HD2_HURRY='1')
PICS = S + r'\out\pics'
os.makedirs(PICS, exist_ok=True)
if not os.path.exists(PICS + r'\start2-lock.png'):
    shutil.copyfile(W + r'\cydia\out\emu\pics\start2-lock.png', PICS + r'\start2-lock.png')
tool = W + r'\cydia\tools\emu_hand.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
h = {'__file__': tool, '__name__': 'emu_hand'}
exec(compile(text, tool, 'exec'), h)
h['PICS'] = PICS
a = sys.argv[1:]


def until(limit):
    g = h['modules']()
    q = g.hd2.Qmp(4456)
    begin, first, dim = h['uptime'](), None, False
    while True:
        t = (h['uptime']() - begin) / 1000
        b = g.bright(g.look(q, 'until'))
        light = re.findall(r'(?i)[^\n]*backlight[^\n]*', open(r'X:\qemu\run-6\usb-serial.log', encoding='latin1').read()[-3000:])
        first = b if first is None else first
        print('   %.1f s bright %d %s' % (t, b, light[-1][:100] if light else ''), flush=True)
        if b < 3 or t > limit:
            break
        time.sleep(1)
    q.s.close()


if a[:1] == ['start']:
    h['start'](os.environ.get('KERNEL', W + r'\out\zImage-B15c-2all'), a[1:])
elif a == ['attach']:
    h['unlock']()
elif a == ['cut']:
    h['cut']()
elif a[:1] == ['do']:
    for x in a[1:]:
        if x.startswith('until:'):
            until(float(x[6:]))
        else:
            h['steps']([x])
else:
    sys.exit(__doc__)
