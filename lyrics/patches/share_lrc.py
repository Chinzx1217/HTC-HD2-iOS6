"""share_lrc.py [--write]   Wi-Fi Share takes .lrc files too: they go beside the songs, and one of the same name is replaced.
Without --write: a copy of wifishare (app + tests) in lyrics\\out\\share gets the change and its own tests run there. --write: wifishare\\app itself."""
import os
import shutil
import subprocess
import sys

H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(H)
EDITS = {
    r'app\share.c': [
        ('    return 0;\n}\nconst char *ws_picture_kind(', '    return !strcasecmp(e, "lrc");                       // words of the song with the same name\n}\nconst char *ws_picture_kind('),
        ('        if (lstat(path, &s)) return errno == ENOENT;\n',
         '        if (lstat(path, &s)) return errno == ENOENT;\n        if (i == 1 && !strcasecmp(e, ".lrc")) return S_ISREG(s.st_mode);       // must keep the name of its song\n')],
    r'app\page.html': [('accept=".mp3,.m4a,.aac,.wav,.caf,.aif,.aiff,audio/*"', 'accept=".mp3,.m4a,.aac,.wav,.caf,.aif,.aiff,.lrc,audio/*"')],
    r'tests\run_pc.py': [("    big = MP3 + random.Random(1).randbytes(7_654_321)\n",
                          "    for words in (b'[00:01.00]one line of words\\n', b'[00:02.00]other words, longer\\n'):\n"
                          "        ok('lyrics', p.send('song', 'words.lrc', words) == (200, {'ok': 1}))\n"
                          "    with open(D + r'\\Music\\words.lrc', 'rb') as f:\n"
                          "        ok('lyrics replaced', f.read() == words and not os.path.exists(D + r'\\Music\\words 2.lrc'))\n"
                          "    big = MP3 + random.Random(1).randbytes(7_654_321)\n")]}


def apply(top):
    made = {}
    for name, edits in EDITS.items():
        with open(os.path.join(top, name), 'rb') as f:
            t = f.read()
        for a, b in edits:
            eol = b'\r\n' if b'\r\n' in t else b'\n'
            a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
            if t.count(b) == 1:
                continue                                        # is there already
            if t.count(a) != 1:
                sys.exit('%s has changed: %r' % (name, a))
            t = t.replace(a, b)
        made[name] = t
    for name, t in made.items():
        with open(os.path.join(top, name), 'wb') as f:
            f.write(t)


if '--write' in sys.argv:
    apply(W + r'\wifishare')
    print('wifishare changed; next: tests\\run_pc.py, tools\\build_app.py; card_share.py puts the new files on the card')
else:
    copy = H + r'\out\share'
    shutil.rmtree(copy, ignore_errors=True)
    for d in ('app', 'tests'):
        shutil.copytree(W + '\\wifishare\\' + d, copy + '\\' + d, ignore=shutil.ignore_patterns('__pycache__'))
    apply(copy)
    r = subprocess.run([sys.executable, '-B', '-X', 'utf8', copy + r'\tests\run_pc.py']).returncode
    shutil.rmtree(copy)
    sys.exit(r)
