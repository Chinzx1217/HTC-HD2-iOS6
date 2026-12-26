"""build.py   winkey\\screen\\out\\leo-search.dylib = folderkeys (all it has, unchanged) with winkey\\screen\\src\\winkey.c instead of winkey\\src\\winkey.c"""
from pathlib import Path
S = Path(__file__).resolve().parent
F = S.parents[1] / 'folderkeys'
t = (F / 'build.py').read_text(encoding='utf-8')
for a, b in (("text = (VOICE / 'build.py').read_text(encoding='utf-8')\n",
              "text = (VOICE / 'build.py').read_text(encoding='utf-8').replace(%r, %r)\n" % ("KEY / 'src' / 'winkey.c'", 'Path(%r)' % str(S / 'src' / 'winkey.c'))),
             ("out, log = MINE / 'made', []", "out, log = Path(%r), []" % str(S / 'out'))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, str(F / 'build.py'), 'exec'), {'__name__': '__main__', '__file__': str(F / 'build.py')})
import hashlib
(S / 'out' / 'SHA256').write_text(hashlib.sha256((S / 'out' / 'leo-search.dylib').read_bytes()).hexdigest())
