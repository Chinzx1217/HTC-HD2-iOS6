"""build_panel.py   HD2Settings.bundle with the risky switches and "Hardware Check" -> check\\out\\panel, from check\\made\\panel (make_panel.py),
with b8\\tools\\build_panel.py, which stays as it is. Texts that no source uses are left out. Idle; BUILD.lock as in tools\\buildlock.py."""
from pathlib import Path

M = Path(__file__).resolve().parents[1]
tool = M.parent / 'b8' / 'tools' / 'build_panel.py'
text = tool.read_text(encoding='utf-8')
USED = '''used = set()
for name in ('HD2SettingsController.m', 'HD2CheckPages.inc'):
    used |= set(re.findall(r'@"([A-Z][A-Z_]+)"', (src / name).read_text(encoding='utf-8')))
for name in ('hd2s_model.c', 'hd2s_more.c', 'hd2s_risky.c', 'hd2s_check.c'):
    used |= set(re.findall(r'"((?:NOTE|BY|USB|WHY|HC|GPS)_[A-Z_]+)"', (src / name).read_text(encoding='utf-8')))
used.discard('RSSI')       # a name in the Wi-Fi driver's answer
assert used <= set(texts.KEYS), used - set(texts.KEYS)
print('texts nobody uses, left out:', sorted(set(texts.KEYS) - used))
'''
for a, b in (("H = Path(__file__).resolve().parents[1]", "H = Path(%r)" % str(M)),
             ("src / 'hd2s_fit.c']", "src / 'hd2s_fit.c', src / 'hd2s_memory.c', src / 'hd2s_gps.c', src / 'hd2s_risky.c', src / 'hd2s_check.c']"),
             (text[text.index("used = set(re.findall"):text.index("for lang, table in")], USED),
             ("plistlib.dumps(table,", "plistlib.dumps({k: v for k, v in table.items() if k in used},")):
    assert text.count(a) == 1, a
    text = text.replace(a, b)
exec(compile(text, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})
