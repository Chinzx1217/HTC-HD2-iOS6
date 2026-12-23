"""Rebuild single QEMU source files and relink, without ninja.

The build tree was configured under a drive letter that is no longer mapped,
so ninja wants to regenerate everything. The compile and link commands
themselves are relative, and are taken from build.ninja here.

  qemu_relink.py OUT.exe hw_arm_htcleo_bcm4329.c [more object stems]
"""
import os
import re
import subprocess
import sys

B = 'X:/qemu/build'
os.chdir(B)
os.environ['PATH'] = r'E:\Tools\msys64\ucrt64\bin;E:\Tools\msys64\usr\bin;' + os.environ['PATH']
CC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
text = open('build.ninja', encoding='utf-8').read().replace('$\n', '')


def edge(target):
    m = re.search(r'^build ' + re.escape(target) + r':([^\n]*)\n((?: [^\n]*\n)*)', text, re.M)
    if not m:
        raise SystemExit('no build edge for ' + target)
    deps = m.group(1).replace('$:', ':').replace('$ ', '\0').split()
    v = dict(l.strip().split(' = ', 1) for l in m.group(2).splitlines() if ' = ' in l)
    ins = []
    for d in deps[1:]:
        if d in ('|', '||'):
            break
        ins.append(d.replace('\0', ' '))
    return ins, {k: x.replace('$:', ':').replace('$ ', ' ') for k, x in v.items()}


def split(args):
    return [a.replace('\\"', '"') for a in re.findall(r'(?:[^\s"]|"(?:\\.|[^"])*")+', args)]


def unquote(a):
    return re.sub(r'(?<!\\)"', '', a).replace('\\"', '"')


out = sys.argv[1]
for stem in sys.argv[2:]:
    obj = 'libsystem_arm.a.p/%s.obj' % stem
    ins, v = edge(obj)
    args = [unquote(a) for a in re.findall(r'(?:[^\s"]|"(?:\\.|[^"])*")+', v['ARGS'])]
    print('cc', ins[0], flush=True)
    if subprocess.run([CC, '-m64'] + args + ['-o', obj, '-c', ins[0]]).returncode:
        raise SystemExit('compile failed')
ins, v = edge('qemu-system-arm.exe')
missing = [i for i in ins if not os.path.exists(i)]
if missing:
    raise SystemExit('missing link inputs: %s' % missing[:5])
rsp = 'relink.rsp'
with open(rsp, 'w', encoding='utf-8') as f:
    f.write('-o "%s"\n%s\n%s\n' % (out.replace('\\', '/'), '\n'.join('"%s"' % i for i in ins), v['LINK_ARGS']))
r = subprocess.run([CC, '-m64', '@' + rsp])
os.unlink(rsp)
if r.returncode:
    raise SystemExit('link failed')
subprocess.run([r'E:\Tools\msys64\ucrt64\bin\strip.exe', out], check=True)
print('linked', out, os.path.getsize(out))
