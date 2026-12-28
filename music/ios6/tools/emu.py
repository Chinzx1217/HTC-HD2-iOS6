"""out = a junction to a temporary folder. Everything Idle, one heavy job at a time (E:\\Tools\\HEAVY-JOB.txt).
emu.py card STEP.py ... | start [WORDS] | attach | do STEP ... | cut | net | push FILE PATH [PROGRAM]     the emulator for Radio, Maps, Weather and Music: slot 6, card out\\t-sd.qcow2, pictures out\\pics
net     the network of the emulated phone (gateway of maps\\next\\tests\\emu_maps.py): only the hosts in HOSTS. Runs until it is stopped; start it before "start"
push    a new version of a file into the RUNNING phone and end PROGRAM, so that the next tap starts the new one. Needs tools\\card_testdoor.py on the test card
        (never on the phone), "net", and NET=1 at start. Not for leo-search.dylib: the kernel looks at its hash
do      as cydia\\tools\\emu_hand.py: wait gwait key tap drag shot serial type"""
import json
import os
import shutil
import struct
import subprocess
import sys
import time
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(S))
OUT, PICS = S + r'\out', S + r'\out\pics'
os.makedirs(PICS, exist_ok=True)
CARD = r'..\..\..\music\ios6\out\t'
os.environ.update(HD2_PERSIST_CARD=CARD + '-sd.qcow2', HD2_GL_SLOT='6', HD2_SLOT='6', HD2_PERSIST_LOCK='EMU6.lock', PYTHONUTF8='1',
                  HD2_QEMU=os.environ.get('HD2_QEMU', r'X:\qemu\bin\qemu-system-arm.exe'))      # the small one (0.7 GB); -pair2 (2 GB) was used on 28 Dec 10:00
if not os.path.exists(PICS + r'\start2-lock.png'):
    shutil.copyfile(W + r'\cydia\out\emu\pics\start2-lock.png', PICS + r'\start2-lock.png')
BASE = W + r'\qemu\sd\virtual-sd.img'      # only read, the test card lies over it
KERNEL = os.environ.get('KERNEL', W + r'\out\zImage-B22-phone')
HOSTS = (b'tile.openstreetmap.org', b'photon.komoot.io', b'routing.openstreetmap.de',
         # for helper "web": the pages of its list, only when a test opens them
         b'html.duckduckgo.com', b'duckduckgo.com', b'www.bing.com', b'www.bbc.com', b'static.files.bbci.co.uk', b'static.bbci.co.uk', b'ichef.bbci.co.uk', b'github.com', b'github.githubassets.com', b'www.instagram.com', b'static.cdninstagram.com')


def load(path, name, change=lambda t: t):
    with open(path, encoding='utf-8') as f:
        text = change(f.read())
    h = {'__file__': path, '__name__': name}
    exec(compile(text, path, 'exec'), h)
    return h


def give(c, log):
    """leo-testdoor on the phone asks: the oldest file in out\\push, or nothing"""
    d = OUT + r'\push'
    jobs = sorted(x for x in os.listdir(d) if x.endswith('.job')) if os.path.isdir(d) else []
    if not jobs:
        return c.sendall(b'N')
    job = d + '\\' + jobs[0]
    with open(job, encoding='utf-8') as f:
        file, path, name, mode = json.load(f)
    with open(file, 'rb') as f:
        data = f.read()
    path, name = path.encode(), name.encode()
    c.sendall(b'F' + struct.pack('<4I', mode, len(path), len(name), len(data)) + path + name + data)
    word = c.recv(1000).decode(errors='replace').strip() or 'no answer'
    print('push', word, file=log, flush=True)
    if word != 'no answer':
        os.replace(job, job[:-4] + '.done')
        with open(job[:-4] + '.done', 'w', encoding='utf-8') as f:
            f.write(word)


