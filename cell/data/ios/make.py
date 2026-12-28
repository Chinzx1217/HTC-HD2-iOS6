"""make.py [test]   leo-cell with data behind its own switch -> cell\\data\\out8\\leo-cell (out\\leo-cell 7CC392A0 is on the phone and stays), with cell\\auto\\v2\\ios\\make.py (only read): main.c, start.c and test_start.c
come from this folder, the rest from there. test = only the tests on the PC."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.dirname(HERE)
V2 = os.path.join(os.path.dirname(DATA), 'auto', 'v2')
tool = V2 + r'\ios\make.py'
with open(tool, encoding='utf-8') as f:
    t = f.read()
for a, b in (("OUT = V2 + r'\\out'", 'OUT = %r' % (DATA + r'\out8')),
             ("shutil.copyfile(HERE + '\\\\' + name, SRC", "shutil.copyfile((%r if os.path.exists(%r + name) else HERE + '\\\\') + name, SRC" % (HERE + '\\', HERE + '\\')),
             ("HERE + '\\\\' + test + '.c'", "(%r if test == 'test_start' else HERE + '\\\\') + test + '.c'" % (HERE + '\\'))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
