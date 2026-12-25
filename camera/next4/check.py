"""check.py   PC checks of next4\\apply.py, only into next4\\out: phone compile, and the models with the answers the real phone gave on 25 Dec
(modem "is on" 0 for VFE and MDC, clamp 8a -> 82), plus a clamp that stays: then the picture block must not be touched. Takes the model text of next2."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
P = os.path.dirname(N) + r'\next2\check.py'
with open(P, encoding='utf-8') as f:
    t = f.read()
i = t.index('\ndef tool(name, text):')
t = t[:i] + "\nsys.exit('FAILED' if bad else print('ALL PC CHECKS OK'))\n"


def change(old, new):
    global t
    assert t.count(old) == 1, old
    t = t.replace(old, new)


change(r"C + r'\next\out\check\camera_test_next.cpp'", r"C + r'\next2\out\camera_test_full.cpp'")
a, b = t.index("for old, new in (('#define OSMemoryBarrier"), t.index("with open(out + r'\\camera_test_full.cpp', 'w'")
t = t[:a] + '''for old, new in (
        ('case 52: *a = clockOn[*a] && !bad("Sison"); return 0;', 'case 52: *a = *a != 41 && *a != 53 && clockOn[*a] && !bad("Sison"); return 0;'),
        ('case 68: vfeSource = *a; return 0;', 'case 68: CHECK(clockOn[41]); vfeSource = *a; return 0;'),
        ('static void sync_() { if (clockOn[41]) vfeTick(); }',
         'static void sync_() { if (clockOn[41]) { CHECK(!bad("Sclamp") && !bad("Sclkbit") && !bad("Sison") && vfeSource >= 0); vfeTick(); } }'),
        ('if (region == 1) return off == 0 && clockOn[41] && !bad("Sclkbit") ? 4 : 0;',
         'if (region == 1) return off == 0x290 ? (clockOn[41] && !bad("Sclamp") ? 0x82 : 0x8a) : off == 0 ? 0x6379ffab | (clockOn[41] && !bad("Sclkbit") ? 4 : 0) : 0;')):
    if t.count(old) != 1:
        sys.exit('%d times: %r' % (t.count(old), old))
    t = t.replace(old, new)
with open(C + r'\\next\\session_test.inc', encoding='utf-8') as f:
    s = f.read()
if s.count('m == "Sclkbit"') != 1 or t.count('#include "session_test.inc"') != 1:
    sys.exit('session_test.inc is different')
t = t.replace('#include "session_test.inc"', s.replace('m == "Sclkbit"', 'm == "Sclkbit" || m == "Sclamp"'))
''' + t[b:]
change("('IOS7LeoHIDTouch.cpp', 'IOS6LeoUSBSerial.cpp')", "('IOS7LeoHIDTouch.cpp',)")
change("'Sison', 'Sclkbit'", "'Sison', 'Sclkbit', 'Sclamp'")
os.makedirs(N + r'\out', exist_ok=True)
exec(compile(t, N + r'\check.py', 'exec'), {'__name__': '__main__', '__file__': N + r'\check.py'})
