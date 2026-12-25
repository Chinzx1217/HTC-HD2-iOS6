"""card_early.py TARGET [--write] [--off]   settings back before the first program: the daemon with the early run (daemon\\make_early.py) in the place of the
common one, /usr/local/libexec/leo-early (daemon\\make_guard.py: starts it, waits 22 s at most, ends it) and /etc/launchd.conf with one line for that. A step of its own, AFTER the first phone test of card_daemon.py.
--off   only the line goes out of /etc/launchd.conf: the daemon then does what the common one does, at the same time as that. --write alone puts it back.
On a card only together with the new /usr/lib/leo-wifiloc.dylib: locationd then finds the
receiver's name at its first look, and without that library it keeps the receiver on until the phone goes off (seen in the emulator).
Never "submit" in that file: launchctl then loads no job (author's guests 163, 183, 257, 259; its options are left over for the load that follows).
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card).
With HD2DATA.BIN on the card: card\\into_storage.py."""
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steps as s  # noqa: E402

CONF = '/private/etc/launchd.conf'
GUARD = '/usr/local/libexec/leo-early'
LINE = ('bsexec .. %s\n' % GUARD).encode()
WIFILOC = '/usr/lib/leo-wifiloc.dylib'
OFF = b'\n'                                                  # an empty line is passed over


def plan(c, args):
    new, common, guard = s.ours(s.EARLY), s.ours(s.COMMON), s.ours(r'daemon-early\leo-early')
    with open(s.CALLS + r'\ios\TESTED.json') as f:
        tested = json.load(f)
    if s.on_card(args[0]) and '--off' not in args:
        good = tested.get('leo-wifiloc.dylib that lets the receiver go')
        if not good or not c.look(WIFILOC) or s.sha(c.v.read_file(WIFILOC)) != good:
            s.stop('the new leo-wifiloc.dylib is not on the card (or not final yet): without it the GPS receiver would stay on all the time')
        if '--write' in args and not tested.get('early run seen in the emulator'):
            s.stop('the early run was not seen in the emulator yet: not onto a card')
    have = c.v.read_file(s.DAEMON)
    if have not in (new, common):
        s.stop('the common daemon is not on the card: card_daemon.py first')
    want = OFF if '--off' in args else LINE
    there = c.v.read_file(CONF) if c.look(CONF) else None
    if there not in (None, LINE, OFF):
        s.stop('/etc/launchd.conf is there and is not ours')
    if '--off' in args and there is None:
        s.stop('there is nothing to switch off')
    if c.look(GUARD) and c.v.read_file(GUARD) != guard:
        s.stop(GUARD + ' is there and is another one')
    if have == new and there == want and c.look(GUARD):
        return None
    if have != new:
        if '--off' in args:
            s.stop('the daemon with the early run is not on the card')
        c.put(s.DAEMON, new)
    if not c.look(GUARD):
        c.file(GUARD, guard, 0, 0, 0o755)
    if there is None:
        c.file(CONF, want, 0, 0, 0o644)
    elif there != want:
        c.put(CONF, want)
    return 'early run off' if want == OFF else 'daemon %s with the early run, one line in /etc/launchd.conf' % s.sha(new)[:12]


s.run(__doc__, plan, ('--off',))
