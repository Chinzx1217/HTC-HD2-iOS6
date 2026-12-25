"""PC test of lines (modes 1, 2, 3) against Apple's own code. A wave is given to two functions of iOS 6.1.6's QuartzCore, which run here in a processor
emulator (unicorn) straight out of the shared cache:
  Shape::FlattenedMask::emit_line   what Apple's software renderer does with a hairline: it sets bytes in a mask
  Shape::FlattenedLines::emit_line  what it hands to OpenGL for the same line: 16 bytes a vertex, two vertices a line
The second goes through our engine, and the picture is compared with the first. The cache is only read; no Apple code is kept in this file.
  gcc -std=gnu11 -O2 -Wall -Wextra -shared -static -o out/line.dll test/line_host.c W -lpthread -lm
  W = engine/hgl_core.c hgl_shader.c hgl_soft.c hgl_fast.c hgl_align.c hgl_guard.c hgl_watch.c hgl_cost.c kernel/hd2gl_check.c
What must hold: width 1 gives one pixel for each step along the line, never more than one pixel beside Apple's. (OpenGL looks at the middle of each pixel,
Apple's software counts on from the line's end, so a step up or down may come one pixel earlier or later.)"""
import ctypes as ct
import math
import os
import random
import struct
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = HERE
while not os.path.exists(W + r'\tools\cachesym.py'):
    W = os.path.dirname(W)
sys.path.insert(0, W + r'\tools')
import cachesym as cs  # noqa: E402
import unicorn as uc  # noqa: E402
from unicorn import arm_const as r  # noqa: E402

dll = ct.CDLL(HERE + r'\out\line.dll')
WI, HE = 320, 200
bad = checks = 0


def ok(x, *what):
    global bad, checks
    checks += 1
    if not x:
        bad += 1
        if bad < 30:
            print('FAILED', *what)


class Apple:
    def __init__(self):
        self.va = [v for v, n in cs.images if n.endswith('/QuartzCore')][0]
        self.name = {n: v & ~1 for v, n in cs.symbols(self.va)}
        u = self.u = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB)
        u.ctl_set_cpu_model(r.UC_CPU_ARM_CORTEX_A8)
        size = cs.info(self.va)[1][1]
        u.mem_map(self.va, (size + 0xfff) & ~0xfff)
        for o in range(0, size, 65536):
            u.mem_write(self.va + o, cs.fork.read(cs.at(self.va + o), min(65536, size - o)))
        u.mem_map(0x10000000, 0x200000)
        u.reg_write(r.UC_ARM_REG_C1_C0_2, u.reg_read(r.UC_ARM_REG_C1_C0_2) | 0xf << 20)
        u.reg_write(r.UC_ARM_REG_FPEXC, 0x40000000)
        self.this, self.lines, self.vertices, self.mask, self.stack = 0x10000000, 0x10000100, 0x10010000, 0x10080000, 0x101ff000

    def emit(self, which, x0, y0, x1, y1):
        f = [struct.unpack('<I', struct.pack('<f', v))[0] for v in (x0, y0, 1, x1, y1, 1)]
        self.u.mem_write(self.stack, struct.pack('<3I', *f[3:]))
        for reg, v in ((r.UC_ARM_REG_R0, self.this), (r.UC_ARM_REG_R1, f[0]), (r.UC_ARM_REG_R2, f[1]), (r.UC_ARM_REG_R3, f[2]), (r.UC_ARM_REG_SP, self.stack),
                       (r.UC_ARM_REG_LR, 0x10000201)):
            self.u.reg_write(reg, v)
        self.u.emu_start(self.name[which] | 1, 0x10000200, count=100000)
        assert self.u.reg_read(r.UC_ARM_REG_PC) & ~1 == 0x10000200

    def draw(self, segments, color=0xffffffff):
        """-> the mask of the software renderer, the vertices for OpenGL"""
        box = struct.pack('<4f', 0, 0, WI - .001, HE - .001)
        self.u.mem_write(self.mask, bytes(WI * HE))
        self.u.mem_write(self.this, bytes(4) + box + struct.pack('<2I', self.mask, WI))
        for s in segments:
            self.emit('__ZNK2CA3OGL5Shape13FlattenedMask9emit_lineEffffff', *s)
        mask = bytes(self.u.mem_read(self.mask, WI * HE))
        self.u.mem_write(self.this, bytes(4) + box + struct.pack('<I', self.lines))
        self.u.mem_write(self.lines, struct.pack('<5I', 0, color, self.vertices, 0, 20000))
        for s in segments:
            self.emit('__ZNK2CA3OGL5Shape14FlattenedLines9emit_lineEffffff', *s)
        n = struct.unpack('<I', self.u.mem_read(self.lines + 12, 4))[0]
        return mask, bytes(self.u.mem_read(self.vertices, 16 * n)), n


