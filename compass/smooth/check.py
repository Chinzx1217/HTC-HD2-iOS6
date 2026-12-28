"""check.py SCRATCH-DIR   all old compass tests (bias\\check.py, with its phone compile) on the changed driver, then rate_test.cpp on the old and the
changed one. The kernel tree is only read. Exact undo is tested on a copy."""
import os
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(os.path.dirname(H), 'bias')
sys.path.insert(0, H)
import apply  # noqa: E402
scratch = os.path.abspath(sys.argv[1])
new, both = scratch + r'\new', scratch + r'\work'
os.makedirs(new, exist_ok=True)
TREE = apply.COM
with open(TREE, 'rb') as f:
    before = f.read()
done = b'LEO_MAG_MIN_US=25000' in before
if done:
    with open(new + r'\IOS6LeoCompass.h', 'wb') as f:
        f.write(before)
else:
    apply.main(['out', new])
    apply.COM = scratch + r'\IOS6LeoCompass.h'                 # write and undo, on a copy
    with open(apply.COM, 'wb') as f:
        f.write(before)
    apply.main(['write', 'my-lock'])
    with open(apply.COM, 'rb') as a, open(new + r'\IOS6LeoCompass.h', 'rb') as b:
        assert a.read() == b.read()
    apply.main(['undo', 'my-lock'])
    with open(apply.COM, 'rb') as f:
        assert f.read() == before
    print('write, undo: exact')
with open(B + r'\check.py', encoding='utf-8') as f:
    text = f.read()
old = "shutil.copyfile(A + r'\\IOS6LeoCompass.h', out + r'\\IOS6LeoCompass.h')"
assert text.count(old) == 1
text = text.replace(old, "shutil.copyfile(%r, out + r'\\IOS6LeoCompass.h')" % (new + r'\IOS6LeoCompass.h'))
old = "sys.exit('FAILED' if bad else print('ALL TESTS OK'))"
assert text.count(old) == 1
text = text.replace(old, '''build(%r, 'rate_new.exe')
go('rate_new.exe', '40')
if not %r:
    shutil.copyfile(A + r'\\IOS6LeoCompass.h', out + r'\\IOS6LeoCompass.h')
    build(%r, 'rate_old.exe')
    go('rate_old.exe', '')
''' % (H + r'\rate_test.cpp', done, H + r'\rate_test.cpp') + old)
old = "put('old_test.cpp', src)"
assert text.count(old) == 1
text = text.replace(old, "assert src.count('<= 61)') == 1\nsrc = src.replace('<= 61)', '<= 121)')\n" + old)
old = "put('mock.h', mock)"                                        # the accelerometer's driver has more state by now
assert text.count(old) == 1
text = text.replace(old, "mock = mock.replace('unsigned ready, last_contacts, releases;', 'unsigned ready, last_contacts, releases, gsensor_touch, micro_space, gsensor_split, gsensor_shared;')\n" + old)
sys.argv = [B + r'\check.py', both] + sys.argv[2:]
exec(compile(text, B + r'\check.py', 'exec'), {'__file__': B + r'\check.py', '__name__': '__main__'})