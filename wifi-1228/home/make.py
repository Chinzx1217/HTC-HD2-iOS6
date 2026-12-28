r"""make.py   TEST build: home1228's leo-search.dylib with wifilink.c in it -> wifi-1228\out\home. For "home": add wifilink.c to SOURCES of build.py, nothing else."""
import os
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
F = os.path.dirname(H) + r'\home1228\build.py'
t = open(F, encoding='utf-8').read()
for a, b in (("out, log = H / 'out', []", "out, log = Path(%r), []" % (H + r'\out\home')), ("H / 'src' / 'extras.c']", "H / 'src' / 'extras.c', Path(%r)]" % (H + r'\home\wifilink.c')),
             ('ctypes.c_void_p(-1), 0x4000)', 'ctypes.c_void_p(-1), 0x40)')):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, F, 'exec'), {'__file__': F, '__name__': '__main__'})
