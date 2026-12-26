"""check.py NEW-SCRATCH-DIR   phone compile of the changed files, then card_search.py with voice\\test\\test_card_home.py on a card in memory."""
import os
import re
import shlex
import subprocess
import sys

sys.dont_write_bytecode = True
import apply  # noqa: E402

W, X, out = apply.W, apply.X, os.path.abspath(sys.argv[1])
os.makedirs(out)
for p, t in {**apply.changed('back'), **apply.changed('search')}.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)
source = open(W + r'\hd2-settings\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("sys.exit('FAILED'")]
part = re.sub(r'for name in sys.argv.*?:\n', "for name in ('IOS7LeoHIDTouch.cpp', 'leo_photos_integrity.c'):\n", part, count=1)
part = part.replace("cmd += ['-I' + X + r'\\bsd']", "cmd += ['-I' + X + r'\\bsd', '-iquote', out, '-iquote', X + r'\\security']")
part = part.replace("if ' error' in x or", "if 'error' in x or")
env = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=os.path.dirname(apply.HID),
           R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, env)

test = W + r'\voice\test\test_card_home.py'
text = open(test, encoding='utf-8').read()
for old, new in (
        ("K + r'\\out2\\test-undo.bin', K + r'\\tools\\card_home.py'", '%r, %r' % (out + r'\test-undo.bin', apply.ME + r'\card_search.py')),
        ("(K + r'\\out2\\leo-search.dylib', K + r'\\out\\leo-search.dylib', W + r'\\winkey\\out2\\leo-search.dylib')",
         "(%r, K + r'\\out\\leo-search.dylib', K + r'\\out2\\leo-search.dylib')" % (apply.ME + r'\out2\leo-search.dylib'))):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
sys.argv = [test]
print('phone compile', 'FAILED' if env['failed'] else 'OK', flush=True)
exec(compile(text, test, 'exec'), {'__name__': '__main__', '__file__': test})
