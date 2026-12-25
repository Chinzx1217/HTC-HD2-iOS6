"""build.py [pc]   the page with "Mobile Data": patch + undo round trip on copies of check\\made\\panel and b11\\made\\panel (only read), PC test,
then (without `pc`) cell\\ios\\out\\panel\\HD2Settings.bundle from cell\\ios\\made\\panel with check\\tools\\build_panel.py, which stays as it is.
Idle; ends if out\\BUILD.lock is there."""
import ctypes
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
IOS = os.path.dirname(HERE)
CELL, W = os.path.dirname(IOS), os.path.dirname(os.path.dirname(IOS))
H, MADE = W + r'\hd2-settings', IOS + r'\made\panel'
os.makedirs(MADE, exist_ok=True)


def run(*a):
    subprocess.run([sys.executable, '-B', HERE + r'\apply.py', MADE, *a], check=True, stdout=subprocess.DEVNULL)


for source in (H + r'\b11\made\panel', H + r'\check\made\panel'):
    names = [n for n in os.listdir(source) if os.path.isfile(source + '\\' + n)]
    for n in os.listdir(MADE):
        os.remove(MADE + '\\' + n)
    for n in names:
        shutil.copyfile(source + '\\' + n, MADE + '\\' + n)
    run('write')
    run('undo')
    assert sorted(os.listdir(MADE)) == sorted(names) and all(open(MADE + '\\' + n, 'rb').read() == open(source + '\\' + n, 'rb').read() for n in names)
    print('undo round trip: OK', source)
run('write')
sys.path.insert(0, HERE)
from cell_texts import CELL as T  # noqa: E402
assert all(len(t) == 4 and all(t) and len({x.count('%d') for x in t}) == 1 for t in T.values())

GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['SystemRoot'] + r'\system32')
os.makedirs(IOS + r'\out', exist_ok=True)
exe = IOS + r'\out\test_page.exe'
subprocess.run([GCC, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-I', HERE, '-I', CELL, '-static', '-o', exe, IOS + r'\test\test_page.c', HERE + r'\hd2s_cell.c'], check=True, env=env)
r = subprocess.run([exe], capture_output=True, text=True, timeout=60, env=env)
print('test_page:', r.stdout.strip(), flush=True)
if r.returncode:
    sys.exit(1)
if sys.argv[1:] == ['pc']:
    sys.exit()

tool = H + r'\check\tools\build_panel.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
PLACES = [('W = H.parent.parent', 'W = Path(%r)' % W), ("str(H.parent / 'tools')", repr(H + r'\tools')), ("H.parent / 'next' / 'daemon-src'", 'Path(%r)' % (H + r'\next\daemon-src'))]
LAST = "exec(compile(text, str(tool), 'exec')"
for a, b in (("M = Path(__file__).resolve().parents[1]\ntool = M.parent /", "M = Path(%r)\ntool = Path(%r) /" % (IOS, H)),
             ("'HD2CheckPages.inc')", "'HD2CheckPages.inc', 'HD2CellPage.inc')"),
             ("src / 'hd2s_check.c']", "src / 'hd2s_check.c', src / 'hd2s_cell.c']"),
             (LAST, "for a, b in %r:\n    assert text.count(a) == 1, a\n    text = text.replace(a, b)\n" % PLACES + LAST)):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
sys.argv = [tool]
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
