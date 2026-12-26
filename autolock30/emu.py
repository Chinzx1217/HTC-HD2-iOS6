"""emu.py start [WORDS] | attach | do STEP ... | cut     cydia\\tools\\emu_hand.py on slot 3 with our own card out\\al-sd.qcow2 and our own pictures out\\pics.
More steps for "do":  until:SECONDS  = no touch; tells on the phone's clock when the picture gets darker and when it is black"""
import os
import re
import shutil
import sys
import time
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
os.environ.update(HD2_PERSIST_CARD=r'..\..\..\autolock30\out\al-sd.qcow2', HD2_GL_SLOT='3', HD2_PERSIST_LOCK='EMU3.lock',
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
    q = g.hd2.Qmp(4453)
    log = r'X:\qemu\run-3\usb-serial.log'
    q.tap(240, 328, 300)                                    # the last touch: between two groups of the page General
    begin, size, seen = h['uptime'](), os.path.getsize(log), 0
    q.s.close()
    while True:
        t = (h['uptime']() - begin) / 1000
        with open(log, encoding='latin1') as f:
            f.seek(size)
            lines = re.findall(r'Leo backlight set brightness[^\n]*|DISPLAY applied[^\n]{0,40}', f.read())
        for x in lines[seen:]:
            print('   %.1f s %s' % (t, x.strip()), flush=True)
        seen = len(lines)
        print('   poll %.1f s, PC %s' % (t, time.strftime('%H:%M:%S')), flush=True)
        if t > limit or any('native-power=0' in x for x in lines):
            return print('   end at %.1f s' % t, flush=True)
        time.sleep(0.5)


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
