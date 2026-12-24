"""test_start.py [SRC]   what the daemon does with pictures and settings at a start, on the PC against a made-up phone in memory.
SRC: another daemon source, for example an older one; default is ../../daemon-src. Needs gcc and zlib. Runs one compiler at a time.

late     SpringBoard starts first and the settings come 60 s later
repair   the card cannot be read, a file cannot be put back, a save is damaged
storage  permanent storage, and a power cut at every step of the first start"""
import os
import shutil
import subprocess
import sys
import tempfile

T = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(T, '..', '..', 'daemon-src'))
GCC = shutil.which('gcc') or sys.exit('gcc is not in PATH')
FLAGS = {'creationflags': 0x40 | 0x08000000} if os.name == 'nt' else {}      # idle priority, no window
NAMES = ('malloc free memcpy memset fopen fread fwrite fputs fclose fflush fileno fsync ferror statfs access mkdir chmod chown lchown unlink rename '
         'symlink readlink lstat opendir readdir closedir').split()
FIRST = 'char d0 = 1; char b0;\n'
LAST = '''char d1 = 1; char b1; extern char d0, b0;
extern void *malloc(unsigned long long), *memcpy(void *, const void *, unsigned long long), abort(void);
void fresh(void){static char *kd,*kb;long long n=&d1-&d0,m=&b1-&b0;if(n<=0||m<1024)abort();
if(!kd){kd=malloc(n);kb=malloc(m);memcpy(kd,&d0,n);memcpy(kb,&b0,m);}else{memcpy(&d0,kd,n);memcpy(&b0,kb,m);}}
'''
CLOCK = '\nunsigned leo_ms(void) { static unsigned t; return t += 3; }\n'


def main(out):
    def cc(src, name, *more):
        obj = os.path.join(out, name)
        subprocess.run([GCC, '-std=gnu11', '-O1', '-fno-common', '-w', '-c', src, '-o', obj, *more], check=True, **FLAGS)
        return obj

    def write(name, text):
        path = os.path.join(out, name)
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        return path

    with open(os.path.join(T, 'test_save.c'), encoding='utf-8') as f:
        phone = f.read()

    def renamed(*names):
        t = phone
        for kind, name in names:
            a = '\n%s %s(' % (kind, name)
            assert t.count(a) == 1, a
            t = t.replace(a, '\n%s save_%s(' % (kind, name.replace('t_', '')))
        return t

    hooks = ('int', 'main'), ('int', 't_sysctl'), ('int', 't_rename')
    parts = {'late': renamed(*hooks, ('u32', 't_notify')), 'repair': renamed(*hooks) + CLOCK}
    # the variables of the two files lie between first.o and last.o; fresh() puts their first values back
    calls = ['-ffreestanding', '-fno-builtin', '-I', SRC, *['-D%s=t_%s' % (n, n) for n in NAMES], '-Dsysctlbyname=t_sysctl', '-Dnotify_post=t_notify']
    objects = [cc(write('first.c', FIRST), 'first.o'),
               *[cc(os.path.join(SRC, s), s + '.o', *calls) for s in ('save.c', 'pictures.c')],
               cc(write('last.c', LAST), 'last.o')]
    bad = 0
    for name in ('late', 'repair', 'storage'):
        if name == 'storage':
            obj = cc(write('storage.c', phone + CLOCK + 'void leo_location_keys(void) { }\n'), 'storage.o')
        else:
            part = write(name + '_phone.c', parts[name]).replace('\\', '/')
            obj = cc(os.path.join(T, 'test_%s.c' % name), name + '.o', '-DPHONE="%s"' % part)
        exe = os.path.join(out, name + '.exe')
        subprocess.run([GCC, '-static', '-o', exe, *objects, obj, '-lz'], check=True, **FLAGS)
        r = subprocess.run([exe], capture_output=True, text=True, timeout=900, **FLAGS)
        print('%s: exit %d\n%s' % (name, r.returncode, '\n'.join(dict.fromkeys(r.stdout.strip().split('\n')))[:3000]))
        bad |= r.returncode != 0
    print('FAILED' if bad else 'ALL OK')
    return int(bad)


with tempfile.TemporaryDirectory() as folder:
    code = main(folder)
sys.exit(code)
