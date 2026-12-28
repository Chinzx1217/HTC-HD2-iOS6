"""card_needle.py TARGET [--last | --old] [--write]   Apple's Compass app turns smoothly. Two files:
  /usr/lib/leo-back.dylib   smooth\\out (315955DB) in place of A7BE1954 (first smooth version) or landscape\\turn (90EF6011): the same library +
                            the disc of the Compass app; new here: no heading before locationd's filters have settled (0.3 s)
  /private/var/mobile/Library/Preferences/com.apple.locationd.plist   gets CompassOutputFilterSize=7, CompassOutputFilterScale=0.4 (Apple's own
                            settings: 7 values instead of 10 in the last filter, a stronger pull); everything else in it stays
Useful from the kernel with smooth\\apply.py on (25 ms); with an older kernel it does no harm. --last puts back only
the library A7BE1954. --old puts both back as an ordinary write that also works after the phone has run: the library 90EF6011, and in the
settings only the two values are taken out, what iOS wrote there since then stays. The files of before are also kept at --write (folder HD2_UNDO + ".old").
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. With HD2DATA.BIN: cell\\calls\\card\\into_storage.py run card_needle.py TARGET."""
import hashlib
import os
import plistlib
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

FILE = '/usr/lib/leo-back.dylib'
OLD = W + r'\landscape\turn\out\leo-back.dylib', '90ef6011ef4bbedcaeb983bc4894c77c6951f4d3fed36ff7fc050e73fbb6c353'
LAST = H + r'\out\leo-back-A7BE1954.dylib', 'a7be1954974fa64d09a2a6ea2b95d4f4b1b72f9142b69cf84a3b2c7a02f85a99'
NEW = H + r'\out\leo-back.dylib', '315955dbace49af5caf4f0945058bd438e53d39d4f5c94b3b3ee3dcadacb6966'
SETTINGS = '/private/var/mobile/Library/Preferences/com.apple.locationd.plist'
VALUES = {'CompassOutputFilterSize': 7, 'CompassOutputFilterScale': 0.4}
MOBILE = 501


def plan(c, args):
    data, back, done = {}, '--old' in args, []
    for path, want in (OLD, LAST, NEW):
        with open(path, 'rb') as f:
            data[path] = f.read()
        if hashlib.sha256(data[path]).hexdigest() != want:
            s.stop(path + ' is not the tested file')
    want = data[(OLD if back else LAST if '--last' in args else NEW)[0]]
    there = c.v.read_file(FILE)
    if there not in data.values():
        s.stop('leo-back.dylib on this card is one I do not know (%s)' % hashlib.sha256(there).hexdigest()[:16])
    if not back:
        wayback.keep(c, args, [FILE, SETTINGS])
    if there != want:
        c.put(FILE, want)
        done.append('leo-back.dylib ' + ('without' if back else 'with') + ' the smooth compass (%s)' % hashlib.sha256(want).hexdigest()[:8])
    have = bool(c.look(SETTINGS))
    now = plistlib.loads(c.v.read_file(SETTINGS)) if have else {}
    if not isinstance(now, dict):
        s.stop('not the expected settings file')
    then = {k: v for k, v in now.items() if k not in VALUES} if back else {**now, **VALUES}
    if then != now:
        b = plistlib.dumps(then, fmt=plistlib.FMT_BINARY)
        if have:
            c.put(SETTINGS, b)
        else:
            c.file(SETTINGS, b, MOBILE, MOBILE, 0o644)
        done.append('locationd settings (%s)' % ', '.join(sorted(then)))
    return ' and '.join(done) or None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old', '--last'))