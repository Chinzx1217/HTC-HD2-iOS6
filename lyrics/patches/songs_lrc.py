"""songs_lrc.py [--write]   the PC songs tool (songs\\public\\exe-src) writes the .lrc beside a song into the song's own lyrics tag on the way to the phone.
One file more (lyrtag.py) and one call in card.py. Without --write: checked on a copy in lyrics\\out\\songs-tool, with its test_core.py (it needs an image without the folder Media/Music)."""
import os
import shutil
import subprocess
import sys

H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(H)
SRC = W + r'\songs\public\exe-src'
EDITS = [('import hfs\nimport hfs_edit\n', 'import hfs\nimport hfs_edit\nimport lyrtag\n'),
         ('                        data = s.read()\n            except OSError:', '                        data = lyrtag.with_words(path, s.read())\n            except OSError:')]


def apply(top):
    p = top + r'\card.py'
    with open(p, 'rb') as f:
        t = f.read()
    for a, b in EDITS:
        eol = b'\r\n' if b'\r\n' in t else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
        if t.count(b) == 1:
            continue
        if t.count(a) != 1:
            sys.exit('card.py has changed: %r' % a)
        t = t.replace(a, b)
    with open(p, 'wb') as f:
        f.write(t)
    shutil.copyfile(H + r'\patches\lyrtag.py', top + r'\lyrtag.py')


if '--write' in sys.argv:
    apply(SRC)
    print('exe-src changed; next: test_core.py, build.py')
else:
    copy = H + r'\out\songs-tool'
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(SRC, copy, ignore=shutil.ignore_patterns('__pycache__', 'build', 'dist'))
    apply(copy)
    r = subprocess.run([sys.executable, '-B', '-X', 'utf8', copy + r'\test_core.py', W + r'\release-pack\card\ios6\ROOTFS.HFS']).returncode
    shutil.rmtree(copy)
    sys.exit(r)
