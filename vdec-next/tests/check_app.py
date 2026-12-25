"""check_app.py   compiles, links, signs and checks the YouTube app with the DSP part: the YouTube agent's sources of now, on copies in out\\yt.
Uses build_app.py --check with another folder for its results. Nothing of W\\youtube is written, no app is made."""
import re
import shutil
import sys
from pathlib import Path

N = Path(__file__).resolve().parents[1]
W = N.parent
Y = N / 'out/yt'
src = Y / 'app'
if src.exists():
    shutil.rmtree(src)
src.mkdir(parents=True)
for p in (W / 'youtube/app').iterdir():
    if p.is_file():
        shutil.copyfile(p, src / p.name)
new = '--old' not in sys.argv
if new:
    for p in ('app/tube.c', 'app/tube.h', 'app/hd2vdec.c', 'app/hd2vdec.h', 'kernel/hd2vdec_abi.h', 'kernel/leo_sps.h'):
        shutil.copyfile(N / p, src / Path(p).name)
code = (W / 'youtube/tools/build_app.py').read_text(encoding='utf-8')
for a, b in (("HERE = Path(__file__).resolve().parents[1]\n", 'HERE = Path(%r)\n' % str(Y)), ("FF = HERE / 'out/ffmpeg-ios'", 'FF = Path(%r)' % str(W / 'youtube/out/ffmpeg-ios')),
             ("str(HERE.parent / 'wifi-panel' / 'tools')", repr(str(W / 'wifi-panel/tools')))):
    assert code.count(a) == 1, a
    code = code.replace(a, b)
(Y / 'out').mkdir(exist_ok=True)
sys.argv = ['build_app.py', '--check']
print('with the DSP part' if new else 'as it is')
exec(compile(code, 'build_app.py', 'exec'), {'__name__': 'build_app', '__file__': str(Y / 'tools/build_app.py')})
