"""test_lib.py   the finished keyvib2\\out2\\leo-search.dylib (the ARM file itself) in the small processor of voice\\test\\test_panel.py:
1. every scene of the search page, Windows key, Home switch and Voice Control panel again, on a kernel without kern.leokeyvib and with it;
2. the key vibration: which sounds report a key, and that Apple's own code always runs. Proves our file's logic, not UIKit's answers."""
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'voice' / 'test'))
import test_panel as p  # noqa: E402

t, old = p.t, p.old
t.DATA = (HERE / 'out2' / 'leo-search.dylib').read_bytes()
ROWS = {'_playSystemSound:': (0x4200, 'UIDevice', 'v12@0:4L8'), '_playClickIfNecessary': (0x4201, 'UIPickerTableView', 'v8@0:4')}


class Key:
    node = False
    differs = None

    def launch(self):
        self.vib, self.taps, self.apple = {}, [], []
        assert len(self.observers) == 5
        for fn in self.observers * 2:
            self.call(fn)

    def c__sysctlnametomib(self, a):
        assert self.text(a[0]) == 'kern.leokeyvib'
        if not self.node:
            return 0xffffffff
        self.mu.mem_write(a[1], struct.pack('<2I', 1, 77))
        self.mu.mem_write(a[2], struct.pack('<I', 2))
        return 0

    def c__sysctl(self, a):
        sp = self.mu.reg_read(t.r.UC_ARM_REG_SP)
        new, size = struct.unpack('<2I', self.mu.mem_read(sp, 8))
        assert a[1] == 2 and a[2] == a[3] == 0 and size == 12 and struct.unpack('<2I', self.mu.mem_read(a[0], 8)) == (1, 77)
        self.taps.append(struct.unpack('<3I', self.mu.mem_read(new, 12)))
        return 0

    def find(self, a, kind):
        row = ROWS.get(self.text(a[1]))
        if row:
            return row[0] if a[0] != 0x5555 and self.name_of(a[0]) == row[1] else 0
        return super().find(a, kind)

    def c__method_getTypeEncoding(self, a):
        for at, _c, types in ROWS.values():
            if a[0] == at:
                return self.string(types + ('x' if at == self.differs else ''))
        return super().c__method_getTypeEncoding(a)

    def c__method_getImplementation(self, a):
        return self.trap_for('vib%d' % (a[0] - 0x4200)) if a[0] >= 0x4200 else super().c__method_getImplementation(a)

    def c__method_setImplementation(self, a):
        if a[0] < 0x4200:
            return super().c__method_setImplementation(a)
        assert a[0] not in self.vib
        self.vib[a[0]] = a[1]

    def m_vib0(self, a):
        self.apple.append((a[0], a[2]))

    def m_vib1(self, a):                                            # a picker: Apple's code asks for the same sound from inside
        self.apple.append('wheel')
        self.call_first(self.vib[0x4200], 0x801, self.string('_playSystemSound:'), 1104)

    def call_first(self, fn, *args):
        if len(args) == 2:
            return super().call_first(fn, *args)
        at = self.string('x' * 48) + 3 & ~3                         # three arguments: r0, r1, r2, blx fn, back
        self.mu.mem_write(at, struct.pack('<8H5I', 0x4803, 0x4904, 0x4a04, 0x4b06, 0x4798, 0x4b04, 0x4718, 0xbf00,
                                          *args, self.mu.reg_read(t.r.UC_ARM_REG_LR), fn))
        self.mu.reg_write(t.r.UC_ARM_REG_LR, at | 1)


class World(Key, p.World):
    pass


class Phone(Key, p.Phone):
    pass


def again(what):
    t.World = old.World = p.World = World
    old.Phone = p.Phone = Phone
    n = sum(1 for _ in t.scenes()) + sum(1 for _ in old.scenes()) + sum(1 for _ in p.scenes())
    print('ok   %d scenes of search page, Windows key, Home switch, Voice Control panel: %s' % (n, what), flush=True)


def keys():
    w = Phone()
    name = w.string('_playSystemSound:')
    assert set(w.vib) == {0x4200, 0x4201}
    for number, count in ((1104, 1), (1103, 1), (1105, 0), (1108, 0), (4095, 0)):
        w.taps, w.apple = [], []
        w.call(w.vib[0x4200], 0x801, name, number)
        assert w.taps == [(1, 2, 0)] * count and w.apple == [(0x801, number)], number
    print('ok   key and refused key report once; repeats, screenshot sound and others do not; Apple\'s own code always runs')
    w.taps, w.apple = [], []
    w.call(w.vib[0x4201], 0x802, w.string('_playClickIfNecessary'))
    assert w.apple == ['wheel', (0x801, 1104)] and w.taps == []
    w.call(w.vib[0x4200], 0x801, name, 1104)
    assert len(w.taps) == 1
    print('ok   the wheels of a picker do not count, the next key does')
    for at in (0x4200, 0x4201):
        class Other(Phone):
            differs = at
        assert not Other().vib
    print('ok   another UIKit: nothing replaced')


again('kernel without kern.leokeyvib')
assert not Phone().vib
Key.node = True
again('kernel with kern.leokeyvib')
keys()
print('ALL OK')
