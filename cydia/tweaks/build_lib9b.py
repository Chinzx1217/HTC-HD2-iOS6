r"""build_lib9b.py   leo-back.dylib for leo-search lib9b: out\bars-lib9b-tweaks (with the add-on loader, for the phone) and out\bars-lib9b, hashes: out\bars-lib9b.json.
The work is done by build_bars.py, which stays as it is; its bars.json and the folders of the other forms are not touched. One core, Idle, about 2 min."""
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
SIGNS = {'barsigns.c': '6e866b06', 'barsigns.h': '5baa17a8', 'barspeed.c': 'b9c9dc53', 'barspeed.h': '69af24a6'}     # home1228\lib9b\src, final word of web
APP = 'be5748b7'                                                                                               # home1228\island\src\islandapp.c
text = (H / 'build_bars.py').read_text(encoding='utf-8')


def swap(old, new):
    global text
    assert text.count(old) == 1, old
    text = text.replace(old, new)


swap("FORMS['bars-lib9'] = (", "B = W / 'home1228/lib9b/src'\nWANT.update({B / n: h for n, h in %r.items()})\nWANT[I / 'islandapp.c'] = %r\n"
     "FORMS['bars-lib9b'] = ([B / 'barsigns.c', B / 'barspeed.c', I / 'islandapp.c'], *FORMS['bars-island'][1:])\nFORMS['bars-lib9'] = (" % (SIGNS, APP))
swap("a = sys.argv[1:]\n", '')
text = re.sub(r"\nif len\(a\) != 1.*?\nnames = [^\n]*\n", "\nnames = ['bars-lib9b-tweaks', 'bars-lib9b']\n", text, count=1, flags=re.S)
assert "names = ['bars-lib9b-tweaks', 'bars-lib9b']" in text and 'sys.argv' not in text
swap("made = {}\n", "made = {}\nassert all((B / 'island.h').read_text(encoding='utf-8').count(p) == 1 for p in ('#define ISLAND_ON \"org.htcleo.island\"', "
     "'#define ISLAND_BAR \"org.htcleo.island.bar\"', 'enum { BAR_HIDDEN = 1, BAR_TURNED = 2 };')), 'island.h of lib9b'\n")      # islandapp.c takes the one beside it
swap("H / 'out/same'", "H / 'out/bars-lib9b-same'")
swap("H / 'out/bars.json'", "H / 'out/bars-lib9b.json'")
code = compile(text, str(H / 'build_bars.py'), 'exec')
if sys.argv[1:] == ['look']:                              # compiles nothing: are the sources the ones that were named
    import hashlib
    for n, h in SIGNS.items():
        p = H.parents[1] / 'home1228/lib9b/src' / n
        print(n, hashlib.sha256(p.read_bytes()).hexdigest()[:8], 'as named' if hashlib.sha256(p.read_bytes()).hexdigest().startswith(h) else 'NOT ' + h)
elif not sys.argv[1:]:
    exec(code, {'__file__': str(H / 'build_bars.py'), '__name__': '__main__'})
else:
    sys.exit(__doc__)
