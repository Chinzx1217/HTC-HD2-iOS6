"""shut_emu.py KERNEL NAME [-ARG ...] [+ARG ...]   start the kernel on a COPY of the storage card, wait for the lock screen, wait
HD2_SHUT_WAIT seconds, switch off with the power key and the slider, write every serial line with the PC's time.
HD2_GL_SLOT = 2 or 3. Result: shutdown\\out\\NAME.log (time + line), NAME-*.png. The copy is kept as shut-N-sd.qcow2."""
import os, re, shutil, subprocess, sys, time
sys.dont_write_bytecode = True
os.environ.setdefault('HD2_GL_SLOT', '3')
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
N = int(os.environ['HD2_GL_SLOT'])
CARD = os.environ.get('HD2_SHUT_DIR', '') + 'shut-%d-sd.qcow2' % N
BASE = os.environ.get('HD2_SHUT_BASE')              # a copy of virtual-sd.img on another disk
os.environ['HD2_PERSIST_CARD'] = CARD
sys.path[:0] = [W + r'\cydia\tools', W + r'\gpu-gl\test', W + r'\tools', r'X:\qemu']
import kargs
import gl_emu as g
import hd2
import ctypes
K = ctypes.windll.kernel32
K.OpenProcess.restype = ctypes.c_void_p
PRIO = 0x40                # Idle, always (rule 8b)
K.SetPriorityClass(ctypes.c_void_p(-1), PRIO)
OUT = W + r'\shutdown\out'
os.makedirs(OUT, exist_ok=True)
g.OUT = g.PICS = OUT
kernel, name, rest = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
SRC = os.environ.get('HD2_SHUT_CARD', 'reader4-sd.qcow2')
E = W + r'\cydia\out\emu' + '\\'
PY = [sys.executable, '-B', W + r'\cydia\tools\emu_persist.py']
z = open(kernel, 'rb').read()
at, slot = kargs.find(z)
line = z[at:at + slot].split(b'\0')[0].decode().split()
for r in rest:
    if r[0] == '-':
        line = [x for x in line if x.split('=')[0] != r[1:].split('=')[0]]
    else:
        line = [x for x in line if x.split('=')[0] != r[1:].split('=')[0]] + [r[1:]]
ATTACH = os.environ.get('HD2_SHUT_ATTACH') == '1'      # the emulator already runs at the lock screen
HOLD = int(os.environ.get('HD2_SHUT_HOLD', '60')) * 1000
if SRC != 'keep' and not ATTACH:
    shutil.copyfile(E + SRC, E + CARD)
    if BASE:
        with open(E + CARD, 'r+b') as f:
            h = f.read(65536)
            at_name, size = int.from_bytes(h[8:16], 'big'), int.from_bytes(h[16:20], 'big')
            new = BASE.replace('\\', '/').encode()
            assert not any(h[at_name + size:at_name + len(new)]) and at_name + len(new) < 65536
            f.seek(at_name)
            f.write(new)
            f.seek(16)
            f.write(len(new).to_bytes(4, 'big'))
log = open(OUT + '\\' + name + '.log', 'w', encoding='utf-8')
T0 = time.time()


def say(t):
    t = '%7.1f  %s' % (time.time() - T0, t)
    print(t[:260], flush=True)
    log.write(t + '\n')
    log.flush()


if not ATTACH:
    r = subprocess.run(PY + ['run', kernel, ' '.join(line)], capture_output=True, text=True, creationflags=0x08000000)
    if r.returncode:
        say('start: ' + r.stdout + r.stderr)
        sys.exit(1)
say('start: ' + 'attached' if ATTACH else 'start: ' + (r.stdout + r.stderr).strip()[-300:])
for _ in range(60):
    try:
        q, s = hd2.Qmp(4450 + N, timeout=600), g.Serial()
        break
    except OSError:
        time.sleep(1)
mine = int(open(r'X:\qemu\run-%d\qemu.pid' % N).read().split()[0])
h = K.OpenProcess(0x0200, False, mine)
say('priority of the emulator %d set: %s' % (mine, bool(K.SetPriorityClass(ctypes.c_void_p(h), PRIO))))
F, seen = r'X:\qemu\run-%d\usb-serial.log' % N, 0


