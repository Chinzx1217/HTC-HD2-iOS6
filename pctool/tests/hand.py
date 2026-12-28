"""cydia\\tools\\emu_hand.py for the cards of this folder: pictures go to pctool\\out\\pics; the boot word launchctl_enforce_codesign=0 is left out
(it needs i4\\card_boot.py on the card). More words: start KERNEL WORD ... ; a word NAME=VALUE replaces the kernel's own. Not started with three emulators running."""
import os
import subprocess
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, W + r'\cydia\tools')
sys.argv[0] = W + r'\cydia\tools\emu_hand.py'
import emu_hand as h  # noqa: E402

REF = h.PICS
h.WORD = 'pctool: slot %d' % h.ep.N
h.PICS = W + r'\pctool\out\pics'
os.makedirs(h.PICS, exist_ok=True)
if not os.path.exists(h.PICS + r'\start2-lock.png'):
    import shutil
    shutil.copyfile(REF + r'\start2-lock.png', h.PICS + r'\start2-lock.png')


def start(kernel, more):
    n = subprocess.run(['tasklist', '/fo', 'csv', '/nh'], capture_output=True, text=True).stdout.count('qemu-system-arm')
    if n >= 3:
        sys.exit('three emulators run already')
    code, text = subprocess.getstatusoutput('"%s" -B "%s" args "%s"' % (sys.executable, h.T + r'\emu_cydia.py', kernel))
    names = {x.split('=')[0] for x in more} | {'launchctl_enforce_codesign'}
    line = ' '.join([x for x in next(x for x in text.splitlines() if 'leo_persist=1' in x).split() if x.split('=')[0] not in names] + more)
    with open(h.LOCK, 'x') as f:
        f.write(h.WORD)
    code, text = h.ep.call('run', kernel, line)
    print(text.splitlines()[-1] if text else code, flush=True)
    if code:
        os.remove(h.LOCK)
        sys.exit('did not start: ' + text[-600:])
    h.unlock()


a = sys.argv[1:]
if a[:1] == ['start']:
    start(a[1], a[2:])
elif a == ['attach']:
    h.unlock()
elif a[:1] == ['do']:
    h.steps(a[1:])
elif a == ['cut']:
    h.cut()
