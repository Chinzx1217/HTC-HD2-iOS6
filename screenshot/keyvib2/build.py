"""build.py   keyvib2\\out2\\leo-search.dylib = the five unchanged sources: the four of voice\\build.py (search-smooth, winkey, homevoice,
voicepanel) + keyvib\\src\\keyvib.c, which the later builds had lost. Runs voice\\build.py itself with this one file more and another folder."""
import os
from pathlib import Path

HERE = Path(os.path.abspath(__file__)).parent
VOICE = HERE.parents[1] / 'voice'
text = (VOICE / 'build.py').read_text(encoding='utf-8')
for old, new in (
        ("HERE = Path(__file__).resolve().parent\nW = HERE.parent\n", "HERE = Path(%r)\nW = HERE.parent\nMINE = Path(%r)\n" % (str(VOICE), str(HERE))),
        ("HERE / 'src' / 'voicepanel.c']", "HERE / 'src' / 'voicepanel.c', W / 'keyvib' / 'src' / 'keyvib.c']"),
        ("out, log = HERE / 'out2', []", "out, log = MINE / 'out2', []"),
        ("'-I', KEY / 'kernel', '-c'", "'-I', KEY / 'kernel', '-I', W / 'keyvib' / 'kernel', '-c'")):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
exec(compile(text, str(VOICE / 'build.py'), 'exec'), {'__name__': '__main__', '__file__': str(VOICE / 'build.py')})
