"""check_spike.py SCRATCH [--pc-only]   check.py (all old compass tests, phone compile, rate) and spike_test.cpp on the tree's driver + apply_spike.py"""
import os, sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply_spike as a
d = os.path.abspath(sys.argv[1]) + r'\spike'
os.makedirs(d, exist_ok=True)
a.main(['out', d])
with open(a.COM, 'rb') as f:
    tree = f.read()
a.COM = d + r'\copy.h'
open(a.COM, 'wb').write(tree); a.main(['write', 'my-lock']); a.main(['undo', 'my-lock'])
assert open(a.COM, 'rb').read() == tree
text = open(H + r'\check.py', encoding='utf-8').read()
for old, new in (('        f.write(before)\nelse:', '        f.write(open(%r, "rb").read())\nelse:' % (d + r'\IOS6LeoCompass.h')),
                 ("go('rate_new.exe', '40')\n", "go('rate_new.exe', '40')\nbuild(%r, 'spike.exe')\ngo('spike.exe', '')\n" % (H + r'\spike_test.cpp'))):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
exec(compile(text, H + r'\check.py', 'exec'), {'__file__': H + r'\check.py', '__name__': '__main__'})
