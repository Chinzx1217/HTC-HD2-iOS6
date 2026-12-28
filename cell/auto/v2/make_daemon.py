r"""make_daemon.py [fake]   ONE leo-wifi-dhcp with the changes of both helpers of 28 December: wifi-1228\daemon\make.py (joins another saved network by itself; only read)
and the status bar of bar\ (No SIM, No Service, never "Searching" for ever). -> cell\auto\v2\out\daemon\leo-wifi-dhcp
The daemon of the phone (ef442b3d) has to come out first, else nothing is made. Idle; ends if out\BUILD.lock is there. When the Wi-Fi helper changes its
sources, run this again."""
import ctypes
import os
import sys

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
V2 = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(V2)))
tool = W + r'\wifi-1228\daemon\make.py'
with open(tool, encoding='utf-8') as f:
    t = f.read()
OLD = "CELL + r'\\ios\\bar\\apply.py'"
for a, b in (('S, W = os.path.dirname(H), os.path.dirname(os.path.dirname(H))', 'S, W = %r, os.path.dirname(os.path.dirname(H))' % V2),
             ("t = t[:t.rindex('\\nmain()')]\n", "t = t[:t.rindex('\\nmain()')]\nassert t.count(%r) == 1\nt = t.replace(%r, 'BAR')\n" % (OLD, OLD)),
             ("exec(compile(t, tool, 'exec'), g)\n", "exec(compile(t, tool, 'exec'), g)\ng['BAR'] = W + r'\\cell\\ios\\bar\\apply.py'\n"),
             ("print('as on the phone:', h[:16], flush=True)\n", "print('as on the phone:', h[:16], flush=True)\nshutil.rmtree(src)\nshutil.copytree(g['KNOWN'][1][0], src)\n"
              "g['BAR'] = %r\ng['parts'](src)\n" % (V2 + r'\bar\apply.py'))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
sys.argv = [tool, *sys.argv[1:]]            # fake: also out\fake\leo-wifi-dhcp with the Wi-Fi helper's made-up driver, for the emulator only
exec(compile(t, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
