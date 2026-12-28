r"""build_bars.py   out\bars\leo-back.dylib = the source of 315955DB + the bar signs of home1228\lib6 (barsigns.c, barspeed.c, only drawing),
out\bars-island\leo-back.dylib = the same from home1228\lib8 + home1228\island\src\islandapp.c. out\bars-tweaks and out\bars-island-tweaks = these two + the look for add-ons (src\look.inc). Hashes: out\bars.json, read by card_tweaks.py. One core, Idle; only in a gap that the coordinator
or home names. bars goes with leo-search 1BAF38F6 (lib6), bars-island with the one of lib8: never one without the other.
bars-lib9 = bars-island with the signs of home1228\lib9, a form of its own: the one for lib8 stays as it is.
build_bars.py bars | bars-island | bars-lib9 (each also with -tweaks) | both | all (the first two, and these with -tweaks)"""
import ctypes
import hashlib
import json
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(-1), 8)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
W = H.parents[1]
OLD, S, S8, S9, I = W / 'compass/smooth/out', W / 'home1228/lib6/src', W / 'home1228/lib8/src', W / 'home1228/lib9/src', W / 'home1228/island/src'
WANT = {S / 'barsigns.c': 'dea4fbf1', S / 'barsigns.h': '5af03ec0', S / 'barspeed.c': '0c6a5f16', S / 'barspeed.h': '69af24a6',
        S8 / 'barsigns.c': '833b42a9', S8 / 'barsigns.h': 'e7c1da12', S8 / 'barspeed.c': '0c6a5f16', S8 / 'barspeed.h': '69af24a6',
        S9 / 'barsigns.c': '366409aa', S9 / 'barsigns.h': '9862341e', S9 / 'barspeed.c': '0c6a5f16', S9 / 'barspeed.h': '69af24a6', I / 'islandapp.c': 'be5748b7'}
sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()  # noqa: E731
FORMS = {'bars': ([S / 'barsigns.c', S / 'barspeed.c'], ['barsigns.h', 'barspeed.h'], ['bar_new_start', 'bar_speed_start']),
         'bars-island': ([S8 / 'barsigns.c', S8 / 'barspeed.c', I / 'islandapp.c'], ['barsigns.h', 'barspeed.h', 'island.h'], ['bar_new_start', 'bar_speed_start', 'island_app_start'])}
FORMS['bars-lib9'] = ([S9 / 'barsigns.c', S9 / 'barspeed.c', I / 'islandapp.c'], *FORMS['bars-island'][1:])
for n in list(FORMS):
    FORMS[n + '-tweaks'] = (*FORMS[n][:2], FORMS[n][2] + ['look_for_tweaks'])


def back(out, more, headers, calls):
    text = (OLD / 'leoback.c').read_text(encoding='utf-8')
    if calls:
        last = 'CFNotificationSuspensionBehaviorDeliverImmediately);\n}\n'
        first = '#include <CoreFoundation/CoreFoundation.h>\n'
        assert text.endswith(last) and text.count(first) == 1
        if 'look_for_tweaks' in calls:
            begin = '__attribute__((constructor)) static void start(void)\n'
            assert text.count(begin) == 1
            text = text.replace(begin, (H / 'src/look.inc').read_text(encoding='utf-8') + begin)
            text = text.replace(first, first + '#include <dirent.h>\n#include <dlfcn.h>\n#include <string.h>\n')
        text = text.replace(first, first + ''.join('#include "%s"\n' % h for h in headers))[:-2] + ''.join('    %s();\n' % c for c in calls) + '}\n'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'leoback.c').write_text(text, encoding='utf-8', newline='\n')
    tool = W / 'keyvib/build.py'
    t = tool.read_text(encoding='utf-8')
    t = t[:t.index("header = (W / 'search-smooth'")]
    for old, new in (("W / 'back-key' / 'src' / 'leoback.c'", 'Path(%r)' % str(out / 'leoback.c')), ("out, log = HERE / 'out', []", 'out, log = Path(%r), []' % str(out)),
                     ('for job in JOBS:', 'for job in JOBS[:1]:'), ('for src in (source, MINE):', 'for src in (source, MINE, *[Path(p) for p in %r]):' % [str(p) for p in more]),
                     ("'-I', HERE / 'kernel',", "'-I', HERE / 'kernel', *%r," % (['-DBAR_DRAW_ONLY', '-I', str(more[0].parent), '-I', str(I)] if more else []))):
        assert t.count(old) == 1, old
        t = t.replace(old, new)
    exec(compile(t, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})
    return sha(out / 'leo-back.dylib')


a = sys.argv[1:]
if len(a) != 1 or a[0] not in (*FORMS, 'both', 'all'):
    sys.exit(__doc__)
names = [n for n in FORMS if 'lib9' not in n] if a[0] == 'all' else ['bars', 'bars-island'] if a[0] == 'both' else a
used = {q.parent for n in names for q in FORMS[n][0]}
for p, begins in WANT.items():
    assert p.parent not in used or sha(p).startswith(begins), '%s is not the file that was named' % p
if names != ['bars']:                                     # its sizes may change: islandapp.c takes only these from it
    h = (I / 'island.h').read_text(encoding='utf-8')
    for part in ('#define ISLAND_ON "org.htcleo.island"', '#define ISLAND_BAR "org.htcleo.island.bar"', 'enum { BAR_HIDDEN = 1, BAR_TURNED = 2 };', 'void island_app_start(void);'):
        assert h.count(part) == 1, part
assert back(H / 'out/same', [], [], []) == sha(OLD / 'leo-back.dylib'), 'the unchanged source does not give 315955DB'
print('unchanged source gives 315955DB again')
made = {}
for n in names:
    made[n] = back(H / 'out' / n, *FORMS[n])
for n, h in made.items():
    print(n, h[:8].upper())
list_ = H / 'out/bars.json'
known = json.loads(list_.read_text()) if list_.exists() else {}
list_.write_text(json.dumps({**known, **made}, indent=1))
