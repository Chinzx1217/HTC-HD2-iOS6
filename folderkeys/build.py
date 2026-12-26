"""build.py   folderkeys\\made\\leo-search.dylib = the five unchanged sources of keyvib2 + src\\foldername.c, and leo_search_identity.h.
Runs voice\\build.py itself with these two files more and another folder; only our own code goes in."""
import os
from pathlib import Path

HERE = Path(os.path.abspath(__file__)).parent
VOICE = HERE.parent / 'voice'
text = (VOICE / 'build.py').read_text(encoding='utf-8')
for old, new in (
        (chr(44)+chr(32)+chr(48)+'x40)', ', 0x4000)'),
        ("HERE = Path(__file__).resolve().parent\nW = HERE.parent\n", "HERE = Path(%r)\nW = HERE.parent\nMINE = Path(%r)\n" % (str(VOICE), str(HERE))),
        ("HERE / 'src' / 'voicepanel.c']", "HERE / 'src' / 'voicepanel.c', W / 'keyvib' / 'src' / 'keyvib.c', MINE / 'src' / 'foldername.c']"),
        ("assert len(rows) == 21", "assert len(rows) == 23"),
        ("out, log = HERE / 'out2', []", "out, log = MINE / 'made', []"),
        ("'-I', KEY / 'kernel', '-c'", "'-I', KEY / 'kernel', '-I', W / 'keyvib' / 'kernel', '-c'")):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
exec(compile(text, str(VOICE / 'build.py'), 'exec'), {'__name__': '__main__', '__file__': str(VOICE / 'build.py')})
