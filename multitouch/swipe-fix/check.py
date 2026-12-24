"""check.py SCRATCH-DIR [TEST.cpp ...]   builds the PC tests of this folder against the touch code in the kernel tree
(read only) and runs them. Writes only into SCRATCH-DIR."""
import os
import subprocess
import sys

M = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(M))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])


def cut_inc(text):
    t = text.decode('latin1').replace('\r\n', '\n')

    def cut(a, b):
        return t[t.index(a):t.index(b, t.index(a))]
    s = cut('static int leoTouchFast=-1;', 'class IOS7LeoHIDQueue') + cut('void IOHIDEventService::tick(', '/* The green call key')
    s += cut('void IOHIDEventService::poll(void)', 'bool IOHIDEventService::claim(')
    # keys and standby are not part of the model: awake, no key held
    s = s.replace('service->buttonState.candidate', '0U')
    # poll() reads the argument once per boot; every test case is a new boot
    assert s.count(' static int tapLimit=-1;\n') == 1
    s = s.replace(' static int tapLimit=-1;\n', ' int tapLimit=-1;\n')
    return 'static uint32_t ios6leo_sb_wait(unsigned,uint32_t ms){return ms;}\n' + s


def build(out, test, text, defs=()):
    os.makedirs(out, exist_ok=True)
    with open(out + r'\cut.inc', 'w', encoding='latin1') as f:
        f.write(cut_inc(text))
    exe = out + '\\' + os.path.basename(test)[:-4] + '.exe'
    r = subprocess.run([GXX, '-std=gnu++17', '-static', '-O1', '-w', '-fpermissive', '-DPATCHED', *defs, '-I' + out, '-I' + A, M + '\\' + test, '-o', exe],
                       env=env, capture_output=True, text=True, creationflags=0x40)
    if r.returncode:
        sys.exit('PC compile FAILED\n' + r.stderr[-2500:])
    return exe


def run(exe):
    r = subprocess.run([exe], env=env, capture_output=True, text=True, creationflags=0x40)
    print(r.stdout)
    if r.returncode:
        sys.exit('TEST FAILED')


if __name__ == '__main__':
    with open(A + r'\IOS7LeoHIDTouch.cpp', 'rb') as f:
        tree = f.read()
    for t in sys.argv[2:] or ['small_test.cpp']:
        run(build(os.path.abspath(sys.argv[1]), t, tree))
