"""test_gps.py   PC test of the GPS switch: daemon part (mem\\daemon\\gps.c) and page logic (mem\\panel\\hd2s_gps.c). Small; idle; BUILD.lock as in tools\\buildlock.py."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
M = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(M) + r'\tools')
import buildlock  # noqa: E402
if buildlock.held():
    sys.exit('out\\BUILD.lock is there')
GCC, OUT, SRC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe', M + r'\out\test', M + r'\daemon-src'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
names = '''lstat fopen fread fwrite fclose chown chmod unlink rename CFDataCreate CFDataGetBytePtr CFDataGetLength CFPropertyListCreateWithData CFPropertyListCreateData
CFStringCreateWithCString CFDictionaryGetValue CFDictionaryCreateMutableCopy CFDictionarySetValue CFEqual CFGetTypeID CFDictionaryGetTypeID CFNumberGetTypeID
CFNumberIsFloatType CFNumberGetValue CFRelease'''.split()
os.makedirs(OUT, exist_ok=True)
k = dict(env=env, creationflags=0x40 | 0x08000000)
subprocess.run([GCC, '-std=gnu11', '-O1', '-ffreestanding', '-fno-builtin', '-Wall', '-Wextra', '-Wno-unused-parameter', *['-D%s=p_%s' % (n, n) for n in names],
                '-Dsysctlbyname=p_sysctl', '-I', SRC, '-c', M + r'\daemon\gps.c', '-o', OUT + r'\gps.o'], check=True, **k)
subprocess.run([GCC, '-std=gnu11', '-O1', '-Wall', '-I', M + r'\panel', '-I', M + r'\kernel', '-static', '-o', OUT + r'\test_gps.exe', M + r'\test\test_gps.c',
                M + r'\panel\hd2s_gps.c', OUT + r'\gps.o'], check=True, **k)
bad = 0
for a in ('', 'again', 'refused', 'old', 'keys'):
    r = subprocess.run([OUT + r'\test_gps.exe', a], capture_output=True, text=True, timeout=60, **k)
    print('==', a or 'normal')
    print(r.stdout.strip(), '\nexit', r.returncode)
    bad |= r.returncode
sys.exit(bad)
