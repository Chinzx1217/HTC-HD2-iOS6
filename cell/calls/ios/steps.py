"""What card_daemon.py and card_calls.py share: the checks of the target, the plan, writing, reading back."""
import ctypes
import hashlib
import json
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
CALLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(CALLS))
sys.path[:0] = [W + r'\hd2-settings\next\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, rp  # noqa: E402

DAEMON = '/usr/local/libexec/leo-wifi-dhcp'
COMMON, EARLY = r'daemon\leo-wifi-dhcp', r'daemon-early\leo-wifi-dhcp'      # the second is the first plus card_early.py's part
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def ours(name):
    """a file of out\\, only if it is the one that was tested"""
    with open(CALLS + r'\ios\TESTED.json') as f:
        tested = json.load(f)
    with open(CALLS + '\\out\\' + name, 'rb') as f:
        b = f.read()
    if sha(b) != tested.get(name):
        stop(name + ' is not the file that was tested')
    return b


def on_card(target):
    """a drive, or the image on it (into_storage.py gives that one)"""
    t = os.path.abspath(target if len(target.rstrip('\\')) != 2 else target.rstrip('\\') + '\\')
    return len(t) == 3 or t[1:].lower() == r':\ios6\rootfs.hfs'


def common_there(c):
    """the common daemon is on the card, also with the early run"""
    have = c.v.read_file(DAEMON)
    return have == ours(COMMON) or have == ours(EARLY)


def run(doc, plan, words=()):
    """plan(c, args) -> None = already installed, else a line for the plan"""
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write', *words}:
        sys.exit(doc)
    disk, write, journal = args[0].rstrip('\\'), '--write' in args, os.environ.get('HD2_UNDO')
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        if os.path.exists(disk + r'\ios6\HD2DATA.BIN') or os.path.exists(disk + r'\HD2DATA.BIN'):
            stop('HD2DATA.BIN is there: use cell\\calls\\card\\into_storage.py with this script')
        if write and not journal:
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
        image = disk + r'\ios6\ROOTFS.HFS'
    elif disk.upper().endswith('.HFS'):
        image = disk
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
    else:
        stop('TARGET is a drive or a ROOTFS.HFS')
    if write and journal and os.path.exists(journal):
        stop('HD2_UNDO exists already')
    f, _size = rp.open_target(image, None, False)
    try:
        c = Grow(f)
        say = plan(c, args)
        if say is None:
            print('already installed' + (', nothing written' if write else ''))
            return
        if c.free < KEEP_FREE:
            stop('only %d free blocks would be left' % c.free)
        c.finish()
        n = check(c, c.plan())
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: %s; %d new entries, moved to new blocks: %s; %d writes, %d KB into free blocks; catalog checked, %d records; %d blocks stay free'
          % (say, len(c.made), ', '.join(c.moved) or 'none', len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, n, c.free))
    if not write:
        return
    g, _size = rp.open_target(image, None, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(image, None, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    f.close()
    print('WRITTEN AND READ BACK OK; undo journal:', journal or 'none')
