"""build.py   back-keyboard\\out\\leo-back.dylib = keyvib's (unchanged source of back-key + keyvib.c) + src\\keyboard.inc, put in at two places
of leoback.c. Made with keyvib\\build.py, of which only the job for leo-back runs, into this folder. Idle, a few seconds."""
from pathlib import Path

B = Path(__file__).resolve().parent
W = B.parents[1]
out = B / 'out'
out.mkdir(exist_ok=True)
text = (W / 'back-key' / 'src' / 'leoback.c').read_text(encoding='utf-8')
for old, new in (('static void pressed(void *ref,', (B / 'src' / 'keyboard.inc').read_text(encoding='utf-8') + 'static void pressed(void *ref,'),
                 ('    id window = ID(app, "keyWindow");\n', '    if (close_keyboard()) {\n        last = now;\n        return;\n    }\n    id window = ID(app, "keyWindow");\n')):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
(out / 'leoback.c').write_text(text, encoding='utf-8', newline='\n')
tool = W / 'keyvib' / 'build.py'
text = tool.read_text(encoding='utf-8')
text = text[:text.index("header = (W / 'search-smooth'")]
for old, new in (("W / 'back-key' / 'src' / 'leoback.c'", "Path(%r)" % str(out / 'leoback.c')), ("out, log = HERE / 'out', []", "out, log = Path(%r), []" % str(out)),
                 ("for job in JOBS:", "for job in JOBS[:1]:")):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
exec(compile(text, str(tool), 'exec'), {'__file__': str(tool), '__name__': '__main__'})
