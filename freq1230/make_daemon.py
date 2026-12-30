r"""make_daemon.py   leo-wifi-dhcp: first the one of the phone (4AA2724E) with cell\dark\make_daemon.py (only read), then the same + apply_page.py's part
-> freq1230\daemon\out\daemon\leo-wifi-dhcp. Idle; not while out\BUILD.lock is there."""
import ctypes
import hashlib
import os
import shutil
import sys
sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(-1), 8)
F = os.path.dirname(os.path.abspath(__file__))
W, D = os.path.dirname(F), F + r'\daemon'
OUT = D + r'\out\daemon\leo-wifi-dhcp'
os.makedirs(D, exist_ok=True)
tool = W + r'\cell\dark\make_daemon.py'
t = open(tool, encoding='utf-8').read()
a = 'D = os.path.dirname(os.path.abspath(__file__))\n'
assert t.count(a) == 1
t = t.replace(a, 'D = %r\n' % D)


def run(text):
    sys.argv = [tool]
    exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
    return hashlib.sha256(open(OUT, 'rb').read()).hexdigest()


h = run(t)
print('unchanged:', h, flush=True)
if not h.startswith('4aa2724e'):
    sys.exit('not the one of the phone; nothing more made')
shutil.copyfile(OUT, D + r'\leo-wifi-dhcp-4AA2724E')
a = "    f.write(x.replace(y, 'extern int access(const char *, int);\\\\n' + y))\n"
assert t.count(a) == 1
t = t.replace(a, a + "r = subprocess.run([sys.executable, '-B', %r, 'write', '-', src], capture_output=True, text=True)\nprint((r.stdout + r.stderr).strip(), flush=True)\nif r.returncode:\n    sys.exit('nothing made')\n" % (F + r'\apply_page.py').replace('\\', '/'))      # the text goes through two more strings
print('changed:', run(t), os.path.getsize(OUT), 'bytes')
