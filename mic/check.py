"""check.py SCRATCH   before apply only: write/undo round trip of apply.py on copies in the new folder SCRATCH, then a
phone compile check of the changed files. Changes nothing in the tree."""
import hashlib, os, shutil, subprocess, sys
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = sys.argv[1] + '\\micwork'
A = r'xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
F = [A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoAudio.h', r'usb-serial\IOS6LeoUSBSerial.cpp']
for f in F + [r'mic\apply.py', r'mic\src\capture.inc']:
    os.makedirs(os.path.dirname(S + '\\' + f), exist_ok=True)
    shutil.copyfile(W + '\\' + f, S + '\\' + f)
def state():
    return [hashlib.sha256(open(S + '\\' + f, 'rb').read()).hexdigest() for f in F]
def run(*a):
    r = subprocess.run([sys.executable, '-B', S + r'\mic\apply.py', *a], capture_output=True, text=True)
    print(*a, r.returncode, r.stdout.strip().replace('\n', ' | '), r.stderr.strip())
h = state()
run('all', 'write'); run('all', 'undo'); print('as before:', state() == h)
run('mic', 'write'); run('pacmark', 'write'); run('mic', 'undo'); run('pacmark', 'undo'); print('as before:', state() == h)
run('all', 'write')
N = A + 'IOS6LeoUSBSerial.cpp'                         # beside the changed header, as in the build
shutil.copyfile(S + '\\' + F[2], S + '\\' + N)
for f in (F[0], N):
    subprocess.run([sys.executable, '-B', W + r'\mic\tools\kcheck.py', S + '\\' + f])
for f in F + [N, r'mic\apply.py', r'mic\src\capture.inc']:
    os.remove(S + '\\' + f)
