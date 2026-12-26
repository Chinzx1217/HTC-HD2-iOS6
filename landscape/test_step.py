"""test_step.py ROOTFS.HFS [--write]   test only: Music~iphone and out\\songs onto the emulator's card (run by rehearse.py)"""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402
M = '/private/var/mobile/Media/Music'


def plan(c, _a):
    n = 0
    new = open(H + r'\out\Music~iphone', 'rb').read()
    if c.v.read_file('/Applications/Music~iphone.app/Music~iphone') != new:
        c.put('/Applications/Music~iphone.app/Music~iphone', new)
        n += 1
    new = open(H + r'\turn\out\leo-back.dylib', 'rb').read()
    if c.v.read_file('/usr/lib/leo-back.dylib') != new:
        c.put('/usr/lib/leo-back.dylib', new)
        n += 1
    if not c.look(M):
        c.folder(M, 501, 501, 0o755)
    for x in sorted(os.listdir(H + r'\out\songs')):
        if not c.look(M + '/' + x):
            c.file(M + '/' + x, open(H + r'\out\songs' + '\\' + x, 'rb').read(), 501, 501, 0o644)
            n += 1
    return '%d files' % n if n else None


s.run(__doc__, plan)
