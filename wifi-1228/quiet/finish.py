"""finish.py   after heavy.py has built both files: the page goes to out\\page3, page\\out\\panel-iokit gets back what it had (A03726B6, card_wifi.py uses it),
the hashes go to BUILT.json. Then the plan of card_wifi_quiet.py is tried with a made-up card."""
import hashlib
import json
import os
import shutil
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
S, W = os.path.dirname(H), os.path.dirname(os.path.dirname(H))


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def sha(b):
    return hashlib.sha256(b).hexdigest()


made, first = S + r'\page\out\panel-iokit\HD2WiFiSettings.bundle\HD2WiFiSettings', S + r'\out\page1\HD2WiFiSettings'
lib = W + r'\gps\assist\out\leo-wifiloc-next.dylib'
if sha(read(made))[:8] in ('a03726b6', '3fe8743a') or not os.path.exists(lib):
    sys.exit('not built yet')
os.makedirs(S + r'\out\page3')
shutil.copyfile(made, S + r'\out\page3\HD2WiFiSettings')
shutil.copyfile(first, made)
built = {'HD2WiFiSettings': sha(read(S + r'\out\page3\HD2WiFiSettings')), 'leo-wifiloc.dylib': sha(read(lib))}
with open(H + r'\BUILT.json', 'w') as f:
    json.dump(built, f, indent=1)
print(built)

sys.path.insert(0, S)
import card_wifi_quiet as q  # noqa: E402


class Card:
    def __init__(self, files):
        self.files, self.v = files, self

    def look(self, p):
        return p in self.files

    def read_file(self, p):
        return self.files[p]

    def put(self, p, b):
        self.files[p] = b


old = {q.LIB: read(W + r'\gps\assist\out\leo-wifiloc.dylib')}
for name in ('page1', 'page2'):
    c = Card({q.PAGE: read(S + '\\out\\' + name + r'\HD2WiFiSettings'), **old})
    print(q.plan(c, []))
    assert {os.path.basename(p): sha(b) for p, b in c.files.items()} == built and q.plan(c, []) is None
c = Card({q.PAGE: b'another', **old})
try:
    q.plan(c, [])
    sys.exit('WRONG: took an unknown page')
except SystemExit as e:
    assert str(e).startswith('STOP'), e
    print('refused as it should:', e)