def push(file, path, name=''):
    d = OUT + r'\push'
    os.makedirs(d, exist_ok=True)
    job = d + r'\%d' % time.time_ns()
    with open(job + '.tmp', 'w', encoding='utf-8') as f:
        json.dump([os.path.abspath(file), path, name, 0o755], f)
    os.replace(job + '.tmp', job + '.job')
    for _ in range(300):
        if os.path.exists(job + '.done'):
            with open(job + '.done', encoding='utf-8') as f:
                print(f.read())
            return os.remove(job + '.done')
        time.sleep(1)
    os.remove(job + '.job')
    sys.exit('the phone did not ask within 5 minutes')


def maps_tool():
    def change(t):
        assert t.rstrip().endswith('\nmain()')
        assert t.count('| 0x4000') == 1
        assert t.count('                head += d\n') == 1
        return t.rstrip()[:-6].replace('| 0x4000', '| 0x40').replace('                head += d\n', "                head += d\n                if head == b'HD2T?':\n                    return give(c, log)\n")
    h = load(W + r'\maps\next\tests\emu_maps.py', 'emu_maps', change)
    h['HOSTS'], h['OUT'], h['give'] = HOSTS, OUT, give
    return h


a = sys.argv[1:]
if a[:1] == ['card']:
    sys.argv = ['emu_about.py', CARD] + a[1:]
    load(W + r'\about\test\emu_about.py', '__main__', lambda t: t.replace('card = oc.install(ep.RAW)', 'ep.RAW = %r\ncard = oc.install(ep.RAW)' % BASE, 1))
    sys.exit()
if a[:1] == ['push'] and len(a) in (3, 4):
    push(*a[1:])
elif a == ['net']:
    maps_tool()['net']()
elif a[:1] == ['run']:                                      # inner: QEMU with the network of "net" when that is there
    h = maps_tool()
    import bt_emu as e
    e.OUT, e.DISK, e.N = OUT, OUT + r'\t-sd.qcow2', 6
    if os.environ.get('NET'):
        subprocess.Popen = h['Quiet']
    if os.environ.get('KEEP'):                              # KEEP=1: what the phone writes stays on the card file (otherwise -snapshot)
        plain = subprocess.Popen

        class Keep(plain):                                  # a class, because others make subclasses of Popen
            def __init__(self, argv, *a, **k):
                super().__init__([x for x in argv if x != '-snapshot'] if isinstance(argv, list) else argv, *a, **k)
        subprocess.Popen = Keep
    e.emulator(['run'] + a[1:])
elif a and a[0] in ('start', 'attach', 'do', 'cut'):
    count = subprocess.run('tasklist /fo csv /nh', capture_output=True, text=True, errors='replace').stdout.count('qemu-system-arm')
    def idle(t):
        assert t.count(' else 0x4000)') == 1
        return t.replace(' else 0x4000)', ' else 0x40)')
    h = load(W + r'\cydia\tools\emu_hand.py', 'emu_hand', idle)
    h['PICS'] = PICS
    if a[0] == 'start':
        if count >= 1:
            sys.exit('%d emulators are running already' % count)

        class Ep:
            def __getattr__(self, n):
                return getattr(real, n)

            def call(self, _run, kernel, line):
                for word in os.environ.get('WORDS', '').split():            # WORDS="name=value ...": in place of the same words of the phone's line
                    line = ' '.join(word if x.split('=')[0] == word.split('=')[0] else x for x in line.split(' '))
                r = subprocess.run([sys.executable, '-B', os.path.abspath(__file__), 'run', kernel, line], capture_output=True, text=True, errors='replace')
                return r.returncode, r.stdout + r.stderr
        real = h['ep']
        h['ep'] = Ep()
        h['start'](KERNEL, a[1:])
    elif a[0] == 'attach':
        h['unlock']()
    elif a[0] == 'cut':
        h['cut']()
    else:
        h['steps'](a[1:])
else:
    sys.exit(__doc__)
