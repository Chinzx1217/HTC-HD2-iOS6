"""check2.py SCRATCH-DIR   gauge_test.cpp with the final state (B2 transport + recovering sensor headers), and with the
withdrawn transport of apply.py, which must fail. Writes only into SCRATCH-DIR; independent of the state of the tree."""
import os
import subprocess
import sys

sys.stdout.reconfigure(line_buffering=True)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply  # noqa: E402

W, out = apply.W, os.path.abspath(sys.argv[1])
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])


def edit(text, name):
    """the text with the edits of apply.py, whether they are in it or not"""
    text = text.replace(b'\r\n', b'\n')
    for n, a, b in apply.EDITS:
        if n == name and text.count(b.encode()) != 1:
            assert text.count(a.encode()) == 1, a
            text = text.replace(a.encode(), b.encode())
    return text


def read(p):
    with open(p, 'rb') as f:
        return f.read()


b2 = read(W + r'\b2\m' + apply.A + apply.BUS)
accel = edit(read(W + apply.A + apply.ACC), apply.ACC)
host = open(W + r'\accel\tools\host_test.cpp', encoding='utf8').read().split('// ---- microP + BMA150 ----')[0]
i = host.index('struct LeoTouchState {')
j = host.index('class IOS6LeoAccelService;')
host = host[:i] + '#include "IOS7LeoTouchTransport.h"\n' + host[j:]  # the real state and error numbers
bad = 0
for name, bus, good in (('final', b2, True), ('withdrawn', edit(b2, apply.BUS), False)):
    d = out + '\\' + name
    os.makedirs(d, exist_ok=True)
    for n, t in (('transport.inc', bus), (apply.ACC, accel), ('mock.h', host.encode()), ('IOS7LeoTouchTransport.h', read(W + r'\b2\m' + apply.A + 'IOS7LeoTouchTransport.h'))):
        with open(d + '\\' + n, 'wb') as f:
            f.write(t)
    subprocess.run([GXX, '-std=c++17', '-static', '-w', '-fpermissive', '-iquote', d, H + r'\gauge_test.cpp', '-o', d + r'\t.exe'], env=env, check=True, creationflags=0x40)
    for a in ('silent', 'mute'):
        r = subprocess.run([d + r'\t.exe', a], env=env, capture_output=True, text=True, creationflags=0x40)
        print('----', name, a, 'exit', r.returncode, '\n' + r.stdout + r.stderr)
        bad |= good and r.returncode != 0
        if name == 'withdrawn' and a == 'mute' and r.returncode == 0:
            print('THE TEST DOES NOT CATCH THE FAULT OF 12:31')
            bad = 1
sys.exit('FAILED' if bad else print('ALL CHECKS OK'))
