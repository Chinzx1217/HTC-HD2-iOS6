"""card_search.py TARGET [--remove] [--kernel FILE] [--write]
card_search.py --emu FILE.qcow2 [--kernel FILE]
Puts /usr/lib/leo-search.dylib (search-smooth\\out) on the card, or takes it out again with --remove.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS (never written).
Without --write: TARGET is only read. The whole job runs on a copy-on-write picture of the card in memory: written, read back, run a
second time ("already"), taken out again, and the undo journal put back; whole catalog tree, free blocks, no block with two owners.
--write needs HD2_UNDO=FILE (a new file): the same rehearsal first, then the card. The undo command is printed at the end.
--kernel FILE: also check that this zImage knows exactly this library; with another one the phone would not use it.
--emu: a small overlay file over the emulator's base card (that one is only read), with the library in it.
The file does nothing without a kernel made with patch_kernel.py; the order of the two does not matter.
The file writer is back-key\\tools\\card_back.py, with another name in it."""
import argparse
import contextlib
import io
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
LIB = W + r'\search-smooth\out\leo-search.dylib'
sys.dont_write_bytecode = True
sys.path[:0] = [W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\music']
KEEP_FREE = 512


def stop(text):
    sys.exit('STOP: %s; nothing written' % text)


def one():
    """card_back.py for our file; the target is argv[1]"""
    if '--write' in sys.argv and not os.environ.get('HD2_UNDO'):
        stop('HD2_UNDO is missing')
    path = W + r'\back-key\tools\card_back.py'
    text = open(path, encoding='utf-8').read()
    for old, new in (("FOLDER, NAME, MODEL = '/usr/lib', 'leo-back.dylib', 'dyld'", "FOLDER, NAME, MODEL = '/usr/lib', 'leo-search.dylib', 'dyld'"),
                     (r"open(W + r'\back-key\out\leo-back.dylib', 'rb')", 'open(%r, "rb")' % LIB)):
        assert text.count(old) == 1, 'card_back.py has changed: ' + old
        text = text.replace(old, new)
    exec(compile(text, path, 'exec'), {'__file__': path, '__name__': '__main__'})


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('target', nargs='?')
    ap.add_argument('--write', action='store_true')
    ap.add_argument('--remove', action='store_true')
    ap.add_argument('--kernel')
    ap.add_argument('--emu')
    a = ap.parse_args()
    if bool(a.emu) == bool(a.target) or a.emu and (a.write or a.remove):
        sys.exit(__doc__)
    journal = os.environ.pop('HD2_UNDO', None)
    if a.write and (not journal or os.path.exists(journal) or not os.path.isdir(os.path.dirname(os.path.abspath(journal)))):
        stop('--write needs HD2_UNDO=FILE, a file that does not exist yet in a folder that does')
    if a.kernel:
        r = subprocess.run([sys.executable, '-B', HERE + r'\patch_kernel.py', 'kernel', a.kernel], capture_output=True, text=True)
        print((r.stdout + r.stderr).strip(), flush=True)
        if r.returncode:
            stop('the kernel does not fit')

    import fatfile
    import hfs
    import overlay_card as oc
    import rootfs_patch as rp
    import undo
    from hfs_add import tree_check
    real_open, real_fsync, real_run = rp.open_target, os.fsync, rp.qemu_running
    oc.DIRS.append(HERE)

    def step(words, *need):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            oc.run(card, ('card_search.py --one ' + words).strip())
        text = out.getvalue().strip()
        print('\n'.join('   ' + x for x in text.splitlines()), flush=True)
        if not any(n in text for n in need):
            stop('this does not go on this card')
        return text

    def owners(view):
        """how many blocks belong to two files"""
        v, seen, bad = hfs.Volume(view), set(), 0
        for r in v.records().values():
            if r['type'] == 2:
                for at, n in v.data_fork(r).extents:
                    bad += sum(b in seen for b in range(at, at + n))
                    seen.update(range(at, at + n))
        return bad

    def look(text, view):
        n, free, bad = tree_check(hfs.Volume(view)), hfs.Volume(view).free_blocks, owners(view)
        print('%s: catalog tree OK, %d records; %d free blocks; %d blocks with two owners' % (text, n, free, bad), flush=True)
        return free, bad

    if a.emu:
        import bt_emu
        if os.path.exists(a.emu):
            stop('%s exists already' % a.emu)
        image, card = bt_emu.BASE, oc.install(bt_emu.BASE)
        rp.open_target = real_open                       # through the FAT layer, that one gets the picture in memory
        fatfile.open = lambda path, mode='rb': oc.View(card, '+' in mode)

        def view():
            return real_open(image, 'ios6/ROOTFS.HFS', False)[0]
    else:
        target = a.target.rstrip('\\')
        image = target + r'\ios6\ROOTFS.HFS' if len(target) == 2 else target
        if not os.path.isfile(image) or not image.upper().endswith('.HFS'):
            stop('no ROOTFS.HFS at %s' % image)
        if a.write and len(target) != 2:
            stop('a bare image is only read')
        if rp.storage_there(image):
            if a.write:
                stop('ios6\\HD2DATA.BIN (permanent storage) is on this card and fits only the ROOTFS.HFS it was made for')
            print('NOTE: ios6\\HD2DATA.BIN (permanent storage) is on this card; --write would refuse')
        card = oc.install(image)

        def view():
            return oc.View(card, False)

    with tempfile.TemporaryDirectory(prefix='leo-search-') as d:
        log = d + r'\undo'
        logs = []

        def journaled(_target, _inner, writable):
            f = oc.View(card, writable)
            if writable:
                f = undo.Journaled(f, log)
                logs.append(f.log)
            return f, card.size
        if not a.emu:
            rp.open_target = journaled
        os.environ['HD2_UNDO'] = 'rehearsal in memory'
        free, bad = look('before', view())
        flag = '--remove ' if a.remove else ''
        text = step(flag + '--write', 'WRITTEN AND READ BACK OK', 'already installed', 'not installed')
        step(flag, 'already installed', 'not installed')
        left, bad_now = look('after', view())
        if bad_now != bad:
            stop('two files share a block afterwards')
        if left < KEEP_FREE:
            stop('only %d free blocks would be left' % left)
        if not a.emu:
            if os.path.exists(log):                      # the journal, as tools\\undo.py uses it
                for f in logs:
                    f.close()
                keep = dict(card.d)
                back = oc.View(card, True)
                for at, _new, old in undo.records(log)[::-1]:
                    back.seek(at)
                    back.write(old)
                for s, data in card.d.items():
                    card.f.seek(s * oc.SEC)
                    if card.f.read(oc.SEC) != data:
                        stop('the undo journal does not give the old bytes back')
                print('undo journal: every byte as before (%d writes)' % len(undo.records(log)))
                card.d = keep
            if not a.remove:
                keep = dict(card.d)
                step('--remove --write', 'WRITTEN AND READ BACK OK')
                gone, bad_now = look('after taking it out again', view())
                if bad_now != bad or gone <= left or left < free != gone:
                    stop('taking it out does not free its blocks (%d, %d, %d)' % (free, left, gone))
                card.d = keep
                for f in logs:
                    f.close()
        os.environ.pop('HD2_UNDO')

    if a.emu:
        bt_emu.qcow2(a.emu, bt_emu.BASE, card.d, card.size)
        return print('written: %s (%d bytes)' % (a.emu, os.path.getsize(a.emu)))
    if not a.write:
        return print('PLAN OK, nothing written')

    os.fsync, rp.open_target, rp.qemu_running = real_fsync, real_open, real_run
    journal = os.path.abspath(journal)
    back = 'python -B "%s" "%s" "%s" --write' % (W + r'\tools\undo.py', journal, image)
    r = subprocess.run([sys.executable, '-B', __file__, '--one', target, '--write'] + ['--remove'] * a.remove,
                       env=dict(os.environ, HD2_UNDO=journal), capture_output=True, text=True)
    text = (r.stdout + r.stderr).strip()
    print(text, flush=True)
    if not any(t in text for t in ('WRITTEN AND READ BACK OK', 'already installed', 'not installed')):
        sys.exit('STOP: writing failed.' + (' Put everything back with:\n' + back if os.path.exists(journal) else ' Nothing was changed.'))
    with open(image, 'rb') as f:
        if look('read from the card', f)[1] != bad:
            sys.exit('STOP: two files share a block. Put everything back with:\n' + back)
    print('ALL WRITTEN. Undo: ' + back if os.path.exists(journal) else 'It was already so, nothing changed.')


if __name__ == '__main__':
    if '--one' in sys.argv:
        sys.argv.remove('--one')
        one()
    else:
        main()
