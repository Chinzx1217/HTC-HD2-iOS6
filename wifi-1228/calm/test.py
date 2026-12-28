"""test.py   leo_wifi_calm.h on the PC; then the patched files with the phone's compiler, syntax only, if syntax.py is asked for: test.py syntax"""
import os, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__))
env = dict(os.environ, PATH=r'E:\Tools\msys64\usr\bin' + os.pathsep + os.environ['PATH'])
exe = H + r'\t.exe'
try:
    subprocess.run([r'E:\Tools\msys64\usr\bin\gcc.exe', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-long-long', '-I.', 'test.c', '-o', 't.exe'], env=env, cwd=H, check=True)
    r = subprocess.run([exe], env=env).returncode
finally:
    if os.path.exists(exe):
        os.remove(exe)
sys.exit(r)
