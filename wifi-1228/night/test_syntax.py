"""test_syntax.py   the changed kernel files through the phone's compiler (syntax only). The tree is only read."""
import importlib.util
import os
import shutil
import subprocess
import sys
P = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(P))
bad = 0
K = W + r'\xnu-hd2\xnu'
text = open(W + r'\memory\syntax.py', encoding='utf-8').read().split('\nbad = 0\n')[0]
text = text.replace("X = apply.X.replace('\\\\', '/')", 'X = %r' % K.replace('\\', '/'))
B = K.replace('\\', '/') + '/BUILD/obj'
text = text.replace("OBJ = X + '/BUILD/obj/", 'OBJ = %r + "/' % B).replace("QSD8250_LEO'\nROOT = X + '/BUILD/obj'", 'QSD8250_LEO"\nROOT = %r' % B)
s = {'__file__': W + r'\memory\syntax.py', '__name__': 'syntax'}
exec(compile(text, 'syntax.py', 'exec'), s)
sys.argv = ['apply.py']
spec = importlib.util.spec_from_file_location('ap', P + r'\apply.py')
ap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ap)
O = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out-syntax')
os.makedirs(O)
try:
    for f in ap._t.NEW:
        shutil.copyfile(P + '\\' + f, O + '\\' + f)
    made = ap.build(False)
    for f, t in made.items():
        with open(O + '\\' + os.path.basename(f), 'wb') as o:
            o.write(t)
    for f in made:
        if not f.endswith(('.c', '.cpp')):
            continue
        p, home, cxx = O + '\\' + os.path.basename(f), os.path.dirname(K + '\\' + f).replace('\\', '/'), f.endswith('.cpp')
        comp = f.split('\\')[0]
        fl = ['-DDRIVER_PRIVATE', '-DIOMATCHDEBUG=1', '-DIOALLOCDEBUG=1', '-DIOASSERT=0'] if comp == 'iokit' else ['-DARCH_PRIVATE', '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD', '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE']
        fl += ['-std=gnu++98', '-fapple-kext', '-fno-rtti', '-fno-exceptions'] if cxx else ['-std=gnu99']
        r = subprocess.run([s['CLANG'] + ('clang++.exe' if cxx else 'clang.exe'), *s['COMMON'], *s['idents'](comp), *s['includes'](comp), '-iquote', O.replace('\\', '/'), '-iquote', home,
                            '-include', 'meta_features.h', *fl, p], capture_output=True, text=True, errors='replace', cwd=home, creationflags=0x40)
        bad |= r.returncode
        print('ok' if not r.returncode else 'FAILED', f, flush=True)
        for l in [l for l in r.stderr.split('\n') if ' error: ' in l or 'heel' in l][:8]:
            print('      ', l[-230:])
finally:
    shutil.rmtree(O)
sys.exit(1 if bad else 0)
