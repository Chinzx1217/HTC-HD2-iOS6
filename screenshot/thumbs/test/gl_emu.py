"""gl_emu.py card                    make gpu-gl\\out\\emu\\gl-sd.qcow2: overlay over the emulator's card (only read) with GLEngine-test in it
gl_emu.py run KERNEL "ARGS"       start emulator 1 with it: strict GPU model, hidden, idle priority, -snapshot. Take out\\EMU.lock first
gl_emu.py test [STEP ...]         the test; without STEP all, in this order:
     cpu     lock, unlock, home, swipe, Settings, scroll, Notes with Apple's renderer: the pictures to compare with
     trace   the same with "gpu ios trace": which drawings the engine does not know
     soft    the same, our engine on the CPU       on   the same, on the GPU
     crash black wrong stuck      forced failures: each must come back by itself with its reason
     hang    the last one: the driver gives the GPU up until the next start, so "on" must be refused afterwards
gl_emu.py serial "CMD" ... | shot F | tap X Y | quit ...      as in bt_emu.py
HD2_GL_SLOT=2 or 3 takes another emulator. While "test" runs it holds the serial connection; everything is also in qemu\\run-N\\usb-serial.log.
Results: out\\emu\\RESULT.txt and out\\emu\\pics. The exit code is 0 only if every step went as it must."""
import ctypes
import os
import re
import socket
import subprocess
import sys
import threading
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
N = int(os.environ.get('HD2_GL_SLOT', '1'))
OUT = W + r'\gpu-gl\out\emu'
PICS = OUT + r'\pics'
sys.dont_write_bytecode = True
os.environ.setdefault('HD2_ARCHIVE', os.path.dirname(W))
os.environ.setdefault('HD2_QEMU', 'X:/qemu/bin/qemu-system-arm-gpu.exe')
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)          # idle
sys.path[:0] = [W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', 'X:/qemu']
import hd2  # noqa: E402

GAP = 'LEO GL SWITCH back to'
LONG = 1500                                 # seconds of the PC's clock: the emulator may be many times slower than the phone


# ------------------------------------------------------------------ serial
class Serial:
    def __init__(self):
        self.s = socket.create_connection(('127.0.0.1', 5560 + N), timeout=10)
        self.s.settimeout(1)
        self.text, self.lock, self.lost = '', threading.Lock(), None
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        with open(OUT + r'\serial.txt', 'a', encoding='utf-8') as log:
            while True:
                try:
                    d = self.s.recv(65536)
                except socket.timeout:
                    continue
                except OSError as e:
                    self.lost = str(e)
                    return
                if not d:
                    self.lost = 'closed'
                    return
                d = d.decode('latin1').replace('\r', '')
                log.write(d)
                log.flush()
                with self.lock:
                    self.text += d

    def mark(self):
        with self.lock:
            return len(self.text)

    def since(self, at):
        with self.lock:
            return self.text[at:]

    def wait(self, at, pattern, seconds):
        end = time.time() + seconds
        while time.time() < end:
            m = re.search(pattern, self.since(at))
            if m:
                return m
            if self.lost:
                raise SystemExit('the serial line is gone: ' + self.lost)
            time.sleep(0.5)
        return None

    def cmd(self, words, seconds=120):
        """sends a "gpu ios ..." line and returns the answer. Never sent twice: a repeated "on" would be another test"""
        at = self.mark()
        self.s.sendall(words.encode() + b'\r')
        m = self.wait(at, r'gpu ios result=(-?\d+)', seconds)
        return (int(m.group(1)) if m else None), self.since(at)


# ------------------------------------------------------------------ pictures
def look(q, name):
    from PIL import Image
    path = '%s\\%s.png' % (PICS, name)
    q.shot(path)
    with Image.open(path) as i:
        return i.convert('RGB')


def differ(a, b, box):
    """pixels of a thousand with a channel more than 32 steps off"""
    from PIL import ImageChops
    r, g, bl = ImageChops.difference(a.crop(box), b.crop(box)).split()
    h = ImageChops.lighter(ImageChops.lighter(r, g), bl).histogram()
    return 1000 * sum(h[33:]) / sum(h)


def bright(i):
    h = i.convert('L').histogram()
    return sum(k * n for k, n in enumerate(h)) / sum(h)


ALL, WALL = (0, 40, 480, 800), (60, 210, 480, 640)       # without the status bar; the lock screen's picture without clock and slider


def settle(q, name, box=ALL, seconds=240, lit=True):
    end, old = time.time() + seconds, None
    while True:
        new = look(q, name)
        if old and differ(old, new, box) < 2 and (bright(new) > 12 or not lit):
            return new
        if time.time() > end:
            return new
        old = new
        time.sleep(3)


class Test:
    def __init__(self):
        os.makedirs(PICS, exist_ok=True)
        self.q, self.serial = hd2.Qmp(4450 + N), Serial()
        self.good, self.ref, self.lines = True, {}, []

    def say(self, text):
        line = time.strftime('%H:%M:%S ') + text
        print(line, flush=True)
        with open(OUT + r'\RESULT.txt', 'a', encoding='utf-8') as f:
            f.write(line + '\n')

    def verdict(self, ok, text):
        self.good &= bool(ok)
        self.say(('OK    ' if ok else 'WRONG ') + text)
        return ok

    # -------------------------------------------------------------- the screens
    def at_lock(self, name, seconds=LONG):
        """waits for the lock screen; the first one ever seen is the reference"""
        end, key = time.time() + seconds, time.time() + 60
        while time.time() < end:
            i = settle(self.q, name, WALL, 60)
            if bright(i) > 40 if 'lock' not in self.ref else bright(i) > 12 and differ(i, self.ref['lock'], WALL) < 60:   # 40: not the start logo
                return i
            if bright(i) <= 12 and time.time() > key:                # the display has gone to sleep
                self.q.key('home', 1000)
                key = time.time() + 60
            time.sleep(4)
        return None

    def tour(self, mode):
        """returns the settled pictures by name; None = did not get as far as the home screen"""
        got, q = {}, self.q

        def moving(name, count=6):                                   # pictures in the middle of a movement: for the eye only
            for k in range(count):                                   # the guest's clock is slow: 18 s before anything is called settled
                time.sleep(3)
                look(q, '%s-%s-moving%d' % (mode, name, k))

        i = self.at_lock(mode + '-lock')
        if not i:
            self.verdict(False, mode + ': no lock screen')
            return None
        got['lock'] = i
        self.ref.setdefault('lock', i)
        for _ in range(4):
            q.tap(80, 720, 15000, drag_to=(450, 720))
            moving('unlock')
            i = settle(q, mode + '-home')
            if differ(i, self.ref['lock'], WALL) > 200 and bright(i) > 12:
                break
            if bright(i) <= 12:
                q.key('home', 1000)
                time.sleep(3)
        else:
            self.verdict(False, mode + ': not unlocked')
            return None
        if 'home' in self.ref and differ(i, self.ref['home'], (40, 310, 440, 520)) > 200:      # a question of iOS about the contacts lies over it
            self.say('    an alert is open: closed with its left button')
            look(q, mode + '-alert')
            q.tap(137, 468, 1000)
            moving('alert', 3)
            i = settle(q, mode + '-home')
        got['home'] = i

        def step(name, act):
            act()
            moving(name)
            got[name] = settle(q, '%s-%s' % (mode, name))

        step('page2', lambda: q.tap(420, 320, 4000, drag_to=(50, 320)))
        step('page1', lambda: q.tap(60, 320, 4000, drag_to=(430, 320)))
        step('settings', lambda: q.tap(412, 545, 1000))
        step('scroll', lambda: q.tap(240, 650, 5000, drag_to=(240, 200)))
        step('scroll-back', lambda: q.tap(240, 200, 5000, drag_to=(240, 700)))
        step('home-from-settings', lambda: q.key('home', 1000))
        step('notes', lambda: q.tap(68, 400, 1000))
        step('home-from-notes', lambda: q.key('home', 1000))
        return got

    def compare(self, mode, got):
        for name, i in got.items():
            if name not in self.ref:
                continue
            box = WALL if name == 'lock' else ALL
            d = differ(i, self.ref[name], box)
            self.verdict(d < 30, '%s: %s: %.1f of 1000 pixels differ from Apple\'s picture' % (mode, name, d))

    # -------------------------------------------------------------- the kernel's surfaces: 64 places
    def surfaces(self, name):
        at = self.serial.mark()
        self.serial.s.sendall(b'mem\r')
        m = self.serial.wait(at, r'surfaces=(\d+) bytes=(\d+)[^\n]*', 90)
        self.say('    mem %s: %s' % (name, m.group(0) if m else 'no answer'))
        return int(m.group(1)) if m else None

    def long(self, mode):
        """many frames, then sleep and awake: the number of surfaces must level off and the pictures stay right"""
        q, n = self.q, [self.surfaces(mode + ' after the tour')]
        for k in range(20):
            q.tap(*((420, 320, 1500) if k % 2 == 0 else (60, 320, 1500)), drag_to=(50, 320) if k % 2 == 0 else (430, 320))
            time.sleep(4)
            if k % 5 == 4:
                n.append(self.surfaces('%s after %d swipes' % (mode, k + 1)))
        got = {'home': settle(q, mode + '-home-after-swipes')}
        q.key('f12', 1000)
        time.sleep(15)
        dark = look(q, mode + '-asleep')
        self.verdict(bright(dark) <= 12, mode + ': the screen goes off')
        q.key('home', 1000)
        i = self.at_lock(mode + '-awake', 300)
        self.verdict(i, mode + ': the screen comes on again with the lock screen')
        n.append(self.surfaces(mode + ' after sleep and awake'))
        self.compare(mode, got)
        self.verdict(None not in n and max(n[2:]) <= n[1] + 6 and max(n) < 60, '%s: surfaces level off: %s' % (mode, n))

    # -------------------------------------------------------------- the switch
    def start(self, words):
        """1 = our engine draws a full screen, 0 = went back, None = no answer"""
        at = self.serial.mark()
        code, text = self.serial.cmd('gpu ios ' + words)
        if code != 0:
            self.verdict(False, 'gpu ios %s was not taken: %s' % (words, text.strip()[-300:]))
            return None, at
        m = self.serial.wait(at, r'LEO GL SWITCH (good: .*|back to .*)\n', LONG)
        if not m:
            self.verdict(False, 'gpu ios %s: neither good nor back' % words)
            return None, at
        self.say('gpu ios %s: %s' % (words, m.group(1)))
        return int(m.group(1).startswith('good')), at

    def off(self, words):
        """after a tour: it must still be on, and "off" must bring Apple's renderer back"""
        _, text = self.serial.cmd('gpu ios s')
        self.say(' / '.join(x for x in text.split('\n') if 'gpu ios:' in x or 'last way' in x))
        self.verdict('gpu ios: good' in text, words + ': still on after all screens')
        if 'gpu ios: off' not in text:
            self.serial.cmd('gpu ios off')
        self.back(words)

    def back(self, words):
        """the lock screen, with Apple's renderer"""
        i = self.at_lock('after-' + words)
        self.verdict(i, words + ": the lock screen is there again with Apple's renderer")
        _, text = self.serial.cmd('gpu ios s')
        self.verdict('gpu ios: off' in text, words + ': the switch is off')

    def engine_lines(self, at, words):
        seen, count = [], 0
        for x in self.serial.since(at).split('\n'):
            m = re.search(r'hd2gl: (.*)', x)
            if m:
                count += 1
                if m.group(1) not in seen:
                    seen.append(m.group(1))
        if not self.verdict(count, words + ': lines of the engine arrive on the serial line' if count else
                            words + ': NO line of the engine arrived: nothing can be said about unknown drawings'):
            return
        for x in seen:
            self.say('    ' + x)
        gaps = [x for x in seen if 'gliSetInteger 608' not in x and re.search(r'cannot be drawn|draw skipped|slot \d+ was|not taken|nothing done|not done|: error|gl: internal|refused|did not draw|is wrong', x)]
        self.verdict(not gaps, '%s: %d different lines about something unknown or failed' % (words, len(gaps)))

    def screens(self, words):
        up, at = self.start(words)
        if up is None:
            return
        got = self.tour(words) if up else None
        if got:
            self.compare(words, got)
            self.long(words)
        self.engine_lines(at, words)
        if up:
            self.off(words)
        else:
            self.verdict(False, words + ': went back by itself')
            self.back(words)

    def failure(self, word, reason):
        up, at = self.start('on ' + word)
        if up is None:
            return
        m = self.serial.wait(at, GAP + r"[^\n]*", LONG)
        self.verdict(m and re.search(reason, m.group(0)), 'on %s: came back by itself, reason: %s' % (word, m.group(0)[len(GAP):] if m else 'none'))
        self.back('on-' + word)

    # -------------------------------------------------------------- all of it
    def run(self, steps):
        self.say('---- start: ' + ' '.join(steps))
        if 'cpu' not in steps:                                       # the pictures of an earlier "test cpu" of the same start
            from PIL import Image
            for f in os.listdir(PICS):
                if f.startswith('cpu-') and 'moving' not in f:
                    with Image.open(PICS + '\\' + f) as i:
                        self.ref[f[4:-4]] = i.convert('RGB')
        if bright(look(self.q, 'start')) > 12:                       # whatever is open: to sleep, then awake with the lock screen
            self.q.key('f12', 1000)
            for _ in range(60):
                if bright(look(self.q, 'start')) <= 12:
                    break
                time.sleep(2)
        time.sleep(4)
        self.q.key('home', 1000)
        if not self.at_lock('boot'):
            raise SystemExit('no lock screen')
        _, text = self.serial.cmd('gpu ios s')
        self.say(text.strip().replace('\n', ' / '))
        if not self.verdict('ready=1' in text, 'the GPU driver is ready'):
            return
        if 'gpu ios: off' not in text:                               # left on by hand: every "gpu ios on" would be refused
            self.serial.cmd('gpu ios off')
            self.back('an earlier start')
        for s in steps:
            self.say('== ' + s)
            if s == 'cpu':
                got = self.tour(s)
                if got:
                    self.ref.update(got)
                    self.q.key('f12', 1000)                                # to sleep and awake: the lock screen again
                    time.sleep(6)
                    self.q.key('home', 1000)
            elif s in ('trace', 'soft', 'on'):
                self.screens(s)
            else:
                self.failure(s, {'crash': 'backboardd ended', 'black': 'wrong picture', 'wrong': 'wrong picture',
                                 'stuck': 'no right picture in time', 'hang': 'a list was not finished'}[s])
                if s == 'hang':
                    code, text = self.serial.cmd('gpu ios on')
                    self.verdict(code == -1 and 'has given up' in text, 'after the hang "on" is refused')
                    got = self.tour('after-hang')
                    if got:
                        self.compare('after-hang', got)
        self.say('---- ' + ('ALL AS IT MUST' if self.good else 'NOT ALL RIGHT, see WRONG above'))


STEPS = ['cpu', 'trace', 'soft', 'on', 'crash', 'black', 'wrong', 'stuck', 'hang']


def emulator(a):
    import bt_emu as e
    import overlay_card as oc
    plain = subprocess.Popen

    class Idle(plain):
        def __init__(self, argv, *args, **k):
            if k.get('creationflags', 0) & 0x20:
                k['creationflags'] = k['creationflags'] & ~0x20 | 0x40
            super().__init__(argv, *args, **k)
    subprocess.Popen = Idle
    oc.DIRS.append(W + r'\gpu-gl\tools')
    e.N, e.OUT, e.DISK = N, OUT, OUT + r'\gl-sd.qcow2'
    if a[0] == 'card':
        e.make_card(a[1:] or ['card_gl.py --write --file X:/gpu-gl/out/ios/GLEngine-test'])
    elif a[0] == 'serial':
        sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + N)] + a[1:]))
    else:
        e.emulator(a)


if __name__ == '__main__':
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    if args[0] == 'test':
        wanted = args[1:] or STEPS
        assert all(s in STEPS for s in wanted), wanted
        t = Test()
        t.run(wanted)
        sys.exit(0 if t.good else 1)
    emulator(args)
