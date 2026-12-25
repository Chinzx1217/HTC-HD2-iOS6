"""run_test.py SCRATCH-DIR [RUNS] [SEEDS] [ENGINE-DIR]   builds chain_test (kernel's vfs_journal.c and leo_persist.c as they are in the tree, or in ENGINE-DIR) and runs it,
then with a storage that is too small, then checks that planted faults are noticed. Writes only into SCRATCH-DIR. Idle priority."""
import os
import subprocess
import sys

T = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(T))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
S = os.path.abspath(sys.argv[1])
RUNS, SEEDS = (int(x) for x in (sys.argv[2:4] + ['40', '6'][len(sys.argv) - 2:])[:2])
BIN = r'E:\Tools\msys64\usr\bin'                       # 64-bit "long", as the journal code expects pointers to fit into it
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
IDLE = 0x40 | 0x08000000
os.makedirs(S, exist_ok=True)


def text(path):
    with open(path, encoding='utf-8', errors='surrogateescape') as f:
        return f.read()


E = os.path.abspath(sys.argv[4]) + '\\' if len(sys.argv) > 4 else A
JOURNAL, PERSIST = text(X + r'\bsd\vfs\vfs_journal.c'), text(E + 'leo_persist.c')
KEEPS = 'p->keep' in PERSIST                             # the engine that holds slots back for the journal


def build(name, journal=JOURNAL, persist=PERSIST, keep=KEEPS):
    d = S + '\\' + name
    os.makedirs(d, exist_ok=True)
    for n, t in (('vfs_journal.c', journal), ('vfs_journal.h', text(X + r'\bsd\vfs\vfs_journal.h').replace(' __attribute__((section("__TEXT, initcode")))', '')), ('leo_persist.c', persist), ('leo_persist.h', text(E + 'leo_persist.h')),
                 ('chain_test.c', text(T + r'\chain_test.c'))):
        with open(d + '\\' + n, 'w', encoding='utf-8', errors='surrogateescape', newline='\n') as f:
            f.write(t)
    shim = '-I' + T.replace('\\', '/') + '/shim'
    cc = [BIN + r'\gcc.exe', '-std=gnu99', '-O2', '-g', '-I.', shim] + ['-DPV_KEEP=1024'] * keep
    for more in (['-w', '-c', 'vfs_journal.c'], ['-Wall', '-Wextra', '-Werror', '-c', 'leo_persist.c'], ['-Wall', '-Wextra', '-c', 'chain_test.c'], ['vfs_journal.o', 'leo_persist.o', 'chain_test.o', '-o', 't.exe']):
        r = subprocess.run(cc + more, cwd=d, env=env, creationflags=IDLE, capture_output=True, text=True)
        if r.returncode or r.stderr.strip():
            print(r.stderr[:3000])
        if r.returncode:
            sys.exit('BUILD FAILED')
    return d + r'\t.exe'


def run(exe, ops, seed, runs, more=600):
    r = subprocess.run([exe, ops.replace('\\', '/'), str(seed), str(runs), str(more)], env=env, creationflags=IDLE, capture_output=True, text=True, timeout=3000)
    return r.returncode, (r.stdout + r.stderr).strip()


bad, exe, OPS = 0, build('real'), []
for seed in range(1, SEEDS + 1):
    OPS.append(S + r'\ops%d.bin' % seed)
    r = subprocess.run([sys.executable, '-B', T + r'\gen.py', OPS[-1], str(seed), '120'], creationflags=IDLE, capture_output=True, text=True)
    print(r.stdout.strip(), r.stderr.strip()[-1500:])
    if r.returncode:
        sys.exit('gen.py FAILED')
    code, out = run(exe, OPS[-1], seed, RUNS)
    print(code, out, flush=True)
    bad |= code
for name, e in (('nothing held back', build('nokeep', keep=False)), ('1024 slots held back', exe))[:1 + KEEPS]:
    print('--- storage too small for everything, ' + name)
    for seed, ops in enumerate(OPS if e == exe else OPS[:1], 1):
        for small in (-1100, -1800):
            code, out = run(e, ops, seed, RUNS, small)
            print(small, code, out[-420:], flush=True)
            if e == exe:
                bad |= code or ', 0 starts could not' not in out
FAULTS = {
    'journal: header written before the transaction': ('j', '\t\tif (jnl->write_header_failed == FALSE)\n\t\t\tret = write_journal_data', '\t\tif (jnl->write_header_failed == FALSE) {\n\t\t\toff_t keep = jnl->jhdr->end, at = end + amt; if (at >= jnl->jhdr->size) at = at - jnl->jhdr->size + jnl->jhdr->jhdr_size;\n\t\t\tjnl->jhdr->end = at; write_journal_header(jnl, 0, tr->sequence_num); jnl->jhdr->end = keep; }\n\t\tif (jnl->write_header_failed == FALSE)\n\t\t\tret = write_journal_data'),
    'journal: a transaction is given up before its blocks are out': ('j', 'if ((amt_flushed + bufsize) < total_bytes) {', 'if (0) {'),
    'journal: nothing is played back': ('j', '} else if (replay_journal(jnl) != 0) {', '} else if ((jnl->jhdr->start = jnl->jhdr->end) == 0) {'),
    'storage: old slot given back before the commit': ('p', '\t\tc->old = p->map[page];\n', '\t\tc->old = p->map[page];\n\t\tif (c->old) { free_slot(p, c->old - 1U); c->old = 0; }\n'),
}
for name, (where, a, b) in FAULTS.items():
    src = JOURNAL if where == 'j' else PERSIST
    assert src.count(a) == 1, (name, src.count(a))
    src = src.replace(a, b)
    e = build('fault', journal=src) if where == 'j' else build('fault', persist=src)
    for seed, ops in enumerate(OPS, 1):
        code, out = run(e, ops, seed, RUNS)
        if code:
            break
    print('planted fault "%s": %s' % (name, 'noticed' if code else 'NOT NOTICED'), out.splitlines()[-1][:160] if code else '', flush=True)
    bad |= not code
print('FAILED' if bad else 'ALL OK')
sys.exit(1 if bad else 0)
