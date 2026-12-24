"""card_airplane.py TARGET [--write]   airplane mode: the plane in the status bar, and Wi-Fi off and on with it.
TARGET = the mounted card like G:, a bare ROOTFS.HFS, or a raw image of a whole card.  Without --write: plan and check only.
Adds three files, changes no existing file and no kernel:
  /System/Library/LaunchDaemons/com.apple.SCHelper-embedded.plist   Apple's own, a copy of the one in LaunchDaemons.disabled: the helper that
                                                                    saves the switch (started by launchd only when it is asked for)
  /sbin/mount_nfs                                                   our small program leo-airplane: tells the Wi-Fi driver to leave and to join
  /System/Library/LaunchDaemons/com.apple.nfsconf.plist             Apple's own, a copy of the parked one: starts that path once, as root
Why under that name: launchctl loads only start files whose names are in Apple's cache in the shared library, and takes the
contents from there (a file com.htcleo.airplane.plist was never started, emulator 24 Dec). com.apple.nfsconf is in the cache and
its program, Apple's NFS helper, is not in this system. If ours stops it stays off until the next start; Wi-Fi is then as before.
Refused when one of the three is there with other contents. Counts from the next start of the phone.
On a drive --write needs HD2_UNDO=FILE, a new file: the old bytes go there, tools\\undo.py puts them back (before anything
else is written to the card). Everything written is read back. Never writes while HD2DATA.BIN is there."""
import hashlib
import os
import plistlib
import sys

sys.dont_write_bytecode = True
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(B)
sys.path[:0] = [W + r'\music']
from hfs_add import Changes, Refused, check, rp  # noqa: E402

SHA = 'cbed7a4d3fa25fb560a8f33332efdca7cc420a2ddc80d4af7e31febe2d288ec3'
ON, OFF = '/System/Library/LaunchDaemons/', '/System/Library/LaunchDaemons.disabled/'
HELPER, PROGRAM, START = 'com.apple.SCHelper-embedded.plist', '/sbin/mount_nfs', 'com.apple.nfsconf.plist'
WHAT = {'Label': 'com.apple.SCHelper', 'POSIXSpawnType': 'Adaptive', 'MachServices': {'com.apple.SystemConfiguration.helper': True},
        'Program': '/System/Library/Frameworks/SystemConfiguration.framework/SCHelper'}
JOB = {'Label': 'com.apple.nfsconf', 'ProgramArguments': [PROGRAM, 'configupdate'], 'RunAtLoad': True, 'WatchPaths': ['/etc/nfs.conf']}
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith('-') or set(args[1:]) - {'--write'}:
        sys.exit(__doc__)
    disk, write = args[0].rstrip('\\'), '--write' in args
    with open(B + r'\out\leo-airplane', 'rb') as f:
        program = f.read()
    if hashlib.sha256(program).hexdigest() != SHA:
        stop('out\\leo-airplane is not the tested file')
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        where = disk + r'\ios6\ROOTFS.HFS', None
        if write and (os.path.exists(disk + r'\ios6\HD2DATA.BIN') or os.path.exists(disk + r'\HD2DATA.BIN')):
            stop('HD2DATA.BIN is there')
        if write and (not os.environ.get('HD2_UNDO') or os.path.exists(os.environ['HD2_UNDO'])):
            stop('--write needs HD2_UNDO=FILE, a file that does not exist yet')
    else:
        where = disk, None if disk.upper().endswith('.HFS') else 'ios6/ROOTFS.HFS'
        if write and '\\RUN55\\' in os.path.abspath(disk).upper():
            stop('RUN55 is read-only')
        if write and where[1] and rp.qemu_running():
            stop('a qemu-system process is running: not touching a card image')
        if write and os.environ.get('HD2_UNDO') and os.path.exists(os.environ['HD2_UNDO']):
            stop('HD2_UNDO exists already')
    f, _size = rp.open_target(*where, False)
    try:
        c = Changes(f)
        c.v.lookup(WHAT['Program'])
        helper = c.v.read_file(OFF + HELPER)
        if plistlib.loads(helper) != WHAT:
            stop('the start file of SCHelper is not the one this step knows')
        start = c.v.read_file(OFF + START)
        if plistlib.loads(start) != JOB:
            stop('the start file of nfsconf is not the one this step knows')
        files = [(ON + HELPER, helper, 0o644), (PROGRAM, program, 0o755), (ON + START, start, 0o644)]
        there = [p for p, _d, _m in files if c.look(p)]
        for p, d, m in files:
            if p in there:
                have = c.v.perms(c.v.lookup(p))
                if c.v.read_file(p) != d or (have['uid'], have['gid'], have['mode'] & 0o7777) != (0, 0, m):
                    stop(p + ' is there and is another one')
        if len(there) == len(files):
            print('already installed' + (', nothing written' if write else ''))
            return
        for p, d, m in files:
            if p not in there:
                c.file(p, d, 0, 0, m)
        if c.free < KEEP_FREE:
            stop('only %d free blocks would be left' % c.free)
        c.finish()
        check(c, c.plan())
    except (Refused, FileNotFoundError) as e:
        stop(e)
    finally:
        f.close()
    print('PLAN OK: %d new files, %d writes and %d KB into free blocks; catalog checked; %d blocks stay free'
          % (len(files) - len(there), len(c.writes), sum(len(b) for _o, b in c.fresh) >> 10, c.free))
    if not write:
        return
    g, _size = rp.open_target(*where, True)
    c.commit(g)
    g.close()
    f, _size = rp.open_target(*where, False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        assert f.read(len(new)) == new, 'READ BACK DIFFERS at %d' % at
    f.close()
    print('WRITTEN AND READ BACK OK; undo journal:', os.environ.get('HD2_UNDO', 'none'))


main()
