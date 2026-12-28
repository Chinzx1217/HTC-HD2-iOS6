"""check_bar.py   round trip of ..\\bar\\apply.py on a copy of b13\\f2\\daemon-src, then test_bar.c on the PC. Writes only cell\\data\\out. From cell\\auto\\v2\\ios."""
import ctypes
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
V2 = os.path.dirname(HERE)                             # cell\data
CELL = os.path.dirname(V2)
PICTURE = CELL + r'\auto\v2\ios\test_picture.c'
FROM = os.path.dirname(CELL) + r'\hd2-settings\b13\f2\daemon-src'
SRC = V2 + r'\out\bar-src'
os.makedirs(SRC, exist_ok=True)
for n in os.listdir(SRC):
    os.remove(SRC + '\\' + n)
for n in os.listdir(FROM):
    shutil.copyfile(FROM + '\\' + n, SRC + '\\' + n)


def run(*a):
    subprocess.run([sys.executable, '-B', V2 + r'\bar\apply.py', SRC, *a], check=True, stdout=subprocess.DEVNULL)


run('write')
run('undo')
assert sorted(os.listdir(SRC)) == sorted(os.listdir(FROM)) and all(open(SRC + '\\' + n, 'rb').read() == open(FROM + '\\' + n, 'rb').read() for n in os.listdir(FROM))
print('undo round trip: OK')
run('write')
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
T = V2 + r'\out\bar'
os.makedirs(T, exist_ok=True)
with open(T + r'\unit.c', 'w', encoding='utf-8') as f:
    f.write('#define fopen fake_fopen\n#define fread fake_fread\n#define fclose fake_fclose\n#include "%s/ios/test/bar_unit.c"\n' % CELL.replace('\\', '/'))
subprocess.run([GCC, '-c', '-std=gnu11', '-O1', '-fno-builtin', '-Wall', '-Wno-pointer-to-int-cast', '-Wno-builtin-declaration-mismatch', '-DP=new_', '-DFILE_="%s/statusbar.c"' % SRC.replace('\\', '/'),
                '-I', SRC, '-o', T + r'\new.o', T + r'\unit.c'], env=env, check=True)
subprocess.run([GCC, '-std=gnu11', '-O1', '-fno-builtin', '-Wall', '-Wno-pointer-to-int-cast', '-I', SRC, '-I', os.path.dirname(PICTURE), '-I', CELL, '-static', '-o', T + r'\test_bar.exe', HERE + r'\test_bar.c', T + r'\new.o'], env=env, check=True)
r = subprocess.run([T + r'\test_bar.exe'], capture_output=True, encoding='utf-8', timeout=120, env=env)
print('test_bar:', r.stdout.strip())
subprocess.run([GCC, '-std=gnu11', '-O1', '-fno-builtin', '-Wall', '-Wno-unused-function', '-Wno-builtin-declaration-mismatch', '-I', SRC, '-static', '-o', T + r'\test_picture.exe', PICTURE], env=env, check=True)
p = subprocess.run([T + r'\test_picture.exe'], capture_output=True, encoding='utf-8', timeout=60, env=env)
print('test_picture:', p.stdout.strip())
sys.exit(r.returncode or p.returncode)
