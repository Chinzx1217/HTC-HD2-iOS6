"""check.py NEW-SCRATCH-DIR   on a copy of the one file: apply, undo (same bytes), second write refused, then the phone's compile before and after.
The shared tree is only read."""
import os
import re
import shlex
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True
import apply  # noqa: E402

W, out = apply.W, os.path.abspath(sys.argv[1])
X = W + r'\xnu-hd2\xnu'
os.makedirs(out)
tree = out + r'\tree'
os.makedirs(os.path.dirname(tree + apply.SRC))
shutil.copyfile(X + apply.SRC, tree + apply.SRC)
first = apply.read(tree + apply.SRC)


def step(*a):
    r = subprocess.run([sys.executable, '-B', apply.ME + r'\apply.py', *a], env=dict(os.environ, SS2_TREE=tree), capture_output=True, text=True)
    print(' '.join(a) or 'check', '->', r.returncode, (r.stdout + r.stderr).strip().replace('\n', ' | '))
    return r.returncode


assert step('undo', 'my-lock') and apply.read(tree + apply.SRC) == first
assert not step()
assert not step('write', 'my-lock') and apply.read(tree + apply.SRC) != first
second = apply.read(tree + apply.SRC)
assert step('write', 'my-lock') and apply.read(tree + apply.SRC) == second
assert not step('undo', 'my-lock') and apply.read(tree + apply.SRC) == first
print('apply / undo on the copy: OK')
name = 'IOS7LeoDisplay.cpp'
source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
part = re.sub(r'for name in sys.argv.*?:\n', 'for name in (%r,):\n' % name, part, count=1)
for word, text in (('before', first), ('after', second)):
    d = out + '\\' + word
    os.makedirs(d)
    with open(d + '\\' + name, 'wb') as f:
        f.write(text)
    env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=d, A=os.path.dirname(X + apply.SRC),
               R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
    exec(part, env)
    print(word, 'FAILED' if env['failed'] else 'OK', os.path.getsize(d + '\\' + name + '.o'))