def ortho(flip=1.0):
    return (ct.c_float * 16)(2 / WI, 0, 0, 0, 0, 2 / HE * flip, 0, 0, 0, 0, 1, 0, -1, -flip, 0, 1)


def ours(mode, v, n, width=1.0, fragment='color0 * color1.a', texture=None, back=None, index=None, matrix=None):
    p = ct.create_string_buffer(back or bytes(WI * HE * 4), WI * HE * 4)
    x = dll.lines(mode, v, n, (ct.c_uint16 * len(index))(*index) if index else None, ct.c_float(width), matrix or ortho(), p, WI, HE, fragment.encode(), texture)
    ok(x == 0, 'refused', x, ct.c_char_p(ct.addressof(ct.c_char.in_dll(dll, 'last'))).value)
    return p.raw


def pixels(p):
    return {(i % WI, i // WI): p[4 * i:4 * i + 4] for i in range(WI * HE) if p[4 * i:4 * i + 4] != b'\0\0\0\0'}


def vertices(points, color=b'\xff\xff\xff\xff', cover=b'\xff\xff\xff\xff'):
    return b''.join(struct.pack('<2f', x, y) + color + cover for x, y in points)


def compare(what, segments, a):
    mask, v, n = a.draw(segments)
    theirs = {(i % WI, i // WI) for i, m in enumerate(mask) if m}
    mine = set(pixels(ours(1, v, n)))
    ends = [(p[k], p[k + 1]) for p in segments for k in (0, 2)]
    far = [q for q in mine if not any((q[0] + dx, q[1] + dy) in theirs for dx in (-1, 0, 1) for dy in (-1, 0, 1) if not (dx and dy) or
                                      any(math.hypot(q[0] + .5 - x, q[1] + .5 - y) < 2 for x, y in ends))]       # a line's last pixel may be one Apple's has not
    lost = [q for q in theirs if not any((q[0] + dx, q[1] + dy) in mine for dx in (-1, 0, 1) for dy in (-1, 0, 1) if not (dx and dy))]
    ok(not far, what, 'pixels away from Apple\'s', far[:5])
    ok(len(lost) <= len(segments) // 40 + 1, what, 'pixels of Apple\'s without one of ours beside', len(lost), lost[:5])
    return n, len(theirs), len(mine), len(mine & theirs), mine


a = Apple()
random.seed(3)
# the wave of Voice Control: 25 lines of one curve, handed over as 50 vertices
total = [0, 0]
for k in range(60):
    rnd = random.random
    amp, turns, phase, mid, x0, step = 2 + 40 * rnd(), .5 + 3 * rnd(), 6.3 * rnd(), 100 + 10 * rnd(), 3 + 9 * rnd(), 11 + rnd()
    pts = [(x0 + step * i, mid + amp * math.sin(math.pi * i / 25) * math.sin(phase + 6.2832 * turns * i / 25)) for i in range(26)]
    if k % 3 == 2:
        pts = [(q[0] / 2 + 60, q[1]) for q in pts]          # steeper
    n, theirs, mine, same, seen = compare('wave %d' % k, list(zip(pts, pts[1:])) and [p + q for p, q in zip(pts, pts[1:])], a)
    ok(n == 50, 'vertices', n)
    if max(abs(q[1] - p[1]) - abs(q[0] - p[0]) for p, q in zip(pts, pts[1:])) < 0:         # flat enough: exactly one pixel in each column, no gap at a joint
        cols = [x for x, _ in seen]
        ok(len(cols) == len(set(cols)) and set(cols) == set(range(math.ceil(pts[0][0] - .5625), math.ceil(pts[-1][0] - .5625))), 'wave', k, 'columns')
    total[0] += theirs
    total[1] += same
    if not k:
        first = pts
print('waves of 50 vertices: %d pixels of Apple\'s software renderer, %d of them the very same with us, all others one beside' % tuple(total))
# single lines in all directions, some leaving the picture
for k in range(400):
    q = [random.uniform(-40, WI + 40), random.uniform(-40, HE + 40), random.uniform(-40, WI + 40), random.uniform(-40, HE + 40)]
    if abs(abs(q[2] - q[0]) - abs(q[3] - q[1])) > 2:       # Apple's software leaves out a line of exactly 45 degrees
        compare('line %s' % q, [tuple(q)], a)
# rows of a filled shape: from the middle of the first pixel to the middle of the one behind the last. Exactly those pixels, each once, with their coverage
for k in range(40):
    spans, v = {}, b''
    for y in range(5, 195):
        x0 = random.randrange(0, 150)
        x1, cover, back = x0 + random.randrange(1, 160), random.randrange(1, 256), random.random() < .5
        ends = ((x1 - .5, y + .5), (x0 - .5, y + .5)) if back else ((x0 + .5, y + .5), (x1 + .5, y + .5))
        v += vertices(ends, b'\x40\x80\xc0\xff', b'\xff\xff\xff' + bytes([cover]))
        spans.update({(x, y): cover for x in range(max(x0, 0), x1)})
    p = pixels(ours(1, v, 380, matrix=ortho(-1.0 if k & 1 else 1.0)))
    want = {(x, HE - 1 - y if k & 1 else y): c for (x, y), c in spans.items()}
    ok(set(p) == {q for q, c in want.items()}, 'rows', len(set(p) ^ set(want)))
    ok(all(max(abs(b - round(m * want[q] / 255)) for b, m in zip(p[q], (0xc0, 0x80, 0x40, 0xff))) <= 1 for q in p if q in want), 'coverage')
# strip and loop, with and without a list of numbers: the same as pairs
v = vertices(first)
pairs = vertices([q for p in zip(first, first[1:]) for q in p])
loop = pairs + vertices((first[-1], first[0]))
ok(ours(3, v, 26) == ours(1, pairs, 50), 'strip')
ok(ours(2, v, 26) == ours(1, loop, 52), 'loop')
ok(ours(3, v, 26, index=list(range(26))) == ours(1, pairs, 50), 'strip with numbers')
ok(ours(1, v, 50, index=[i for k in range(25) for i in (k, k + 1)]) == ours(1, pairs, 50), 'pairs with numbers')
ok(ours(1, pairs, 1) == bytes(WI * HE * 4) == ours(3, pairs, 1), 'one place is no line')
ok(ours(1, pairs, 49) == ours(1, pairs, 48), 'an odd one is left over')
ok(ours(1, vertices([(50, 50), (50, 50)]), 2) == bytes(WI * HE * 4), 'no length')
# width: across the main direction
for w in (1, 2, 3, 5, 8):
    p = pixels(ours(1, vertices([(20.5, 60.5), (90.5, 60.5), (120.5, 20.5), (120.5, 90.5)]), 4, width=w))
    ok(len(p) == 140 * w and len({y for x, y in p if x < 100}) == w and len({x for x, y in p if x > 100}) == w, 'width', w, len(p))
ok(ours(1, pairs, 50, width=.4) == ours(1, pairs, 50), 'thinner than 1')
# colours change along the line; a picture is laid on it; a program that only the CPU knows gives the same as the list
v = vertices([(10.5, 30.5)], b'\0\0\0\xff') + vertices([(265.5, 30.5)], b'\xff\xff\xff\xff')
p = pixels(ours(1, v, 2, fragment='color0'))
ok(set(p) == {(x, 30) for x in range(10, 265)} and all(abs(p[x, 30][0] - (x - 10)) <= 1 for x in range(10, 265)), 'colours')
pic = bytes(random.randrange(256) if i % 4 != 3 else 255 for i in range(WI * HE * 4))
p = pixels(ours(1, pairs, 50, fragment='color0 * s0', texture=pic))
ok(p and set(p) == set(pixels(ours(1, pairs, 50))), 'picture: places')
near = sum(p[x, y] == pic[4 * (y * WI + x):4 * (y * WI + x) + 4] for x, y in p)
ok(all(any(p[x, y] == pic[4 * (yy * WI + x):4 * (yy * WI + x) + 4] for yy in (y - 1, y, y + 1)) for x, y in p), 'picture')
q = pixels(ours(1, pairs, 50, fragment='mixLin(s1, s2, vec4(s0.a))', texture=pic))
ok(set(q) == set(p) and all(max(abs(c - d) for c, d in zip(q[z], p[z])) <= 3 for z in q), 'by the CPU')
# perspective: an end behind the eye, ends far away, no numbers. Nothing may break, and what is seen lies on the line
eye = (ct.c_float * 16)(*ortho())
eye[3] = -1 / 400                                           # w = 1 - x / 400
p = pixels(ours(1, vertices([(20, 90), (600, 90)]), 2, matrix=eye))
ok(len({x for x, y in p}) == len(p) > 20, 'behind the eye', len(p))
p = pixels(ours(1, vertices([(-1e6, 100.5), (1e6, 100.5)]), 2))
ok(set(p) == {(x, 100) for x in range(WI)}, 'far away', len(p))
for k in range(3000):
    odd = [0, 1e30, -1e30, 1e7, -1e7, 1e-30, float('nan'), float('inf'), 50.5]
    pts = [(random.choice(odd) if random.random() < .4 else random.uniform(-100, 400), random.choice(odd) if random.random() < .4 else random.uniform(-100, 300)) for _ in range(6)]
    ours(random.randrange(1, 4), vertices(pts), 6, width=random.choice((1, 3, 100, 1e20)), matrix=eye if k & 1 else None)
print('%d checks, %d failed' % (checks, bad))
sys.exit(bad != 0)
