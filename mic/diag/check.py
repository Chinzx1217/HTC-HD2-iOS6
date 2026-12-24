"""check.py SCRATCH   PC checks of the microphone in the folder SCRATCH; changes nothing in the tree.
1. apply.py write / undo on copies gives back the same bytes   2. both kernel files compile for the phone (syntax and warnings)
3. mic_test.cpp: the real capture code and the plug-in's real mic_read() with a DSP made up on the PC"""
import hashlib
import os
import re
import shutil
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
S = os.path.join(os.path.abspath(sys.argv[1]), 'miccheck')
A = r'xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
F = [A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoAudio.h', r'usb-serial\IOS6LeoUSBSerial.cpp']
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
IDLE = 0x40
for f in F + [r'mic\diag\apply.py']:
    os.makedirs(os.path.dirname(S + '\\' + f), exist_ok=True)
    shutil.copyfile(W + '\\' + f, S + '\\' + f)
already = 'ios6leo_audio_mic_line' in open(S + '\\' + F[1], encoding='latin1').read()
bad = 0


def state():
    return [hashlib.sha256(open(S + '\\' + f, 'rb').read()).hexdigest() for f in F]


def run(mode):
    r = subprocess.run([sys.executable, '-B', S + r'\mic\diag\apply.py', mode], capture_output=True, text=True)
    print(mode, r.returncode, r.stdout.strip().replace('\n', ' | '), r.stderr.strip(), flush=True)
    return r.returncode


h = state()
for m in ('undo', 'write') if already else ('write', 'undo'):
    bad |= run(m)
print('ROUND TRIP', 'same bytes' if state() == h else 'DIFFERENT', flush=True)
bad |= state() != h
if not already:
    bad |= run('write')
shutil.copyfile(S + '\\' + F[2], S + '\\' + A + 'IOS6LeoUSBSerial.cpp')
for f in (F[0], A + 'IOS6LeoUSBSerial.cpp'):
    bad |= subprocess.run([sys.executable, '-B', W + r'\mic\tools\kcheck.py', S + '\\' + f]).returncode

T = S + r'\test'
os.makedirs(T, exist_ok=True)
code = open(S + '\\' + F[0], encoding='utf-8', newline='').read().replace('\r\n', '\n')
a, b = code.index('/* ---- capture beside playback'), code.index('static bool audio_try_lock(void)\n{')
open(T + r'\capture.inc', 'w', encoding='utf-8').write(code[a:b])
names = r'IOCTL_\w+|FORMAT_PCM|DEVICE_\w+|ADIE_\w+|AUDIO_OP_\w+|PCOM_CLK_\w+|MIC_\w+'
lines = [x for x in code[:a].split('\n') if re.match(r'#define (%s) ' % names, x)]
enums = [m for m in re.findall(r'enum ?\{[^}]*\};', code[:a]) if re.search(r'PCOM_CLK|AUDIO_OP_|ADIE_OP_|MIC_RATE', m)]
open(T + r'\defines.inc', 'w', encoding='utf-8').write('\n'.join(lines + enums) + '\n')
hal = open(W + r'\mic\src\leohal.c', encoding='utf-8').read().replace('\r\n', '\n')
a = hal.index('static void mic_read(')
open(T + r'\mic_read.inc', 'w', encoding='utf-8').write(hal[a:hal.index('\n}\n', a) + 3])
env = dict(os.environ, PATH=os.path.dirname(GXX) + ';' + os.environ['PATH'])
r = subprocess.run([GXX, '-std=gnu++17', '-O1', '-w', '-static', '-D_USE_MATH_DEFINES', '-I' + T, '-I' + S + '\\' + A, '-o', T + r'\mic_test.exe',
                    os.path.dirname(os.path.abspath(__file__)) + r'\mic_test.cpp'], env=env, creationflags=IDLE)
test = r.returncode or subprocess.run([T + r'\mic_test.exe'], creationflags=IDLE).returncode
print('PC TEST', 'OK' if not test else 'FAILED %d' % test)
print('ALL', 'OK' if not (bad or test) else 'NOT OK')
shutil.rmtree(S)
sys.exit(1 if bad or test else 0)
