"""card_testsongs.py ROOTFS.HFS [--break] [--write]   test card only, after card_applemusic_quiet.py --watch: made-up songs as REAL files in Media/Music, in
iTunes_Control/Music (also in a folder of it) and in the old player's folder; Apple's own
PlaybackLogging = YES for Music (lines "MediaPlayer: ..."). --break: instead, the library file gets a broken head, for a start with a bad library.
card_testsongs.py ROOTFS.HFS --list   reads only: every sound file of the three folders with size and SHA-256, the same lines before and after a run = nothing deleted"""
import hashlib
import os
import plistlib
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music', W + r'\wifi-panel\tools']
MADE = r'D:/scratch\apps'
MEDIA, APP = '/private/var/mobile/Media', '/Applications/Music~iphone.app'
CONTROL = MEDIA + '/iTunes_Control/Music'
DB = MEDIA + '/iTunes_Control/iTunes/MediaLibrary.sqlitedb'
PREFS = '/private/var/mobile/Library/Preferences/com.apple.mobileipod.plist'
KINDS = ('.mp3', '.m4a', '.aac', '.wav', '.caf', '.aif', '.aiff', '.lrc')


def walk(v, top):
    try:
        entries = list(v.listdir(top))
    except FileNotFoundError:
        return
    for e in sorted(entries, key=lambda e: e['name']):
        p = top + '/' + e['name']
        if e['type'] == 1 and top != APP:
            yield from walk(v, p)
        elif e['type'] == 2 and p.lower().endswith(KINDS):
            yield p


def show(image):
    import hfs
    v, n = hfs.Volume(image), 0
    for top in (MEDIA + '/Music', CONTROL, APP):
        for p in walk(v, top):
            b = v.read_file(p)
            n += 1
            print('%9d %s %s' % (len(b), hashlib.sha256(b).hexdigest(), p))          # a link shows its target as text
    print(n, 'files')


def plan(c, args):
    if s.on_card(sys.argv[1]):
        s.stop('never onto the phone')
    if '--break' in args:
        if not c.look(DB):
            s.stop('no library yet: start Music first')
        b = c.v.read_file(DB)
        c.put(DB, b'broken for a test' + b[17:])
        return 'library file broken'
    names = sorted(os.listdir(MADE + r'\songs'))
    sounds = [x for x in names if not x.endswith('.lrc')]
    want = {MEDIA + '/Music/' + x: MADE + '\\songs\\' + x for x in names}
    want.update({CONTROL + '/control1.mp3': MADE + r'\own.mp3', CONTROL + '/F00/control2' + os.path.splitext(sounds[0])[1]: MADE + '\\songs\\' + sounds[0],
                 APP + '/song.mp3': MADE + r'\own.mp3', APP + '/song.lrc': MADE + r'\songs\red3.lrc'})
    for d in (MEDIA + '/Music', MEDIA + '/iTunes_Control', CONTROL, CONTROL + '/F00'):
        if not c.look(d):
            c.folder(d, 501, 501, 0o755)
    n = 0
    for p, src in want.items():
        with open(src, 'rb') as f:
            b = f.read()
        if not c.look(p):
            c.file(p, b, *((501, 501) if p.startswith(MEDIA) else (0, 80)), 0o644)
        elif c.v.read_file(p) != b:
            c.put(p, b)
        else:
            continue
        n += 1
    have = plistlib.loads(c.v.read_file(PREFS)) if c.look(PREFS) else {}
    if have.get('PlaybackLogging') is not True:
        b = plistlib.dumps(dict(have, PlaybackLogging=True), fmt=plistlib.FMT_BINARY)
        if c.look(PREFS):
            c.put(PREFS, b)
        else:
            c.file(PREFS, b, 501, 501, 0o600)
        n += 1
    return '%d files for the test' % n if n else None


if __name__ == '__main__':
    if '--list' in sys.argv:
        show(sys.argv[1])
    else:
        import steps as s
        s.run(__doc__, plan, ('--break',))
