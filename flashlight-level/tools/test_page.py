"""test_page.py SCRATCH   the edits on a copy of the page of today: compiled with the real flags, imports and selectors looked up in the phone's index, texts."""
import os
import re
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\wifi-panel\tools', H + r'\page']
import build as wb  # noqa: E402
import torch_edits as E  # noqa: E402

d = os.path.abspath(sys.argv[1]) + r'\panel'
shutil.rmtree(d, ignore_errors=True)
shutil.copytree(W + r'\cydia\switch\made\panel', d)
for name, a, b in E.EDITS:
    with open(d + '\\' + name, 'rb') as f:
        t = f.read().replace(b'\r\n', b'\n')
    assert t.count(a.encode()) == 1, (name, a)
    with open(d + '\\' + name, 'wb') as f:
        f.write(t.replace(a.encode(), b.encode()))
for n in E.FILES:
    shutil.copy(E.FOLDER + '\\' + n, d)
with open(d + r'\HD2SettingsController.m', encoding='utf-8') as f:
    m = re.sub(r'#import "[./]*wifi-panel/src/Preferences.h"', '#import "%s"' % (W.replace('\\', '/') + '/wifi-panel/src/Preferences.h'), f.read())
with open(d + r'\HD2SettingsController.m', 'w', encoding='utf-8', newline='\n') as f:
    f.write(m)
obj = d + r'\x.o'
r = subprocess.run([str(x) for x in (
    wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-isysroot', wb.SDK_HEADERS,
    '-Wno-deprecated-declarations', '-Wno-nullability-completeness', '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability',
    '-Wno-expansion-to-defined', '-fno-objc-arc', '-fobjc-exceptions', '-I', W + r'\hd2-settings\next\daemon-src', '-I', W + r'\hd2-settings\src',
    '-c', d + r'\HD2SettingsController.m', '-o', obj)], capture_output=True, text=True)
print(r.stderr[-3500:], 'compile', r.returncode)
if r.returncode:
    sys.exit(1)
ex, sels = wb.load_index()
print('not in the phone:', [s for s in wb.undefined([obj], []) if s not in ex and not s.startswith(('_hd2s_', '_leo_'))])
with open(d + r'\HD2TorchPage.inc', encoding='utf-8') as f:
    inc = f.read()
print('selectors missing:', [s for s in ('setRightBarButtonItem:', 'initWithBarButtonSystemItem:target:action:', 'popViewControllerAnimated:',
                                         'removeObserver:name:object:', 'floatValue') if s not in sels])
sys.path.insert(0, d)
import texts  # noqa: E402

for lang, t in texts.TABLES.items():
    assert all(t[k] for k in re.findall(r'@"(TORCH_\w+)"', inc)), lang
print('texts OK', list(texts.TABLES))
