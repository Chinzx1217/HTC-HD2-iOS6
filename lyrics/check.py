"""check.py   compiles lyrics.m + lrc.c with the flags of the Music app and looks every import and selector up in the phone's iOS cache. Builds no app."""
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
sys.path.insert(0, str(H.parent / 'music'))
import build_music as bm  # noqa: E402
wb = bm.wb

out = H / 'out'
out.mkdir(exist_ok=True)
log, objs = [], []
for src in ('lyrics.m', 'lrc.c'):
    objs.append(out / (src + '.o'))
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-marm', '-fPIE', '-fno-stack-protector', '-Oz', '-Wall', '-Wextra', '-Werror',
            '-isysroot', wb.SDK_HEADERS, '-Wno-deprecated-declarations', '-Wno-unused-parameter', '-Wno-nullability-completeness', '-D_FORTIFY_SOURCE=0',
            '-Wno-availability', '-Wno-incompatible-sysroot', '-Wno-unguarded-availability'] + (['-fno-objc-arc', '-fobjc-exceptions'] if src[-1] == 'm' else ['-std=gnu11'])
           + ['-c', H / src, '-o', objs[-1]], log)
exports, selectors = wb.load_index()
missing = [s for s in wb.undefined(objs, log) if s not in exports]
text = (H / 'lyrics.m').read_text(encoding='utf-8')
data = objs[0].read_bytes()
used = {s.decode() for s in re.findall(rb'[A-Za-z_][A-Za-z0-9_]*:[A-Za-z0-9_:]*', data)}
own = set()
for m in re.finditer(r'^- \([^)]*\)([^{\n]+)', text, re.M):
    own.add(''.join(x + ':' for x in re.findall(r'(\w+):', m.group(1))) or m.group(1).strip())
print('imports not on the phone:', missing)
print('names with : that iOS does not know:', sorted(s for s in used - selectors - own))
for o in objs:
    o.unlink()
