"""test_sim.py   without a compiler and without writing: takes carrier_edits.py out of made\\panel (the page on the phone) and applies sim_edits.py, both in memory,
then looks at the edits, the text keys in all four languages, the %-places and the brackets."""
import importlib.util
import os
import re
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
MADE = S + r'\made\panel'


def module(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


carrier, sim = module(S + r'\carrier_edits.py', 'carrier'), module(S + r'\sim_edits.py', 'sim')
files = {}
for n in os.listdir(MADE):
    if n.endswith(('.inc', '.m', '.py')) and n not in carrier.FILES:
        with open(MADE + '\\' + n, encoding='utf-8', newline='') as f:
            files[n] = f.read().replace('\r\n', '\n')
for name, old, new in reversed(carrier.EDITS):
    assert files[name].count(new) == 1, (name, new[:60])
    files[name] = files[name].replace(new, old)
for name, old, new in sim.EDITS:
    assert files[name].count(old) == 1, (name, files[name].count(old), old[:80])
    files[name] = files[name].replace(old, new)
print('all %d edits: each place once' % len(sim.EDITS))

sys.path.insert(0, S + r'\sim')
sys.path.insert(1, MADE)
g = {'__name__': 'texts', '__file__': MADE + r'\texts.py'}
exec(compile(files['texts.py'], 'texts.py', 'exec'), g)
tables = g['TABLES']
with open(S + r'\sim\HD2SimPage.inc', encoding='utf-8') as f:
    files['HD2SimPage.inc'] = f.read()
used = {k for n in ('HD2SimPage.inc', 'HD2CellPage.inc', 'HD2ApnPage.inc') for k in re.findall(r'@"([A-Z][A-Z_]+)"', files[n])}
print('keys without a text:', sorted(used - set(tables['English'])) or 'none')
print('new texts nobody uses:', sorted(set(g['SIM']) - used) or 'none')
assert used <= set(tables['English']) and set(g['SIM']) <= used
for k, t in g['SIM'].items():
    assert len(t) == 4 and all(x.strip() for x in t) and '%' not in ''.join(t), k
    assert not re.search('[\u3040-\u30ff]', t[1] + t[2]), k
for n in ('HD2SimPage.inc', 'HD2CellPage.inc'):
    code = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '', files[n], flags=re.S)
    for a, b in ('()', '[]', '{}'):
        assert code.count(a) == code.count(b), (n, a, code.count(a), code.count(b))
print('brackets of both pages: even; four languages: OK')
