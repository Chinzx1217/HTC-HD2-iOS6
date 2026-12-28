"""make_daemon.py [fake]   the leo-wifi-dhcp of cell\\auto\\v2\\make_daemon.py (only read) with the status bar of data\\bar -> cell\\data\\out\\daemon\\leo-wifi-dhcp"""
import os
import sys

sys.dont_write_bytecode = True
D = os.path.dirname(os.path.abspath(__file__))
V2 = os.path.join(os.path.dirname(D), 'auto', 'v2')
tool = V2 + r'\make_daemon.py'
with open(tool, encoding='utf-8') as f:
    t = f.read()
for a, b in (("os.path.dirname(os.path.dirname(H))' % V2)", "os.path.dirname(os.path.dirname(H))' % D)"), (r"% (V2 + r'\bar\apply.py')", r"% (D + r'\bar\apply.py')")):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, tool, 'exec'), {'D': D, '__file__': tool, '__name__': '__main__'})
