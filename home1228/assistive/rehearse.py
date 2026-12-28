r"""rehearse.py ROOTFS.HFS HD2DATA.BIN [more HD2DATA.BIN]   card_assistive.py on copies in a temporary folder, through into_storage.py, as on the card:
plan, write, again, storage check, another change in between, --old, again. All 71 pictures compared each time. The first HD2DATA.BIN that fits the
ROOTFS.HFS is taken. The two sources are only read. The copies are deleted at the end, also after a failure. Waits for 3 GB of free RAM."""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(S))
T = r'D:/scratch\emu-home'
J = r'E:\Tools\HEAVY-JOB.txt'
ME = b'HD2 home, card rehearsal AssistiveTouch on C: (Idle, 1 process), pid %d, %s\r\n' % (os.getpid(), time.strftime('%H:%M').encode())
sys.path[:0] = [W + r'\cydia\tools', W + r'\wifi-panel\tools', W + r'\storage2', W + r'\tools', W + r'\music']
APP = '/System/Library/CoreServices/AssistiveTouch.app/'
BASE, DATA = T + r'\ROOTFS.HFS', T + r'\HD2DATA.BIN'
OTHER = '''"""a small other change"""
import os, sys
sys.path.insert(0, %r)
import steps as s
def plan(c, _a):
    if c.look(%r): return None
    c.file(%r, b'between', 0, 0, 0o644)
    return 'one small file'
s.run(__doc__, plan)
''' % (W + r'\cell\calls\ios', '/usr/local/libexec/leo-between', '/usr/local/libexec/leo-between')


class M(ctypes.Structure):
    _fields_ = [('n', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(k, ctypes.c_uint64) for k in 'tp ap tf af tv av ae'.split()]


def ram():
    m = M()
    m.n = ctypes.sizeof(m)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
    return m.ap / 2**30


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def call(*args, undo=None, good=0):
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1')
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = T + '\\' + undo
    r = subprocess.run([sys.executable, '-B', '-X', 'utf8', *args], capture_output=True, text=True, encoding='utf-8', errors='replace', env=env)
    text = (r.stdout + r.stderr).replace(APP, '').strip()
    print('>>', ' '.join(os.path.basename(a) for a in args), '->', r.returncode, '\n  ', text[-700:], flush=True)
    assert r.returncode == good, 'exit code'
    return text


def pictures(which):
    import hfs
    import persist as P
    with open(S + r'\out\table.json') as f:
        table = json.load(f)
    place = P.Place(T)
    v = P.View(place.base(), place.open(), journal=False)
    P.replay(v)
    vol = hfs.Volume(v)
    for n, pair in table.items():
        assert hashlib.sha256(vol.read_file(APP + n)).hexdigest() == pair[which], n
    print('   all %d pictures are %s' % (len(table), ("Apple's", 'the new ones')[which]), flush=True)
    v.close()


def main():
    step, into, persist = S + r'\card_assistive.py', W + r'\cell\calls\card\into_storage.py', W + r'\cydia\tools\persist.py'
    shutil.copyfile(sys.argv[1], BASE)
    first = sha(BASE)
    for d in sys.argv[2:]:
        shutil.copyfile(d, DATA)
        r = subprocess.run([sys.executable, '-B', persist, 'info', T], capture_output=True, text=True, errors='replace')
        print(d, '\n  ', r.stdout.strip(), r.stderr.strip()[-300:], flush=True)
        if 'the one it was made for' in r.stdout:
            break
    else:
        sys.exit('none of the HD2DATA.BIN fits')
    if 'MOVED' in r.stdout:
        call(persist, 'adopt', T, '--write')
    pictures(0)
    assert 'PLAN OK' in call(into, 'run', step, BASE)
    pictures(0)
    assert 'READ BACK OK' in call(into, 'run', step, BASE, '--write', undo='u1')
    pictures(1)
    assert 'already installed' in call(into, 'run', step, BASE)
    call(persist, 'check', T)
    with open(T + r'\between.py', 'w', encoding='utf-8') as f:
        f.write(OTHER)
    assert 'READ BACK OK' in call(into, 'run', T + r'\between.py', BASE, '--write', undo='u2')
    pictures(1)
    assert 'READ BACK OK' in call(into, 'run', step, BASE, '--write', '--old', undo='u3')
    pictures(0)
    assert 'already installed' in call(into, 'run', step, BASE, '--old')
    call(persist, 'check', T)
    assert sha(BASE) == first
    print('ALL OK, ROOTFS.HFS untouched', time.strftime('%H:%M:%S'))


end = time.time() + 1500
while ram() < 3:
    if time.time() > end:
        sys.exit('NOT STARTED: only %.1f GB RAM free for 25 minutes' % ram())
    time.sleep(3)
os.makedirs(T)                                              # must not exist
with open(J, 'ab') as f:
    f.write(ME)
try:
    print('start', time.strftime('%H:%M:%S'), flush=True)
    main()
finally:
    gone = 0
    for n in ('ROOTFS.HFS', 'HD2DATA.BIN', 'between.py', 'u1', 'u2', 'u3'):
        p = T + '\\' + n
        if os.path.exists(p):
            gone += os.path.getsize(p)
            os.remove(p)
    if not os.listdir(T):
        os.rmdir(T)
    print('deleted %.1f GB of copies; left over: %s' % (gone / 2**30, os.path.exists(T)))
    with open(J, 'rb') as f:
        b = f.read()
    with open(J, 'wb') as f:
        f.write(b.replace(ME, b''))
