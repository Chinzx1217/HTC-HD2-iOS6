"""card_weather.py TARGET [--off] [--write] [--recorded]
card_weather.py --emu FILE.qcow2 [ON.qcow2] [--real]
Weather of iOS 6 with open-meteo.com instead of Yahoo's dead server, on the phone's card.
TARGET = the mounted card like G:, a bare ROOTFS.HFS (a copy for tests may be written, RUN55 never), or a raw card image X.img with
ios6/ROOTFS.HFS inside (written without an undo journal: keep a copy).
  1. /usr/libexec/ftp-proxy                       our program instead of Apple's helper for FTP over tethering; launchd starts it only
                                                  while Weather asks something
  2. /System/Library/LaunchDaemons/com.apple.ftp-proxy-embedded.plist     Apple's own unchanged file, copied out of LaunchDaemons.disabled
  3. /usr/local/libexec/leo-weather-cities.bin    towns, Yahoo's old city numbers, Chinese and Japanese city names
  4. /private/var/Managed Preferences/mobile/...  tells Weather.framework to ask 127.0.0.1:8021
  5. seven small pictures                         Open-Meteo and GeoNames instead of Yahoo and The Weather Channel
Without --write: TARGET is only read; the whole job runs on a picture of it in memory: written, read back, run a second time, undone.
--write needs HD2_UNDO=FILE (a new file): the same rehearsal first, then the card. The undo command is printed at the end.
--recorded: the program with recorded answers inside, for the emulator; only into an X.img, never on a drive.
--off: Apple's program and pictures again and no redirection; the other files stay and do nothing.
--emu: a small overlay file over the emulator's base card (only read), with the program that has recorded answers inside
(--real: with the phone's program). ON.qcow2: begin with what this overlay has (only read).
Never writes while HD2DATA.BIN is on the card. The kernel does not matter. Idle priority."""
import ctypes
import hashlib
import os
import plistlib
import subprocess
import sys
import tempfile

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(H)
sys.path[:0] = [H + r'\tools', W + r'\hd2-settings\next\tools', W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music']
from grow import Grow, check  # noqa: E402
from hfs_add import Refused, hfs, rp, tree_check  # noqa: E402

PROGRAM, JOB = '/usr/libexec/ftp-proxy', 'com.apple.ftp-proxy-embedded.plist'
JOBS, UNUSED = '/System/Library/LaunchDaemons/', '/System/Library/LaunchDaemons.disabled/'
CITIES = '/usr/local/libexec/leo-weather-cities.bin'
PREFS = '/private/var/Managed Preferences/mobile'
PREF = PREFS + '/var/mobile/Library/Preferences/com.apple.weather.plist'
URL = {'WeatherYQLBaseURL': 'http://127.0.0.1:8021/v1/yql'}
MARK = b'org.htcleo.weather\0'
SHA = {PROGRAM: 'e2a684cabd99641c'}                    # Apple's; the pictures are compared with ref\\root
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def pictures():
    top = H + r'\out\pictures'
    for d, _s, files in os.walk(top):
        for n in sorted(files):
            inside = '/' + os.path.relpath(os.path.join(d, n), top).replace('\\', '/')
            yield inside, read(os.path.join(d, n)), read(H + r'\ref\root' + inside.replace('/', '\\'))


def plan(f, off, program):
    c = Grow(f)
    v = c.v

    def put(path, data, mode):
        if not c.look(path):
            c.file(path, data, 0, 0, mode)
        else:
            c.put(path, data)
    # the program
    there = v.read_file(PROGRAM)
    p = v.perms(v.lookup(PROGRAM))
    if (p['uid'], p['gid'], p['mode'] & 0o7777) != (0, 0, 0o555):
        raise Refused(PROGRAM + ' has other rights than expected')
    if not hashlib.sha256(there).hexdigest().startswith(SHA[PROGRAM]) and MARK not in there:
        raise Refused(PROGRAM + ' on this card is one I do not know')
    apple = read(H + r'\ref\ftp-proxy.apple')
    assert hashlib.sha256(apple).hexdigest().startswith(SHA[PROGRAM])
    if off and not c.look(PREF):
        raise Refused('it is not on this card')
    if not off:
        assert MARK in program
        job = v.read_file(UNUSED + JOB)
        d = plistlib.loads(job)
        assert d['Program'] == PROGRAM and d['Sockets']['Listeners']['SockServiceName'] == '8021' and d['inetdCompatibility'] == {'Wait': False}
        put(CITIES, read(H + r'\out\leo-weather-cities.bin'), 0o644)
        if c.look(JOBS + JOB) and v.read_file(JOBS + JOB) != job:
            raise Refused('another ' + JOB + ' is on this card')
        put(JOBS + JOB, job, 0o644)
        path = PREFS
        for part in ('var', 'mobile', 'Library', 'Preferences'):
            path += '/' + part
            c.folder(path, 0, 0, 0o755)
    c.put(PROGRAM, apple if off else program)
    put(PREF, plistlib.dumps({} if off else URL), 0o644)
    for path, new, old in pictures():
        there = v.read_file(path)
        if there not in (new, old):
            raise Refused('%s on this card is another picture' % path)
        c.put(path, old if off else new)
    if c.free < KEEP_FREE:
        raise Refused('only %d free blocks would be left' % c.free)
    c.finish()
    n = check(c, c.plan())
    print('   %d new entries, %d writes (%d KB), %d KB into free blocks; catalog tree OK, %d records; %d blocks stay free'
          % (len(c.made), len(c.writes), sum(len(b) for _o, b in c.writes) >> 10, sum(len(b) for _o, b in c.fresh) >> 10, n, c.free), flush=True)
    return c


def commit(c, opener):
    """write, then read everything back and look at the volume again; opener(writable) -> file"""
    g = opener(True)
    c.commit(g)
    g.close()
    f = opener(False)
    for at, new in c.fresh + c.writes:
        f.seek(at)
        if f.read(len(new)) != new:
            raise SystemExit('READ BACK DIFFERS at %d' % at)
    v = hfs.Volume(f)
    tree_check(v)
    for path, data in [*c.replaced.items(), *c.moved.items(), *((p, r['data']) for p, r in c.made.items() if r['type'] == 2)]:
        if v.read_file(path) != data:
            raise SystemExit('READ BACK DIFFERS: ' + path)
    return f


def rehearse(image, inner, off, program):
    """everything on a copy-on-write picture in memory"""
    import overlay_card as oc
    import undo
    card, fsync = oc.Card(image), os.fsync
    if inner:
        card.f.close()
        card.f, card.size = rp.open_target(image, inner, False)
    os.fsync = lambda fd: None if fd == -1 else fsync(fd)
    logs = []
    try:
        with tempfile.TemporaryDirectory(prefix='leo-weather-') as d:
            log = d + r'\undo'

            def opener(writable):
                f = oc.View(card, writable)
                if writable:
                    f = undo.Journaled(f, log)
                    logs.append(f)
                return f
            c = plan(opener(False), off, program)
            if not c.writes and not c.fresh:
                print('   already so')
                return False
            v = hfs.Volume(commit(c, opener))
            second = plan(opener(False), off, program)
            assert not second.writes and not second.fresh and not second.made, 'a second run would change something'
            if not off:                                    # switching it off and on again
                keep = dict(card.d)
                commit(plan(opener(False), True, program), lambda w: oc.View(card, w))
                assert plistlib.loads(hfs.Volume(oc.View(card, False)).read_file(PREF)) == {}
                commit(plan(opener(False), False, program), lambda w: oc.View(card, w))
                card.d = keep
            for f in logs:
                f.log.close()
            back = oc.View(card, True)
            for at, new, old in undo.records(log)[::-1]:
                back.seek(at)
                assert undo.sha(back.read(len(old))) == new
                back.seek(at)
                back.write(old)
            bits, bs = c.old_bits, v.bs
            for s, data in card.d.items():
                card.f.seek(s * oc.SEC)
                b = s * oc.SEC // bs
                assert card.f.read(oc.SEC) == data or not bits[b >> 3] >> (7 - (b & 7)) & 1, 'undo leaves a used block changed'
            print('   rehearsal in memory OK: written, read back, second run changes nothing, %sundo journal gives every used byte back (%d writes)'
                  % ('' if off else 'off and on again, ', len(undo.records(log))), flush=True)
            return True
    finally:
        os.fsync = fsync
        card.f.close()


def overlay_sectors(path, base):
    """the changed sectors of a qcow2 made by bt_emu.py (version 2, 64 KB clusters, not compressed)"""
    import struct
    d, out = read(path), {}
    magic, version, at, n, bits, _size, crypt, l1n, l1 = struct.unpack_from('>4sIQIIQIIQ', d)
    if (magic, version, bits, crypt) != (b'QFI\xfb', 2, 16, 0) or d[at:at + n].decode().lower() != base.replace('\\', '/').lower():
        stop('%s is no overlay over %s' % (path, base))
    mask, c = (1 << 56) - 512, 1 << 16
    for i in range(l1n):
        table = struct.unpack_from('>Q', d, l1 + 8 * i)[0] & mask
        for k in range(c // 8 if table else 0):
            entry = struct.unpack_from('>Q', d, table + 8 * k)[0]
            assert not entry >> 62 & 1, 'compressed'
            if entry & mask:
                data, first = d[entry & mask:(entry & mask) + c], (i * (c // 8) + k) * (c // 512)
                assert len(data) == c
                out.update((first + x, data[512 * x:512 * x + 512]) for x in range(c // 512))
    return out


def emulator(path, on, real_program):
    import bt_emu
    import fatfile
    import overlay_card as oc
    if os.path.exists(path):
        stop('%s exists already' % path)
    real = rp.open_target
    card = oc.install(bt_emu.BASE)
    if on:
        card.d.update(overlay_sectors(on, bt_emu.BASE))
    fatfile.open = lambda p, mode='rb': oc.View(card, '+' in mode)

    def opener(writable):
        return real(bt_emu.BASE, 'ios6/ROOTFS.HFS', writable)[0]
    commit(plan(opener(False), False, read(H + (r'\out\leo-weather' if real_program else r'\out\leo-weather-emu'))), opener)
    bt_emu.qcow2(path, bt_emu.BASE, card.d, card.size)


def main():
    a = sys.argv[1:]
    if a and a[0] == '--emu':
        names = [x for x in a[1:] if x != '--real']
        if len(names) not in (1, 2):
            sys.exit(__doc__)
        try:
            return emulator(names[0], names[1] if len(names) == 2 else None, '--real' in a)
        except Refused as e:
            stop(e)
    if not a or a[0].startswith('--') or set(a[1:]) - {'--write', '--off', '--recorded'}:
        sys.exit(__doc__)
    disk, write, off, journal = a[0].rstrip('\\'), '--write' in a, '--off' in a, os.environ.pop('HD2_UNDO', None)
    inner = None
    if len(disk) == 2:
        if not os.path.isfile(disk + r'\XNUNEW\zImage'):
            stop('this is not the HD2 card')
        image = disk + r'\ios6\ROOTFS.HFS'
    elif disk.lower().endswith('.img'):
        image, inner = os.path.abspath(disk), 'ios6/ROOTFS.HFS'
        if write and rp.qemu_running():
            stop('an emulator runs; it could be using this image')
    else:
        image = os.path.abspath(disk)
        if not image.upper().endswith('ROOTFS.HFS') or not os.path.isfile(image):
            stop('no ROOTFS.HFS at %s' % image)
        if write and '\\RUN55\\' in image.upper():
            stop('RUN55 is read-only')
    if write and not inner and (not journal or os.path.exists(journal) or not os.path.isdir(os.path.dirname(os.path.abspath(journal)))):
        stop('--write needs HD2_UNDO=FILE, a file that does not exist yet in a folder that does')
    if rp.storage_there(image, inner):
        if write:
            stop('ios6\\HD2DATA.BIN (permanent storage) is on this card and fits only the ROOTFS.HFS it was made for')
        print('NOTE: ios6\\HD2DATA.BIN (permanent storage) is on this card; --write would refuse')
    if '--recorded' in a and not inner:
        stop('--recorded is only for a card image of the emulator')
    program = read(H + (r'\out\leo-weather-emu' if '--recorded' in a else r'\out\leo-weather'))
    print('leo-weather', hashlib.sha256(program).hexdigest(), '\ncities     ', hashlib.sha256(read(H + r'\out\leo-weather-cities.bin')).hexdigest())
    try:
        todo = rehearse(image, inner, off, program)
        if not write:
            return print('PLAN OK, nothing written')
        if not todo:
            return print('nothing to do, nothing written')
        if inner:
            c = plan(rp.open_target(image, inner, False)[0], off, program)
            commit(c, lambda w: rp.open_target(image, inner, w)[0]).close()
            return print('WRITTEN AND READ BACK OK (image file, no undo journal)')
        journal = os.path.abspath(journal)
        back = 'python -B "%s" "%s" "%s" --write' % (W + r'\tools\undo.py', journal, image)
        with open(image, 'rb') as f:
            c = plan(f, off, program)
    except Refused as e:
        stop(e)
    os.environ['HD2_UNDO'] = journal
    try:
        commit(c, lambda w: rp.open_target(image, None, w)[0]).close()
    except BaseException:
        print('WRITING FAILED. ' + ('Put everything back with:\n' + back if os.path.exists(journal) else 'Nothing in use was changed.'))
        raise
    r = subprocess.run([sys.executable, '-B', W + r'\tools\undo.py', journal, image], capture_output=True, text=True)
    print((r.stdout + r.stderr).strip())
    print('WRITTEN AND READ BACK OK. Undo (before anything else is written to the card): ' + back)


main()
