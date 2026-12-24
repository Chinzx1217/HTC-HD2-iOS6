"""test_pc.py : runs the finished out/leo-search.dylib (the ARM file itself) in a small ARM processor on the PC,
with a made-up SpringBoard around it, and checks what it asks SpringBoard to do and when.
It proves the logic and the calling conventions of our file, not how the real SpringBoard and UIKit answer."""
import re
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn import arm_const as r

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent.parent
DATA = (HERE / 'out' / 'leo-search.dylib').read_bytes()
ROWS = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", (HERE / 'src' / 'leosearch.c').read_text(encoding='utf-8'))
SLIDE, TRAP, HEAP, STACK = 0x10000000, 0x20000000, 0x30000000, 0x40000000
KEYS = ['show', 'put', 'scrolling', 'showing', 'visible', 'searchController', 'searchView', 'window', 'transform',
        'setTransform', 'begin', 'curve', 'from', 'duration', 'commit']


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


class World:
    """one SpringBoard: BREAK = index of a method that is missing ('gone') or has other types ('types') or is inherited ('inherited')"""

    def __init__(self, broken=None, how=None):
        self.broken, self.how = broken, how
        self.calls, self.said, self.replaced = [], b'', {}
        self.names, self.traps, self.observer, self.timer, self.timers = {}, [], None, None, 0
        self.index, self.kb, self.moving, self.tr = 0, False, False, (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
        self.mu = m = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB)
        m.reg_write(r.UC_ARM_REG_C1_C0_2, m.reg_read(r.UC_ARM_REG_C1_C0_2) | 0xf << 20)     # floating point on
        m.reg_write(r.UC_ARM_REG_FPEXC, 0x40000000)
        for base, size in ((TRAP, 0x10000), (HEAP, 0x100000), (STACK, 0x100000)):
            m.mem_map(base, size)
        m.mem_write(TRAP, b'\x70\x47' * 0x8000)                     # bx lr
        self.heap = HEAP + 16
        self.load()
        m.hook_add(uc.UC_HOOK_CODE, self.trap, begin=TRAP, end=TRAP + 0xffff)
        self.imps = [self.trap_for(k) for k in KEYS]
        for a in self.init:
            self.call(a)
        self.launch()

    # ---- the file
    def load(self):
        m, segs, self.init, o, info = self.mu, [], [], 28, None
        for _ in range(u32(DATA, 16)):
            cmd, size = struct.unpack_from('<2I', DATA, o)
            if cmd == 1:
                va, vs, fo, fs = struct.unpack_from('<4I', DATA, o + 24)
                segs.append(va)
                m.mem_map(SLIDE + va, (vs + 0xfff) & ~0xfff)
                m.mem_write(SLIDE + va, DATA[fo:fo + fs])
                for k in range(u32(DATA, o + 48)):
                    q = o + 56 + 68 * k
                    if u32(DATA, q + 56) & 255 == 9:                # mod_init_func
                        a, n = struct.unpack_from('<2I', DATA, q + 32)
                        self.init += [SLIDE + u32(DATA, u32(DATA, q + 40) + 4 * i) for i in range(n // 4)]
            elif cmd in (0x22, 0x80000022):
                info = struct.unpack_from('<10I', DATA, o + 8)
            o += size
        self.segs = segs
        self.opcodes(info[0], info[1], True)
        self.opcodes(info[2], info[3], False)
        self.opcodes(info[6], info[7], False)

    def opcodes(self, at, n, rebase):
        p, end, seg, off, name, add = at, at + n, 0, 0, '', 0

        def leb():
            nonlocal p
            v = s = 0
            while True:
                b = DATA[p]
                p += 1
                v |= (b & 127) << s
                s += 7
                if not b & 128:
                    return v

        def fix(times=1, skip=0):
            nonlocal off
            for _ in range(times):
                a = SLIDE + self.segs[seg] + off & 0xffffffff
                v = u32(self.mu.mem_read(a, 4), 0) + SLIDE if rebase else self.symbol(name) + add
                self.mu.mem_write(a, struct.pack('<I', v & 0xffffffff))
                off = (off + 4 + skip) & 0xffffffff

        while p < end:
            op, imm = DATA[p] & 0xf0, DATA[p] & 15
            p += 1
            if rebase:
                if op == 0x20: seg, off = imm, leb()                # noqa: E701
                elif op == 0x30: off += leb()                       # noqa: E701
                elif op == 0x40: off += imm * 4                     # noqa: E701
                elif op == 0x50: fix(imm)                           # noqa: E701
                elif op == 0x60: fix(leb())                         # noqa: E701
                elif op == 0x70: fix(1, leb())                      # noqa: E701
                elif op == 0x80: t = leb(); fix(t, leb())           # noqa: E701,E702
                else: assert op in (0, 0x10), hex(op)               # noqa: E701
            else:
                if op == 0x40:
                    e = DATA.index(b'\0', p)
                    name, p = DATA[p:e].decode(), e + 1
                elif op == 0x20 or op == 0x30: leb() if op == 0x20 else None  # noqa: E701
                elif op == 0x60: add = leb()                        # noqa: E701
                elif op == 0x70: seg, off = imm, leb()              # noqa: E701
                elif op == 0x80: off += leb()                       # noqa: E701
                elif op == 0x90: fix()                              # noqa: E701
                elif op == 0xa0: fix(); off += leb()                # noqa: E701,E702
                elif op == 0xb0: fix(); off += imm * 4              # noqa: E701,E702
                elif op == 0xc0: t = leb(); fix(t, leb())           # noqa: E701,E702
                else: assert op in (0, 0x10, 0x50), hex(op)         # noqa: E701

    def symbol(self, name):
        if name not in self.names:
            if name == '_kCFRunLoopDefaultMode':
                self.names[name] = self.word(0xdef0)
            elif name == '___CFConstantStringClassReference':
                self.names[name] = self.word(0)
            else:
                self.names[name] = self.trap_for(name)
        return self.names[name]

    def trap_for(self, what):
        self.traps.append(what)
        return TRAP + 4 * (len(self.traps) - 1) | 1

    def word(self, v):
        self.heap += 16
        self.mu.mem_write(self.heap, struct.pack('<I', v))
        return self.heap

    def text(self, a):
        s = bytes(self.mu.mem_read(a, 200))
        return s[:s.index(b'\0')].decode()

    def string(self, s):
        self.heap += 256
        self.mu.mem_write(self.heap, s.encode() + b'\0')
        return self.heap

    # ---- calls
    def call(self, fn, *args):
        m = self.mu
        sp = STACK + 0xff000 - 64
        m.mem_write(sp, struct.pack('<%dI' % max(len(args) - 4, 0), *args[4:]))
        keep = [0x44400000 + i for i in range(8)]
        for i in range(4):
            m.reg_write(r.UC_ARM_REG_R0 + i, args[i] if i < len(args) else 0xdead)
        for i in range(8):
            m.reg_write(r.UC_ARM_REG_R4 + i, keep[i])
        m.reg_write(r.UC_ARM_REG_SP, sp)
        m.reg_write(r.UC_ARM_REG_LR, TRAP + 0xff00 | 1)
        m.emu_start(fn, TRAP + 0xff00, count=200000)
        assert m.reg_read(r.UC_ARM_REG_PC) == TRAP + 0xff00, 'did not return'
        assert m.reg_read(r.UC_ARM_REG_SP) == sp and all(m.reg_read(r.UC_ARM_REG_R4 + i) == keep[i] for i in range(8) if i != 5), 'registers not kept'

    def trap(self, m, at, _size, _u):
        i = (at - TRAP) // 4
        if i >= len(self.traps):
            return
        a = [m.reg_read(r.UC_ARM_REG_R0 + k) for k in range(4)] + list(struct.unpack('<8I', m.mem_read(m.reg_read(r.UC_ARM_REG_SP), 32)))
        what = self.traps[i]
        out = getattr(self, 'c_' + what, None)
        if out is None:
            out = getattr(self, 'm_' + what)
        v = out(a)
        m.reg_write(r.UC_ARM_REG_R0, (v or 0) & 0xffffffff)

    # C library, CoreFoundation, Objective-C runtime
    def c__CFNotificationCenterGetLocalCenter(self, a): return 0xcccc
    def c__CFNotificationCenterAddObserver(self, a): self.observer = a[2]
    def c__CFAbsoluteTimeGetCurrent(self, a): self.mu.reg_write(r.UC_ARM_REG_R1, 0); return 0  # noqa: E702
    def c__CFRunLoopGetMain(self, a): return 0xaaaa

    def c__CFRunLoopTimerCreate(self, a):
        assert self.timer is None, 'two timers'
        # allocator, double first, double interval, flags, order, callout, context
        words = [a[1], a[2], a[3]] + a[4:]
        self.callout = next(x for x in words if SLIDE <= x < SLIDE + 0x10000)
        self.timer, self.timers = 'made', self.timers + 1
        return 0x7177

    def c__CFRunLoopAddTimer(self, a):
        assert a[:3] == [0xaaaa, 0x7177, 0xdef0], [hex(x) for x in a[:3]]
        self.timer = 'runs'

    def c__CFRunLoopTimerInvalidate(self, a): self.timer = None
    def c__CFRelease(self, a): assert a[0] == 0x7177
    def c__strcmp(self, a): return self.text(a[0]) != self.text(a[1])
    def c__strlen(self, a): return len(self.text(a[0]))
    def c__write(self, a): self.said += bytes(self.mu.mem_read(a[1], a[2]))
    def c__memcpy(self, a): self.mu.mem_write(a[0], bytes(self.mu.mem_read(a[1], a[2]))); return a[0]  # noqa: E702

    def c__strlcat(self, a):
        s = (self.text(a[0]) + self.text(a[1]))[:a[2] - 1]
        self.mu.mem_write(a[0], s.encode() + b'\0')
        return len(s)

    def c__objc_getClass(self, a):
        name = self.text(a[0])
        return 0 if self.how == 'class' and name == ROWS[self.broken][1] else self.word(0) if not hasattr(self, 'k_' + name) and not setattr(self, 'k_' + name, self.word(0)) else getattr(self, 'k_' + name)

    def c__sel_registerName(self, a): return a[0]
    def c__class_getSuperclass(self, a): return 0x5555

    def find(self, a, kind):
        name = self.text(a[1])
        i = next(k for k, row in enumerate(ROWS) if row[2] == name and row[0] == kind)
        if a[0] == 0x5555:
            return 0x1000 + i if i == self.broken and self.how == 'inherited' else 0
        return 0 if i == self.broken and self.how == 'gone' else 0x1000 + i

    def c__class_getInstanceMethod(self, a): return self.find(a, '-')
    def c__class_getClassMethod(self, a): return self.find(a, '+')
    def c__method_getImplementation(self, a): return self.imps[a[0] - 0x1000]

    def c__method_getTypeEncoding(self, a):
        i = a[0] - 0x1000
        return self.string(ROWS[i][3] + ('x' if i == self.broken and self.how == 'types' else ''))

    def c__method_setImplementation(self, a): self.replaced[KEYS[a[0] - 0x1000]] = a[1]

    # SpringBoard and UIKit
    def m_show(self, a):
        assert a[0] == 0x100
        self.calls.append(('SHOW', a[2] & 255))
        self.put_from_apple(a[2] & 255, 1)
    def m_put(self, a):
        assert a[0] == 0x300 and a[5] in (0, 0xb10c), a[:6]
        self.calls.append(('PUT', a[2] & 255, a[3] & 255, a[4] & 255) + (('block',) if a[5] else ()))
        self.kb = bool(a[2] & 255)
    def m_scrolling(self, a): assert a[0] == 0x100; return 0xffffff00 | self.moving   # only the low byte counts  # noqa: E702
    def m_showing(self, a): assert a[0] == 0x100; return 0xffffff00 | (self.index == -1)  # noqa: E702
    def m_visible(self, a): assert a[0] == 0x300; return 0xffffff00 | self.kb  # noqa: E702
    def m_searchController(self, a): assert a[0] == 0x100; return 0x200  # noqa: E702
    def m_searchView(self, a): assert a[0] == 0x200; return 0x300  # noqa: E702
    def m_window(self, a): assert a[2] & 255 == 0; return 0x400  # noqa: E702
    def m_transform(self, a):
        assert a[1] == 0x400
        self.mu.mem_write(a[0], struct.pack('<6f', *self.tr))
        return a[0]
    def m_setTransform(self, a):
        assert a[0] == 0x400
        self.tr = struct.unpack('<6f', struct.pack('<6I', a[2], a[3], *a[4:8]))
        self.calls.append(('MOVE', self.tr[5], self.open))
    open = False
    def m_begin(self, a): self.open = True; assert not a[2] and not a[3]  # noqa: E702
    def m_commit(self, a): assert self.open; self.open = False  # noqa: E702
    def m_curve(self, a): assert a[2] == 0 and self.open  # noqa: E702
    def m_from(self, a): assert a[2] == 1 and self.open  # noqa: E702
    def m_duration(self, a): assert struct.unpack('<d', struct.pack('<2I', a[2], a[3]))[0] == 0.25 and self.open  # noqa: E702

    def put_from_apple(self, on, animated):
        """the real method goes through our replaced one; here only its end is needed"""
        self.kb = bool(on)

    # ---- what happens to the phone
    def launch(self):
        assert self.observer
        self.call(self.observer)
        self.call(self.observer)                                    # told twice: installed once

    def wish(self, on):
        self.call(self.replaced['show'], 0x100, 0x111, 0xabcdef00 | on)

    def other(self, on, animated=0, defer=0, block=0):
        self.call(self.replaced['put'], 0x300, 0x222, 0xabcdef00 | on, 0x77777700 | animated, 0x66666600 | defer, block)

    def tick(self, n=1):
        for _ in range(n):
            if self.timer:
                self.call(self.callout, 0x7177, 0)

    def done(self):
        out, self.calls = self.calls, []
        return out


def scenes():
    w = World()
    assert w.said == b'leo-search: on\n' and set(w.replaced) == {'show', 'put'}, (w.said, w.replaced)
    assert w.timer is None

    # to the search page: nothing while it glides, the keyboard after it rests
    w.moving = True
    w.wish(1)
    w.tick(8)
    assert w.done() == [] and w.timer == 'runs'
    w.index = -1
    w.tick(3)
    w.moving = False
    w.tick(1)
    assert w.done() == []
    w.tick(1)
    assert w.done() == [('SHOW', 1)] and w.timer is None and w.kb
    yield 'to the search page: keyboard asked for once, after the page rests'

    # back: slide at once, put away when it rests, many wishes in between cost nothing
    w.moving = True
    w.wish(0)
    assert w.done() == [('MOVE', 260.0, True)]
    for _ in range(20):
        w.wish(0)
    assert w.done() == []
    w.index = 0
    w.tick(8)
    assert w.done() == []
    w.moving = False
    w.wish(0)                                                       # scrollViewDidEndDecelerating:
    w.tick(2)
    assert w.done() == [('MOVE', 0.0, False), ('PUT', 0, 0, 0)] and w.timer is None and not w.kb
    yield 'back to the icons: window slides at once, put away after the page rests'

    # a very short way back: the slide is not cut off
    w.kb, w.index = True, 0
    w.wish(0)
    w.done()
    w.tick(5)
    assert w.done() == []
    w.tick(1)
    assert w.done() == [('MOVE', 0.0, False), ('PUT', 0, 0, 0)]
    yield 'the slide always gets its 0.25 s'

    # turned round half way, both kinds
    w.kb, w.index, w.moving = True, -1, True
    w.wish(0)
    w.wish(1)
    assert w.done() == [('MOVE', 260.0, True), ('MOVE', 0.0, True)]
    w.moving = False
    w.tick(9)
    assert w.done() == [] and w.kb and w.timer is None
    w.wish(0)
    w.tick(9)                                                       # rests on search without another wish
    assert w.done() == [('MOVE', 260.0, True), ('MOVE', 0.0, True)] and w.kb
    yield 'turned round half way: the keyboard slides back, nothing is built again'

    # a wish to show, but the page went back
    w.kb, w.index, w.moving = False, 0, True
    w.wish(1)
    w.wish(0)
    assert w.done() == [('SHOW', 0)]                                # Apple's own call, the keyboard is not there
    w.moving = False
    w.tick(9)
    assert w.done() == [] and w.timer is None
    w.wish(1)
    w.tick(9)                                                       # index 0: not the search page
    assert w.done() == [] and w.timer is None
    yield 'changed mind before the keyboard came: it does not come'

    # somebody else decides: lock, app, home button
    w.index, w.moving = -1, True
    w.wish(1)
    w.other(0)
    assert w.done() == [('PUT', 0, 0, 0)]
    w.moving = False
    w.tick(9)
    assert w.done() == []
    w.kb = True
    w.wish(0)
    w.other(0, 1, 0, 0xb10c)
    assert w.done() == [('MOVE', 260.0, True), ('MOVE', 0.0, False), ('PUT', 0, 1, 0, 'block')]
    w.tick(9)
    assert w.done() == [] and w.timer is None
    w.other(1, 1, 1)
    assert w.done() == [('PUT', 1, 1, 1)]
    yield 'lock, app switch and other callers: Apple\'s behaviour at once, our plans dropped'

    # the window is already moved or scaled by SpringBoard: hands off
    w.kb, w.index, w.tr = True, 0, (1.0, 0.0, 0.0, 1.0, 0.0, -96.0)
    w.wish(0)
    assert w.done() == [('SHOW', 0)] and w.tr[5] == -96.0
    yield 'keyboard window moved by SpringBoard itself: Apple\'s way'

    # ordinary pages without a keyboard
    w.kb, w.index, w.tr, n = False, 0, (1.0, 0.0, 0.0, 1.0, 0.0, 0.0), w.timers
    for _ in range(5):
        w.wish(0)
    assert w.done() == [('SHOW', 0)] * 5 and w.timers == n
    yield 'swiping between ordinary pages: as before, no timer'

    for i, row in enumerate(ROWS):
        for how in ('class', 'gone', 'types') + (('inherited',) if i < 2 else ()):
            w = World(i, how)
            assert not w.replaced and w.said.startswith(b'leo-search: off') and w.timer is None, (row, how)
    yield 'any of the %d methods missing, with other types or inherited: nothing is replaced' % len(ROWS)


if __name__ == '__main__':
    for line in scenes():
        print('ok  ' + line)
    print('ALL OK')
