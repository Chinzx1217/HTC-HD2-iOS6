"""make_panel.py   check\\made\\panel = b11\\made\\panel (only read) + the risky switches (panel\\risky_edits.py). For the daemon of check\\out only."""
import importlib.util
import os
import shutil
import sys

C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FROM, TO = os.path.dirname(C) + r'\b11\made\panel', C + r'\made\panel'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


steps = [load(name, C + '\\panel\\' + name + '.py').EDITS for name in ('risky_edits', 'check_edits')]
os.makedirs(TO, exist_ok=True)
assert all(set(edits) <= set(os.listdir(FROM)) for edits in steps)
for name in os.listdir(FROM):
    if not os.path.isfile(FROM + '\\' + name):
        continue
    with open(FROM + '\\' + name, encoding='utf-8', newline='') as f:
        text = f.read()
    for a, b in [pair for edits in steps for pair in edits.get(name, ())]:
        assert text.count(a) == 1, (name, text.count(a), a)
        text = text.replace(a, b)
    with open(TO + '\\' + name, 'w', encoding='utf-8', newline='') as f:
        f.write(text)
for path in (C + r'\panel\hd2s_risky.c', C + r'\panel\hd2s_risky.h', C + r'\panel\hd2s_check.c', C + r'\panel\hd2s_check.h', C + r'\panel\HD2CheckPages.inc', C + r'\panel\check_texts.py', C + r'\daemon\leo_clean.h', C + r'\kernel\leo_check.h',
             os.path.dirname(os.path.dirname(C)) + r'\light\next\src\leo_light_look.h'):
    shutil.copyfile(path, TO + '\\' + os.path.basename(path))
sys.dont_write_bytecode = True
sys.path.insert(0, TO)
load('page_texts', TO + r'\texts.py')           # its own checks: four languages, the same %-places
print('made', TO)
