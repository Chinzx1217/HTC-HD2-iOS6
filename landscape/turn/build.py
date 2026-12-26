"""build.py   turn\\out\\leo-back.dylib = the one of back-keyboard\\v2 (its source, unchanged) + turn.inc: the screen turns without stretching.
That library is already in every app (kernel, leo_back_key=1), and the kernel does not look at its contents: no new kernel."""
import hashlib
import sys
from pathlib import Path

H = Path(__file__).resolve().parent
W = H.parents[1]
V = W / 'winkey/back-keyboard/v2'
assert hashlib.sha256((V / 'out/leo-back.dylib').read_bytes()).hexdigest() == '9ddffc2279973fed5adfbbb2e4ec581c60b6e66eef47920a43b5765e6f80cab3'
out = H / 'out'
out.mkdir(exist_ok=True)
text = (V / 'out/leoback.c').read_text(encoding='utf-8')
for old, new in (('static void active(CFNotificationCenterRef', (H / 'turn.inc').read_text(encoding='utf-8') + 'static void active(CFNotificationCenterRef'),
                 ('    if (interest)\n        return;\n    if (!service) {', '    watch_turns();\n    if (interest)\n        return;\n    if (!service) {')):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
(out / 'leoback.c').write_text(text, encoding='utf-8', newline='\n')
tool = W / 'keyvib/build.py'
text = tool.read_text(encoding='utf-8')
text = text[:text.index("header = (W / 'search-smooth'")]
for old, new in (("W / 'back-key' / 'src' / 'leoback.c'", 'Path(%r)' % str(out / 'leoback.c')),
                 ("out, log = HERE / 'out', []", 'out, log = Path(%r), []' % str(out)), ('for job in JOBS:', 'for job in JOBS[:1]:')):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
exec(compile(text, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})
print(hashlib.sha256((out / 'leo-back.dylib').read_bytes()).hexdigest())
