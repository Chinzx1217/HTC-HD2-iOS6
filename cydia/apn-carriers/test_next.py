"""test_next.py [clock_edits]   without the phone's compiler: extras2_edits.py and next_edits.py on a copy in memory of ..\\apn-sim\\made\\panel (with extras_edits.py taken out),
then edits, texts, brackets, and the rule of the row SIM as a small PC program in a temporary folder."""
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
MADE = os.path.dirname(S) + r'\apn-sim\made\panel'
GCC = r'E:\Tools\msys64\ucrt64\bin\gcc.exe'


def read(p):
    with open(p, encoding='utf-8', newline='') as f:
        return f.read().replace('\r\n', '\n')


def module(name):
    spec = importlib.util.spec_from_file_location(name, S + '\\' + name + '.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


new, last = module('extras2_edits'), module('next_edits')
more = [module(n) for n in sys.argv[1:]]              # modules after these two, as for make_sim.py
first = new                                       # the edits of extras_edits.py are the same places; only its files differ
files = {n: read(MADE + '\\' + n) for n in os.listdir(MADE) if n not in first.FILES}
for name, a, b in reversed(first.EDITS):
    assert files[name].count(b) == 1, (name, b[:60])
    files[name] = files[name].replace(b, a)
for m in (new, last, *more):
    for name, a, b in m.EDITS:
        assert files[name].count(a) == 1, (name, files[name].count(a), a[:80])
        files[name] = files[name].replace(a, b)
    for n in m.FILES:
        files[n] = read(m.FOLDER + '\\' + n)
print('all edits: each place once')
g = {}
exec(files['extra_texts.py'], g)
used = set(re.findall(r'@"(EXTRA_\w+)"', files['HD2ExtrasPage.inc'] + files['HD2SettingsController.m']))
assert used == set(g['EXTRA']), used ^ set(g['EXTRA'])
if 'clock_texts.py' in files:
    exec(files['clock_texts.py'], g)
    used = set(re.findall(r'@"(CLOCK_\w+)"', files['HD2ExtrasPage.inc'] + files['HD2ClockPage.inc']))
    assert used == set(g['CLOCK']), used ^ set(g['CLOCK'])
    assert all(len(v) == 4 and all(v) for v in g['CLOCK'].values())
    keys = set(re.findall(r'#define (X_CLOCK\w*)', files['clock_choice.h']))
    assert keys == set(re.findall(r'@(X_CLOCK\w*)', files['HD2ExtrasPage.inc'] + files['HD2ClockPage.inc'])), keys
    for name, most, normal in re.findall(r'\{ @(X_CLOCK\w*), (\d), (\d) \}', files['HD2ClockPage.inc']):
        line = re.search(r'#define %s .*' % name, files['clock_choice.h']).group()
        assert 'not there = %s' % normal in line, line
for n in ('HD2ExtrasPage.inc', 'HD2CellPage.inc') + (('HD2ClockPage.inc',) if 'HD2ClockPage.inc' in files else ()):
    code = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '', files[n], flags=re.S)
    for a, b in ('()', '[]', '{}'):
        assert code.count(a) == code.count(b), (n, a)
for t in re.findall(r"    'SMOOTH\w*': \((.*?)\),\n", files['texts.py'], re.S):
    assert t.count("', '") + len(re.findall(r"',\n\s+'", t)) == 3 and '%' not in t, t
print('texts and brackets: OK')
TEST = r'''
#include <stdio.h>
#include <string.h>
#include "hd2s_cell.h"
#include "hd2s_keep.h"
#include "extras_choice.h"
int main(void)
{
	struct leo_cell_state s;
	int bad = 0;
	memset(&s, 0, sizeof s);
	s.age = 1; s.radio = LEO_CELL_RADIO_ON; s.apn_set = 1; s.link_error = LEO_CELL_E_SIM;
	s.sim = LEO_CELL_SIM_UNKNOWN; bad += hd2s_cell_sim(&s) != CELL_SIM_WAITS || hd2s_cell_state(&s, 0, 1) != CELL_S_WAITS;
	s.sim = LEO_CELL_SIM_BUSY; bad += hd2s_cell_state(&s, 0, 1) != CELL_S_WAITS;
	s.sim = LEO_CELL_SIM_NONE; bad += hd2s_cell_sim(&s) != CELL_SIM_NONE || hd2s_cell_state(&s, 0, 1) != CELL_S_NO_SIM;
	s.sim = LEO_CELL_SIM_REFUSED; bad += hd2s_cell_state(&s, 0, 1) != CELL_S_BAD_SIM;
	s.sim = LEO_CELL_SIM_NEEDS_PIN; bad += hd2s_cell_state(&s, 0, 1) != CELL_S_LOCKED;
	bad += HD2S_KEEP_CAMERA != 1 || EXTRAS_VERSION != 5 || PAGES_SHRINK != 4 || PAGES_END != 20;
	puts(bad ? "FAILED" : "PASSED");
	return bad;
}
'''
with tempfile.TemporaryDirectory(dir=r'D:/scratch') as d:
    for n, t in [*files.items(), ('t.c', TEST)]:
        if n.endswith(('.h', '.c')):
            with open(d + '\\' + n, 'w', encoding='utf-8') as f:
                f.write(t)
    env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['PATH'])
    subprocess.run([GCC, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-static', '-o', d + r'\t.exe', d + r'\t.c', d + r'\hd2s_cell.c'], env=env, check=True, creationflags=0x40)
    r = subprocess.run([d + r'\t.exe'], capture_output=True, text=True, creationflags=0x40)
print('row SIM, camera, Extras numbers:', r.stdout.strip())
sys.exit(r.returncode)
