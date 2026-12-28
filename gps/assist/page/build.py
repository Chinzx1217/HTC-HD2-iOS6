"""build.py   the page with "Wi-Fi Location": patch + undo on copies of the two page sources (only read), then
gps\\page-plain\\out\\panel (over page 524FA74C) and gps\\page-cell\\out\\panel (over the page with Mobile Data, 6B7D7C5D) with
check\\tools\\build_panel.py, which stays as it is. First each page is built without the patch: it has to come out as it is known.
Idle, one compiler; ends if out\\BUILD.lock is there."""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
H = W + r'\hd2-settings'
SOURCES = {'plain': (H + r'\check\made\panel', '524fa74c37c9400e25afa62d342b09b401a68720605b97e8dbe94c584ee35cc9'),
           'cell': (W + r'\cell\ios\made\panel', '6b7d7c5da5ec04d1ac34d42980ffb8bef8978f3510d42cc351b4dcb2cf26b487')}


def build(m, cell):
    tool = H + r'\check\tools\build_panel.py'
    with open(tool, encoding='utf-8') as f:
        text = f.read()
    places = [('W = H.parent.parent', 'W = Path(%r)' % W), ("str(H.parent / 'tools')", repr(H + r'\tools')), ("H.parent / 'next' / 'daemon-src'", 'Path(%r)' % (H + r'\next\daemon-src'))]
    last = "exec(compile(text, str(tool), 'exec')"
    edits = [("M = Path(__file__).resolve().parents[1]\ntool = M.parent /", "M = Path(%r)\ntool = Path(%r) /" % (m, H)),
             (last, "for a, b in %r:\n    assert text.count(a) == 1, a\n    text = text.replace(a, b)\n" % places + last)]
    if cell:                                        # as in cell\ios\panel\build.py
        edits += [("'HD2CheckPages.inc')", "'HD2CheckPages.inc', 'HD2CellPage.inc')"), ("src / 'hd2s_check.c']", "src / 'hd2s_check.c', src / 'hd2s_cell.c']")]
    for a, b in edits:
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    os.makedirs(m + r'\out\panel', exist_ok=True)
    r = subprocess.run([sys.executable, '-B', '-c', 'import sys\nt, sys.argv = sys.stdin.read(), [%r]\nexec(compile(t, %r, "exec"), {"__file__": %r, "__name__": "__main__"})' % (tool, tool, tool)],
                       input=text, capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1'}, creationflags=0x40 | 0x08000000)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[-3000:])
    with open(m + r'\out\panel\HD2Settings.bundle\HD2Settings', 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def main():
    if os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('out\\BUILD.lock is there')
    for name, (source, known) in SOURCES.items():
        m = W + '\\gps\\page-' + name                    # two folders below W, as the source's own #import wants it
        made = m + r'\made\panel'
        os.makedirs(made, exist_ok=True)
        names = [n for n in os.listdir(source) if os.path.isfile(source + '\\' + n)]
        for n in names:
            shutil.copyfile(source + '\\' + n, made + '\\' + n)
        h = build(m, name == 'cell')
        print(name, 'without the patch:', h[:8].upper(), 'as known' if h == known else 'NOT AS KNOWN')
        if h != known:
            sys.exit('the tools or the source have changed; nothing more built')
        for word in ('write', 'undo', 'write'):
            subprocess.run([sys.executable, '-B', HERE + r'\apply.py', made, word], check=True, stdout=subprocess.DEVNULL)
            if word == 'undo':
                assert all(open(made + '\\' + n, 'rb').read() == open(source + '\\' + n, 'rb').read() for n in names)
        print(name, 'undo round trip OK, with the patch:', build(m, name == 'cell').upper(), flush=True)


main()
