"""build.py   smooth\\out\\leo-back.dylib = the one of landscape\\turn (90EF6011: its source, unchanged) + needle.inc: Apple's Compass app turns its disc
smoothly. That library is already in every app (kernel, leo_back_key=1), and the kernel does not look at its contents: no new kernel."""
import hashlib
from pathlib import Path

H = Path(__file__).resolve().parent
W = H.parents[1]
V = W / 'landscape/turn/out'
assert hashlib.sha256((V / 'leo-back.dylib').read_bytes()).hexdigest() == '90ef6011ef4bbedcaeb983bc4894c77c6951f4d3fed36ff7fc050e73fbb6c353'
out = H / 'out'
out.mkdir(exist_ok=True)
text = (V / 'leoback.c').read_text(encoding='utf-8')
for old, new in (('static void active(CFNotificationCenterRef', (H / 'needle.inc').read_text(encoding='utf-8') + 'static void active(CFNotificationCenterRef'),
                 ('    watch_turns();\n    if (interest)\n', '    watch_turns();\n    watch_needle();\n    if (interest)\n')):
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