def lines(loud=r'panic|Leo persist|LEOSHUT|LEORETRY|launchd|Killing|syncing|unmount|halted|power off|abort|didn.t act|LEOCRASH V|forced'):
    global seen
    new = []
    with open(F, 'rb') as f:
        f.seek(seen)
        d = f.read()
    cut = d.rfind(b'\n') + 1
    seen += cut
    for x in d[:cut].decode('latin1').replace('\r', '').split('\n')[:-1]:
        new.append(x)
        stamp = '%7.1f  %s' % (time.time() - T0, x)
        log.write(stamp + '\n')
        if re.search(loud, x):
            print(stamp[:230], flush=True)
    log.flush()
    return new


import struct
MSGBUFP = int(os.environ.get('HD2_MSGBUFP', '0'), 16)     # turn.py msgbufp; B23: 0x80642fb4
TMP, told = OUT + r'\mem.tmp', set()


def mem(va, n):
    q.cmd('memsave', val=va, size=n, filename=TMP)
    with open(TMP, 'rb') as f:
        return f.read()


def kernel_text():
    """the kernel's own message buffer: the USB line falls silent before the power goes"""
    try:
        mb, = struct.unpack('<I', mem(MSGBUFP, 4))
        magic, size, x, _r, c = struct.unpack('<5I', mem(mb, 20))
        if magic != 0x63061 or not 4096 <= size <= 1 << 20:
            return say('message buffer: magic %x size %d' % (magic, size))
        a = max(0, x - 3000)
        for line in mem(c + a, x - a).decode('latin1').split('\n')[1:]:
            if re.search('LEOSHUT|WHEEL|Leo persist: (flush|card|commit)|power off|leo: |panic', line) and line not in told:
                told.add(line)
                say('KERNEL ' + line)
    except (Exception, SystemExit) as e:
        say('kernel text: %r' % e)
        return True


t = g.Test.__new__(g.Test)
t.q, t.serial, t.ref, t.lines, t.good = q, s, {}, [], True
try:
    i = ATTACH or t.at_lock(name + '-lock', 2400)
    lines()
    say('lock screen ' + ('there' if i else 'NOT there'))
    end = time.time() + float(os.environ.get('HD2_SHUT_WAIT', '60'))
    while time.time() < end:
        time.sleep(3)
        lines()
    begun = False
    for turn in range(5):
        for _ in range(12):                                  # awake first: a hold in the dark only wakes it
            if g.bright(g.look(q, name + '-before')) > 12:
                break
            q.key('home', 3000)
            time.sleep(8)
        q.key('f12', HOLD)
        time.sleep(4)
        g.look(q, name + '-slider%d' % turn)
        for y in (95, 110, 125, 140):
            q.tap(70, y, 15000, drag_to=(440, y))
            for _ in range(8):
                time.sleep(1)
                if any(re.search('Stopping job|syncing|Leo SHUT|LEOSHUT|reboot2|[Ss]hutdown|Shutting', x) for x in lines()):
                    begun = True
            if begun:
                break
        if begun:
            break
    say('POWER OFF BEGUN' if begun else 'no sign of a power off')
    end = time.time() + float(os.environ.get('HD2_SHUT_LONG', '900'))
    done = False
    while time.time() < end and not done:
        time.sleep(1.5)
        if begun and kernel_text():
            break
        new = lines()
        done = any(re.search(r'power off command|panic\(', x) for x in new)
        pid = open(r'X:\qemu\run-%d\qemu.pid' % N).read().split()[0]
        if s.lost:
            say('serial line closed (the emulator ended)')
            break
    say('POWER OFF COMMAND or end' if done else 'END OF WAIT')
    time.sleep(4)
    lines()
    try:
        g.look(q, name + '-end')
    except (Exception, SystemExit) as e:
        say('no picture: %r' % e)
except (Exception, SystemExit) as e:
    say('STOPPED BY %r' % e)
finally:
    try:
        pid = open(r'X:\qemu\run-%d\qemu.pid' % N).read().split()[0]
        try:
            q.cmd('quit')
        except (SystemExit, OSError, ValueError):
            pass
        q.s.close()
        for _ in range(120):
            time.sleep(1)
            if 'qemu-system-arm' not in subprocess.run(['tasklist', '/FI', 'PID eq ' + pid, '/FO', 'CSV', '/NH'], capture_output=True, text=True, creationflags=0x08000000).stdout:
                say('emulator ended')
                break
    except OSError as e:
        say('quit: %r' % e)
    r = subprocess.run(PY + ['leaks'], capture_output=True, text=True, creationflags=0x08000000)
    say('card file: ' + r.stdout.strip())
    r = subprocess.run(PY + ['check'], capture_output=True, text=True, creationflags=0x08000000)
    for x in (r.stdout + r.stderr).strip().splitlines():
        say('check: ' + x)