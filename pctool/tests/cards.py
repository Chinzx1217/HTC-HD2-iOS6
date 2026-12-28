"""Cards for the tests: Folder(dir) = ROOTFS.HFS + HD2DATA.BIN in a folder; Emu(qcow2) = an emulator card (made with ROOTFS.HFS only read).
cards.py CARD.qcow2 songs-add FILE.. | songs | photos | photos-add FILE.. | apps | app-add IPA | app-del ID | undo | check"""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ.setdefault('HD2_UNDO_DIR', W + r'\pctool\out\undo')
sys.path.insert(0, W + r'\pctool\src')
import card  # noqa: E402


class Emu(card.Card):
    storage = True
    off = False

    def __init__(self, disk):
        self.disk = os.path.abspath(disk)
        os.environ['HD2_PERSIST_CARD'] = os.path.relpath(self.disk, W + r'\cydia\out\emu')
        keep = sys.modules.pop('hfs')
        sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools']
        import emu_persist as ep
        ep.DISK = self.disk
        self.P = ep.pc_side()
        sys.modules['hfs'] = keep
        self.image = self.disk

    def open_base(self):
        return self.P.Place(self.disk).base()

    def open_data(self, writable=False):
        return self.P.Place(self.disk).open(writable)

    def length(self):
        f = self.open_data()
        n = f.size
        f.close()
        return n

    def sync(self, f):
        f.flush()

    def place(self):
        return self.P.place_crc(self.P.Place(self.disk).runs())

    def serial(self):
        return 'E%07X' % (hash_name(self.disk) & 0xFFFFFFF)

    def direct(self):
        outer = self

        class R:
            f = outer.open_data()

            def read(self, pos, n):
                self.f.seek(pos)
                return self.f.read(n)

            def close(self):
                self.f.close()
        return R()


def hash_name(t):
    import zlib
    return zlib.crc32(os.path.basename(t).encode())


def bar(k, n):
    pass


if __name__ == '__main__':
    sys.stdout.reconfigure(errors='replace')
    k, cmd, rest = Emu(sys.argv[1]), sys.argv[2], sys.argv[3:]
    if cmd.startswith('song'):
        import songs
        if cmd == 'songs-add':
            print(songs.add(k, songs.gather(rest)[0], bar))
        if cmd == 'songs-del':
            print(songs.delete(k, rest, bar))
        print(songs.look(k))
    elif cmd.startswith('photo'):
        import photos
        if cmd == 'photos-add':
            print(photos.add(k, rest, bar))
        if cmd == 'photos-get':
            print(photos.copy_out(k, None, rest[0], bar))
        print(photos.look(k))
    elif cmd.startswith('app'):
        import apps
        if cmd == 'app-add':
            print(apps.install(k, rest[0], bar))
        if cmd == 'app-del':
            print(apps.remove(k, rest, bar))
        for a in apps.look(k)[0]:
            print(a)
    elif cmd == 'undo':
        print(k.undo(k.last(), bar))
    elif cmd == 'check':
        with k.reading() as (f, v):
            print('generation', f.s['generation'], 'places', f.places(), 'free MB', v.free_blocks * v.bs >> 20, 'room MB', k.room(f, v) >> 20)
