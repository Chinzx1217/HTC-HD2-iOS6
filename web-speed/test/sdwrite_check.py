"""sdwrite_check.py SCRATCH-DIR   storage2\\sdfix\\card_test.c with one more behaviour of the controller (status 00000540 after a write, as on the
phone), run on the driver before and after kernel\\apply_sdwrite.py. Writes only into SCRATCH-DIR."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
out = os.path.abspath(sys.argv[1])
env = dict(os.environ, PATH=os.path.dirname(GCC) + os.pathsep + os.environ['PATH'])
t = open(W + r'\storage2\sdfix\card_test.c', encoding='utf-8').read()


def put(old, new):
    global t
    assert t.count(old) == 1, old
    t = t.replace(old, new)


put('static int bad_sector = -1;', 'static int bad_sector = -1, late_look, gone;')
put('\telse s |= 1U << 18;\n', '\telse if (!gone) s |= 1U << 18;\n')
put('\tcase 24: writing = 1;', '\tcase 24: gone = 0; writing = 1;')
put('reg[1] |= 1U << 8; writing = 0;\n', 'reg[1] |= 1U << 8 | 1U << 10; writing = 0; if (late_look > 0) { late_look--; gone = 1; }\n')
put('\tputs(bad ? ', '\tCASE("controller already at rest, status 00000540 (the phone)"); late_look = 1; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(!memcmp(disk[300], w, 512)); CHECK(reads_ok()); CHECK(!c.errors); TOOK();\n'
    '\tCASE("the same, and the card is busy 700 ms"); late_look = 1; busy_after_write = 700; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(!c.errors); CHECK(reads_ok()); CHECK(now - t > 700000000ULL); TOOK();\n\tputs(bad ? ')
result = []
for name in ('before', 'after'):
    d = out + '\\' + name
    os.makedirs(d, exist_ok=True)
    with open(A + r'\leo_sdcc.c', 'rb') as f, open(d + r'\leo_sdcc.c', 'wb') as g:
        old = f.read()
        g.write(old)
    if name == 'after':
        for mode in ('write', 'undo', 'write'):
            subprocess.run([sys.executable, '-B', W + r'\web-speed\kernel\apply_sdwrite.py', 'at', d, mode], check=True)
            assert (open(d + r'\leo_sdcc.c', 'rb').read() == old) == (mode == 'undo')
    open(d + r'\t.c', 'w', encoding='utf-8').write(t)
    subprocess.run([GCC, '-std=gnu99', '-O1', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + d, '-I' + A, d + r'\t.c', d + r'\leo_sdcc.c', '-o', d + r'\t.exe'], env=env, check=True)
    r = subprocess.run([d + r'\t.exe'], capture_output=True, text=True, timeout=120)
    print('==', name)
    print(r.stdout if name == 'after' else r.stdout[r.stdout.index('controller already'):])
    result.append(r.returncode)
sys.exit(print('ALL OK (before: fails as on the phone; after: passes)') if result == [1, 0] else 'FAILED')
