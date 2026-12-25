"""check.py [SRC-DIR]   patch + undo round trip on a copy of the newest source of leo-wifi-dhcp (b13\\f2\\daemon-src, only read), then the PC
test: old and patched statusbar.c side by side. Writes only cell\\ios\\out. Idle, one compiler at a time."""
import ctypes
import importlib.util
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
IOS = os.path.dirname(HERE)
CELL, W = os.path.dirname(IOS), os.path.dirname(os.path.dirname(IOS))
FROM = sys.argv[1] if sys.argv[1:] else W + r'\hd2-settings\b13\f2\daemon-src'
SRC = IOS + r'\out\daemon-src'
os.makedirs(SRC, exist_ok=True)
for n in os.listdir(SRC):
    os.remove(SRC + '\\' + n)
for n in os.listdir(FROM):
    shutil.copyfile(FROM + '\\' + n, SRC + '\\' + n)


def run(*a):
    subprocess.run([sys.executable, '-B', HERE + r'\apply.py', SRC, *a], check=True, stdout=subprocess.DEVNULL)


run('write')
run('undo')
assert sorted(os.listdir(SRC)) == sorted(os.listdir(FROM)) and all(open(SRC + '\\' + n, 'rb').read() == open(FROM + '\\' + n, 'rb').read() for n in os.listdir(FROM))
print('undo round trip: OK')
run('write')
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
T, objects = IOS + r'\out\bar', []
os.makedirs(T, exist_ok=True)
with open(T + r'\unit_new.c', 'w', encoding='utf-8') as f:
    f.write('#include "bar_unit.c"\nconst char *new_word_of(const struct leo_cell_state *s, const char *language, unsigned char *m)\n{\n'
            '\t(void)cell_bar((unsigned *)(void *)m, s, 0, 0, language);\n\treturn (const char *)m + 0x7c;\n}\n')
for name, file, folder in (('old_', IOS + r'\test\bar_unit.c', FROM), ('new_', T + r'\unit_new.c', SRC)):
    objects.append(T + '\\' + name + '.o')
    subprocess.run([GCC, '-c', '-std=gnu11', '-O1', '-fno-builtin', '-Wall', '-Wno-pointer-to-int-cast', '-Wno-builtin-declaration-mismatch', '-DP=' + name,
                    '-DFILE_="%s/statusbar.c"' % folder.replace('\\', '/'), '-I', folder, '-I', IOS + r'\test', '-o', objects[-1], file], env=env, check=True)
subprocess.run([GCC, '-std=gnu11', '-O1', '-fno-builtin', '-Wall', '-Wno-pointer-to-int-cast', '-I', CELL, '-I', IOS + r'\test', '-static', '-o', T + r'\test_bar.exe',
                IOS + r'\test\test_bar.c', *objects], env=env, check=True)
r = subprocess.run([T + r'\test_bar.exe'], capture_output=True, encoding='utf-8', timeout=120, env=env)
print('test_bar:', r.stdout.strip())
sys.exit(r.returncode)
