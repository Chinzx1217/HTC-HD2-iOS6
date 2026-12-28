"""card_applemusic.py TARGET [--back] [--write]   Apple's own Music of iOS 6.1.6 (bin\\Music~iphone = Apple's program + one load command) in place of our player, with
/usr/lib/leo-music.dylib (words of .lrc files, starts the search for songs) and /usr/sbin/leo-music (puts the songs of Media/Music into Apple's library; they stay
where they are). --back: our own player 8314ED57 again, and a mark that keeps leo-music from working; songs, library and the two helper files stay. Through cell\\calls\\card\\into_storage.py."""
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402

APP = '/Applications/Music~iphone.app/Music~iphone'
OURS = W + r'\landscape\out\Music~iphone'
MARK = '/private/var/mobile/Library/Preferences/.org.htcleo.music-off'      # "1" = leo-music does nothing
KNOWN = ('8314ed57c3de1e4d2a73a5c0c138482304a5d5ac73162ace8948f3050b533b3b', 'b07423a6e3c2835cb433116dd465214187fa243385fd020d634ff59bf7e004a9',
         'b13d99903f66d18623bc3b4526280c5078a5a890278daae368a94ed6b0ffce80')           # our players of 26, 25 and 26 Dec


def plan(c, args):
    with open(H + r'\TESTED.json') as f:
        tested = json.load(f)                               # name -> [the file to write, older ones of ours ...]
    new = {}
    for name in ('Music~iphone', 'leo-music', 'leo-music.dylib'):
        with open(H + '\\bin\\' + name, 'rb') as f:
            new[name] = f.read()
        if hashlib.sha256(new[name]).hexdigest() != tested[name][0]:
            s.stop(name + ' is not the tested file')
    with open(OURS, 'rb') as f:
        ours = f.read()
    if hashlib.sha256(ours).hexdigest() != KNOWN[0]:
        s.stop('our own player is not the tested file')
    done = []
    there = c.v.read_file(APP)
    want = ours if '--back' in args else new['Music~iphone']
    if there != want:
        if hashlib.sha256(there).hexdigest() not in KNOWN + tuple(tested['Music~iphone']):
            s.stop('the Music app on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
        c.put(APP, want)
        done.append('Music %s -> %s' % (hashlib.sha256(there).hexdigest()[:8].upper(), hashlib.sha256(want).hexdigest()[:8].upper()))
    if '--back' not in args:
        for path, name in (('/usr/lib/leo-music.dylib', 'leo-music.dylib'), ('/usr/sbin/leo-music', 'leo-music')):
            if not c.look(path):
                c.file(path, new[name], 0, 0, 0o755)
            elif c.v.read_file(path) == new[name]:
                continue
            elif hashlib.sha256(c.v.read_file(path)).hexdigest() not in tested[name]:
                s.stop(path + ' on this card is not mine')
            else:
                c.put(path, new[name])
            done.append('%s %d bytes' % (path, len(new[name])))
    off = b'1' if '--back' in args else b'0'
    if not c.look(MARK):
        if off == b'1' and c.look('/usr/sbin/leo-music'):
            c.file(MARK, off, 501, 501, 0o644)
            done.append('leo-music off')
    elif c.v.read_file(MARK) != off:
        c.put(MARK, off)
        done.append('leo-music ' + ('off' if off == b'1' else 'on'))
    return ', '.join(done) or None


if __name__ == '__main__':
    if '--back' not in sys.argv and len(sys.argv) > 1 and s.on_card(sys.argv[1]):
        s.stop('leo-music 35809F23 can delete songs: card_applemusic_quiet.py instead')
    s.run(__doc__, plan, ('--back',))
