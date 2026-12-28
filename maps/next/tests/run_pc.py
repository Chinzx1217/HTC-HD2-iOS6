"""run_pc.py [TLS.c [gcc arguments ...]]      compiles and runs the PC tests with msys gcc (POSIX), idle priority. Output in out\\."""
import ctypes
import os
import subprocess
import sys
import time
import urllib.request

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(H)
os.makedirs('out', exist_ok=True)
env = dict(os.environ, PATH=r'E:\Tools\msys64\usr\bin' + os.pathsep + os.environ['PATH'])
GCC = [r'E:\Tools\msys64\usr\bin\gcc.exe', '-std=gnu11', '-D_GNU_SOURCE', '-O1', '-g', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Werror']
MBED = '../../web/dl/mbedtls-3.6.8'
tls = ['app/tls_none.c']
if sys.argv[1:2] == ['mbed']:                               # run_pc.py mbed [URL ...]: with the real TLS library, and these addresses are asked
    objs = 'out/pc-web'
    os.makedirs(objs, exist_ok=True)
    opt = ['-O2', '-w', '-Iapp', '-I' + MBED + '/include', '-I../../web/tls', '-DMBEDTLS_CONFIG_FILE=<hd2_mbedtls_config.h>']
    tls = opt + ['app/tls_mbed.c', '../../web/tls/hd2_port.c', 'tests/random_pc.c']


def run(*a):
    r = subprocess.run(a, env=env, capture_output=True, text=True, errors='replace')
    if (r.stdout + r.stderr).strip():
        print((r.stdout + r.stderr).strip()[:4000])
    if r.returncode:
        sys.exit('FAILED: %s (%d)' % (' '.join(a)[:200], r.returncode))


if tls[0] == '-O2':
    todo = [f for f in os.listdir(MBED + '/library') if f.endswith('.c')]
    for f in todo:
        if not os.path.exists(objs + '/' + f + '.o'):
            run(*GCC, *opt, '-c', MBED + '/library/' + f, '-o', objs + '/' + f + '.o')
        tls.append(objs + '/' + f + '.o')

if tls[0] == '-O2':
    P256 = MBED + '/3rdparty/p256-m/'
    tls += ['-I' + MBED + '/library', '-I' + P256, '-I' + P256 + 'p256-m', '-I' + P256 + 'p256-m/p256-m', P256 + 'p256-m_driver_entrypoints.c', P256 + 'p256-m/p256-m.c']

if sys.argv[1:3] == ['mbed', 'name']:                       # only: is a certificate for another name refused?
    run(*GCC, 'tests/name_test.c', 'app/core.c', *[t for t in tls if t != 'app/tls_mbed.c'], '-lm', '-o', 'out/name_test.exe')
    run(H + r'\out\name_test.exe')
    sys.exit()

run(*GCC, 'tests/core_test.c', 'app/core.c', '-lm', '-o', 'out/core_test.exe')
run(H + r'\out\core_test.exe')
run(*GCC, 'tests/http_test.c', 'app/http.c', 'app/core.c', *tls, '-lm', '-o', 'out/http_test.exe')
s = subprocess.Popen([sys.executable, '-B', 'tests/server.py', '8471', '120'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=0x08000040)
try:
    for _ in range(60):                                     # this PC is busy: until the server really answers
        try:
            urllib.request.urlopen('http://127.0.0.1:8471/plain', timeout=2).read()
            break
        except OSError:
            time.sleep(0.5)
    run(H + r'\out\http_test.exe', 'http://127.0.0.1:8471')
finally:
    s.terminate()
if sys.argv[2:]:
    run(H + r'\out\http_test.exe', '-', *sys.argv[2:])
