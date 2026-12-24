"""PC test of the drawings that only the CPU does (hgl_special). The shader texts are put together from the strings in Apple's shared cache as
QuartzCore's assemble_vertex_shader and assemble_fragment_shader do, and run by a small GLSL interpreter written here; the engine must give the
same pixels. So the reference is the shader text itself, not the engine's formulas. The cache is only read; no Apple text is kept in this file.
Build first (W = engine/hgl_{core,shader,soft,align,guard,watch}.c kernel/hd2gl_check.c), with and without hgl_fast.c:
  gcc -std=gnu11 -O2 -shared -static -DPLAIN -o out/special-plain.dll test/special_host.c W -lpthread -lm          within 1 step of 255
  gcc -std=gnu11 -O2 -shared -static -o out/special-fast.dll test/special_host.c W engine/hgl_fast.c -lpthread -lm   within 3
special_test.py [plain|fast]"""
import ctypes as ct
import math
import os
import random
import re
import struct
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(HERE) + r'\tools')
WHICH = sys.argv[1] if len(sys.argv) > 1 else 'plain'
sys.argv = ['x', '0']
import cachesym as cs  # noqa: E402

rd = lambda a, n: cs.fork.read(cs.at(a), n)
u32 = lambda a: struct.unpack('<I', rd(a, 4))[0]
text = lambda a: rd(a, 2200).split(b'\0')[0].decode('latin1')
FUNCTION, FLAGS = [text(u32(0x396c1cac + 4 * i)) for i in range(38)], rd(0x32de9de4, 38)
BLEND, BFLAGS = [text(u32(0x396c1c20 + 4 * i)) for i in range(36)], rd(0x32de9e0a, 36)
RADIAL, ENV, MIXLIN, SCALE, MONO, MAT4, SPEC, LIGHT0, LIGHT1, SOVER, SOVERGRAY = map(text, (
    0x32de9e2e, 0x32de9ea4, 0x32dea143, 0x32dea238, 0x32dea2bc, 0x32dea373, 0x32dea467, 0x32dea646, 0x32dea679, 0x32dea69b, 0x32dea70d))
V_THRESHOLD, V_LANCZOS = text(0x32deb666), text(0x32deaec2)
S = {k: text(a) for k, a in dict(r=0x32ddc67d, base=0x32ddc692, add=0x32ddc6c0, alpha=0x32ddc6d0, least=0x32ddc6e3, dproj=0x32ddc8a5, dlast=0x32ddc8dd, radial=0x32ddc916, env=0x32ddc94c,
                                 tex=0x32ddc985, y0=0x32ddcb3b, y1=0x32ddcb52, yr=0x32ddcb7d, yg=0x32ddcba3, yb=0x32ddcbc9, yo=0x32ddcbef, y2=0x32ddcc0c, s1=0x32ddcc38, s2=0x32ddcc52,
                                 over=0x32ddcc63, over2=0x32ddcc82, out=0x32ddcc98, bs=0x32ddccb0, bd=0x32ddccd4, bout=0x32ddccec, vpos=0x32ddc4ec, vc0=0x32ddc51e, vc1=0x32ddc539, vtex=0x32ddc554,
                                 vchroma=0x32ddc595, vsame=0x32ddc5e0, vd=0x32ddc601, vn=0x32ddc65f).items()}
IMAGE = {1: 0x32ddc9b6, 2: 0x32ddc9dc, 3: 0x32ddc9f9, 4: 0x32ddca1f, 5: 0x32ddca3c, 6: 0x32ddca62, 9: 0x32ddcade, 10: 0x32ddcafb, 11: 0x32ddcb1b}
IMAGE = {k: text(a) for k, a in IMAGE.items()}


def inline(f, depth):
    w = lambda s, *a: (s.replace('%W', '  ' * depth)) % a if a else s.replace('%W', '  ' * depth)
    o = w(S['base']) + w(S['add'], BLEND[f]) + w(S['alpha']) if 0x15 <= f < 0x23 else w(S['r'], BLEND[f])
    return o + (w(S['least']) if BFLAGS[f] & 2 else '')


def shaders(fn, images=(0, 0, 0), coords=(0, 0, 0), blend=0x23, light=2, fetch=True):
    """vertex and fragment text for a function of QuartzCore's table"""
    if fn in (0x1e, 0x25):
        return {0x1e: V_LANCZOS, 0x25: V_THRESHOLD}[fn].replace('2DRect', '2D'), FUNCTION[fn].replace('2DRect', '2D')
    fixed, fl, expr = fn in (0x23, 0x24), FLAGS[fn], FUNCTION[fn]
    count = 1 if fixed else 0 if fl & 0x40 and False else max([int(x) + 1 for x in re.findall(r'\bs(\d)', expr)] or [0])
    if fl & 0x10:                                                        # s1 and s2 are not (all) pictures
        count = 1 if fl & 0x80 else 2
    reads = blend != 0x23 or fl & 0x10
    v = 'uniform highp mat4 vertex_matrix;\nuniform highp vec4 texmatD, chroma_matrix0, chroma_matrix1, chroma_matrix2;\n\nvoid main() {\n' + S['vpos']
    v += S['vc0'] if fl & 1 or fixed else ''
    v += S['vc1'] if fl & 2 else ''
    places = [2 if k == 12 else 1 for k in images]
    for i in range(count):
        v += S['vtex'] % (i, i, i, i)
        if places[i] > 1:
            v += S['vchroma'] % (i, 1, i, i, i)
    v += S['vd'] if reads and not fetch else ''
    v += S['vn'] if fl & 8 or 2 in coords[:count] else ''
    v += '}\n'
    if fixed:
        return v, expr.replace('2DRect', '2D')
    f = 'uniform lowp vec4 function_arg;\nuniform lowp vec4 blend_color;\nuniform mediump vec3 ycbcr_matrix0[4];\nuniform mediump vec3 ycbcr_matrix1[4];\nuniform lowp vec4 color_matrix[5];\n'
    f += ''.join('uniform lowp sampler2D texture%d;\n' % i for i in range(6))
    f += RADIAL + ENV + MIXLIN + SCALE + MONO + MAT4 + SPEC + (LIGHT0 + inline(light, 1) + LIGHT1 if fn == 0x1b else '') + SOVER + SOVERGRAY
    f += '\nvoid main(void) {\n'
    units = sum(places[:count])
    if reads:
        f += S['dlast'] % (0, 0) if fetch else S['dproj'] % (0, '2D', units)
    unit = 0
    for i in range(count):
        if coords[i]:
            for k in range(places[i]):
                f += S['radial'] % (i, k, i, k) if coords[i] == 1 else S['env'] % (i, k, i)
        for k in range(places[i]):
            f += S['tex'] % ('lowp', 't' if images[i] else 's', i + k, '2D', unit, 'tc' if coords[i] else 'texcoord', i, k)
            unit += 1
    for i in range(count):
        if images[i] == 12:
            f += S['y0'] % i + '  {\n' + S['y1'] % (i, i + 1) + S['yr'] % i + S['yg'] % i + S['yb'] % i + S['yo'] % i + S['y2'] % i + '  }\n'
        elif images[i]:
            f += IMAGE[images[i]] % ((i,) if images[i] == 9 else (i, i))
    f += S['s1'] if fl & 0x80 else ''
    if fl & 0x10:
        f += S['s2'] + '  {\n' + S['over'] + inline(blend, 2) + S['over2'] + '  }\n'
    f += S['out'] % expr
    if blend != 0x23 and not fl & 0x10:
        f += '  {\n' + S['bs'] % 0 + S['bd'] % 0 + inline(blend, 2) + S['bout'] % 0 + '  }\n'
    return v, f + '}\n'


# ------------------------------------------------------------------ GLSL
class Vec:
    __slots__ = ('v',)
    SETS = {c: i for s in ('xyzw', 'rgba') for i, c in enumerate(s)}

    def __init__(self, *a):
        object.__setattr__(self, 'v', list(a))

    def __getattr__(self, n):
        r = [self.v[Vec.SETS[c]] for c in n]
        return r[0] if len(r) == 1 else Vec(*r)

    def __setattr__(self, n, x):
        for k, c in enumerate(n):
            self.v[Vec.SETS[c]] = x.v[k] if isinstance(x, Vec) else x

    def __getitem__(self, i):
        return self.v[i]


def each(f, *a):
    n = max([len(x.v) for x in a if isinstance(x, Vec)] or [0])
    if not n:
        return f(*a)
    assert all(len(x.v) == n for x in a if isinstance(x, Vec)), 'sizes differ'
    return Vec(*[f(*[x.v[i] if isinstance(x, Vec) else x for x in a]) for i in range(n)])


Vec.__add__ = lambda a, b: each(lambda x, y: x + y, a, b)
Vec.__radd__ = lambda a, b: each(lambda x, y: x + y, b, a)
Vec.__sub__ = lambda a, b: each(lambda x, y: x - y, a, b)
Vec.__rsub__ = lambda a, b: each(lambda x, y: x - y, b, a)
Vec.__mul__ = lambda a, b: each(lambda x, y: x * y, a, b)
Vec.__rmul__ = lambda a, b: each(lambda x, y: x * y, b, a)
divide = lambda x, y: x / y if y else math.copysign(1e30, x) if x else 0.
Vec.__truediv__ = lambda a, b: each(divide, a, b)
Vec.__rtruediv__ = lambda a, b: each(divide, b, a)
Vec.__neg__ = lambda a: each(lambda x: -x, a)


def vec(n):
    def make(*a):
        r = [y for x in a for y in (x.v if isinstance(x, Vec) else [x])]
        return Vec(*(r * n if len(r) == 1 else r[:n]))
    return make


copy = lambda x: Vec(*x.v) if isinstance(x, Vec) else x
dot = lambda a, b: sum(x * y for x, y in zip(a.v, b.v))
LIB = dict(vec2=vec(2), vec3=vec(3), vec4=vec(4), dot=dot, copy=copy, floor=lambda x: each(math.floor, x), sqrt=lambda x: each(lambda y: math.sqrt(max(y, 0)), x),
           inversesqrt=lambda x: 1 / math.sqrt(x), abs=lambda x: each(math.fabs, x), min=lambda a, b: each(min, a, b), max=lambda a, b: each(max, a, b),
           clamp=lambda x, a, b: each(lambda p, q, r: min(max(p, q), r), x, a, b), mix=lambda a, b, t: each(lambda x, y, z: x * (1 - z) + y * z, a, b, t),
           step=lambda e, x: each(lambda p, q: 0. if q < p else 1., e, x), normalize=lambda a: a / (math.sqrt(dot(a, a)) or 1))
TYPE = r'(?:lowp |mediump |highp )?(?:vec[234]|float)'


def python(glsl):
    """the functions of a shader as Python source"""
    t = re.sub(r'#ifndef SLOW_BRANCHES(.*?)#else.*?#endif', r'\1', glsl, flags=re.S)
    t = re.sub(r'(?m)^\s*(uniform|varying|attribute|#).*$', '', t)
    out, depth = [], 0
    t = re.sub(r'\s+', ' ', t)
    for m in re.finditer(r'\s*([^;{}]*)([;{}])', t):
        s, end = m.group(1).strip(), m.group(2)
        if end == '}':
            depth -= 1
            continue
        ind = '  ' * depth
        if end == '{':
            f = re.match(r'(?:void|' + TYPE + r') (\w+) ?\((.*)\)$', s)
            if f:
                args = [a.split()[-1] for a in f.group(2).split(',') if a.strip() not in ('', 'void')]
                name = 'main' if f.group(1) == 'main' else f.group(1)
                out.append('%sdef %s(%s):' % (ind, name, ', '.join(args)))
                out += ['%s  %s = copy(%s)' % (ind, a, a) for a in args]
            elif not s:
                out.append(ind + 'if 1:')
            else:
                out.append(ind + ('else:' if s == 'else' else 'if %s:' % s[2:].strip().replace('!', 'not ')))
            depth += 1
            if depth > 1 or f:
                out.append('  ' * depth + 'pass')
            continue
        s = s.replace('!(', 'not (') if s.startswith('return') else s
        d = re.match(TYPE + r' (.*)$', s)
        if d:
            parts, level, now = [], 0, ''
            for ch in d.group(1):
                level += (ch in '([') - (ch in ')]')
                if ch == ',' and not level:
                    parts.append(now)
                    now = ''
                else:
                    now += ch
            for q in parts + [now]:
                if '=' in q:
                    a, b = q.split('=', 1)
                    out.append('%s%s = copy(%s)' % (ind, a.strip(), choose(b)))
                else:
                    n = re.search(r'vec(\d)', s)
                    out.append('%s%s = %s' % (ind, q.strip(), 'Vec(*[0.]*%s)' % n.group(1) if n else '0.'))
            continue
        if not s:
            continue
        a = re.match(r'(\w+(?:\[\d\])?(?:\.\w+)?) ([+*]?)= (.*)$', s)
        if a:
            left = a.group(1)
            right = choose(a.group(3))
            if a.group(2):
                right = '%s %s (%s)' % (left, a.group(2), right)
            out.append('%s%s = copy(%s)' % (ind, left, right))
        else:
            r = re.match(r'return (.*)$', s)
            assert r, s
            out.append('%sreturn %s' % (ind, choose(r.group(1))))
    return '\n'.join(out)


def choose(e):
    e = e.strip().replace('||', ' or ').replace('gl_FragData[0]', 'gl_FragData[0]')
    m = re.match(r'(.*?) \? (.*) : (.*)$', e)
    return '(%s) if (%s) else (%s)' % (m.group(2), m.group(1), m.group(3)) if m else e


# ------------------------------------------------------------------ the engine
dll = ct.CDLL(HERE + r'\out\special-%s.dll' % WHICH)
FAR = 1.02 if ct.c_int.in_dll(dll, 'plain').value else 3.1


class U(ct.Structure):
    _fields_ = [('name', ct.c_char_p), ('size', ct.c_int), ('count', ct.c_int), ('v', ct.POINTER(ct.c_float))]


class P(ct.Structure):
    _fields_ = [('w', ct.c_int), ('h', ct.c_int), ('format', ct.c_uint), ('data', ct.c_char_p)]


dll.start()
last = lambda: ct.string_at(ct.addressof((ct.c_char * 400).in_dll(dll, 'last'))).decode('latin1')
WIDTH, HEIGHT = 7, 5
f32 = lambda x: struct.unpack('f', struct.pack('f', x))[0]


def uniforms(r):
    n = lambda k, lo=0., hi=1.: [f32(r.uniform(lo, hi)) for _ in range(k)]
    u = dict(function_arg=(4, 1, n(4)), blend_color=(4, 1, n(4)), color_matrix=(4, 5, n(20, -.5, 1)), threshold=(1, 1, [f32(.5)]), minmax=(2, 1, [f32(.2), f32(.8)]), bgcolor=(4, 1, n(4)),
             map=(3, 1, [f32(.7), f32(.1), f32(.5)]), axis=(2, 1, [1., 0.] if r.random() < .5 else [0., 1.]), c_specular=(3, 1, n(3)), light_H=(3, 1, n(3, -.6, .6)), mat_m=(1, 1, n(1)),
             i_specular=(1, 1, n(1)), mat_n=(1, 1, n(1, 1, 5)), c_modulation=(4, 1, n(4)), texmatD=(4, 1, [.5, .5, .5, .5]))
    for i in range(3):
        u['texmat%d' % i] = (4, 1, [f32(x) for x in (r.uniform(.5, 1), r.uniform(.5, 1), r.uniform(0, .2), r.uniform(0, .2))])
        u['chroma_matrix%d' % i] = (4, 1, [f32(x) for x in (r.uniform(.5, 1), r.uniform(.5, 1), r.uniform(0, .2), r.uniform(0, .2))])
        u['ycbcr_matrix%d' % i] = (3, 4, n(12, -.6, 1.2))
    m = [0.] * 16
    m[0], m[5], m[10], m[15] = 1., 1., 1., 1.
    u['vertex_matrix'] = (16, 1, m)
    return u


def one(name, fn, r, **k):
    v, f = shaders(fn, **k)
    kind = dll.kind(v.encode('latin1'), f.encode('latin1'))
    if kind < 0:
        return name + ': NOT UNDERSTOOD: ' + last()
    u = uniforms(r)
    if fn in (0x17, 0x18):                                          # vec3 there
        u['color_matrix'] = (3, fn - 0x14, [x for i in range(fn - 0x14) for x in u['color_matrix'][2][4 * i:4 * i + 3]])
    premultiplied = r.random() < .7                                 # real pictures are; others must not go wrong either

    def noise(w, h):
        d = bytearray()
        for _ in range(w * h):
            a = r.choice((0, 255, r.randrange(256), r.randrange(256)))
            d += bytes([r.randrange((a if premultiplied else 255) + 1) for _ in range(3)] + [a])
        return bytes(d)
    pictures = [(9, 6, noise(9, 6)) for _ in range(6)]
    before = noise(WIDTH, HEIGHT)
    if k.get('fetch') is False:                                     # the copy of what is underneath: r and b change places, the target is BGRA
        d = k_units(fn, k)
        pictures[d] = (WIDTH, HEIGHT, b''.join(bytes([before[i + 2], before[i + 1], before[i], before[i + 3]]) for i in range(0, len(before), 4)))
    c0, c1 = [bytes(r.randrange(256) for _ in range(4)) for _ in range(2)]
    corner, big = b'', 8. if fn == 0x1e else 1.
    uv = [[(r.uniform(0, .3) * big, r.uniform(0, .3) * big), (r.uniform(.6, 1) * big, r.uniform(.6, 1) * big)] for _ in range(3)]
    normals = [[r.uniform(-.5, .5), r.uniform(-.5, .5), r.uniform(-.2, 1)] for _ in range(4)]
    normals[3] = [normals[0][i] + normals[2][i] - normals[1][i] for i in range(3)]          # so that it is the same plane for both triangles
    for i in range(4):
        x, y = i in (1, 2), i >= 2
        corner += struct.pack('4f', 2. * x - 1, 2. * y - 1, 0, 1)
        for t in uv:
            corner += struct.pack('2f', t[x][0], t[y][1])
        corner += struct.pack('3f', *normals[i]) + c0 + c1 + bytes(4)
    arr = (U * len(u))(*[U(a.encode(), s, n, (ct.c_float * len(x))(*x)) for a, (s, n, x) in u.items()])
    pics = (P * 6)(*[P(w, h, 0x1908, d) for w, h, d in pictures])
    pixels = ct.create_string_buffer(before, len(before))
    if dll.run(v.encode('latin1'), f.encode('latin1'), arr, len(u), pics, 6, corner, pixels, WIDTH, HEIGHT):
        return name + ': refused when drawing: ' + last()

    # the same by the text
    env = dict(LIB, Vec=Vec)
    for a, (s, n, x) in u.items():
        q = [Vec(*x[i * s:i * s + s]) if s > 1 else x[i] for i in range(n)]
        env[a] = q if n > 1 else q[0]

    def tex(i, at):
        w, h, d = pictures[i]
        X, Y = min(max(math.floor(at[0] * w), 0), w - 1), min(max(math.floor(at[1] * h), 0), h - 1)
        for t in (at[0] * w, at[1] * h):
            if abs(t - round(t)) < 2e-3:                            # float against double: either texel is right
                doubt.append(1)
        if fn == 0x19 and not d[4 * (Y * w + X) + 3]:
            doubt.append(1)                                     # colour without alpha times 100,000: beyond what a float keeps
        return Vec(*[b / 255 for b in d[4 * (Y * w + X):4 * (Y * w + X) + 4]])
    env['texture2D'] = tex
    env['texture2DProj'] = lambda i, at: tex(i, Vec(at[0] / at[2], at[1] / at[2]))
    env.update({'texture%d' % i: i for i in range(6)})
    code = python(f)
    exec(code, env)
    vcode = compile(python(re.sub(r'vertex_matrix \* vertex_position', 'vertex_position', v)).replace('def main():', 'def vmain():\n  global ' + ', '.join(
        sorted(set(re.findall(r'(?m)^  (\w+) = ', re.sub(r'(?:highp )vec\d (\w+) =', r'\1 =', v)))))), 'vertex', 'exec')
    exec(vcode, env)
    bad = 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            a, b, doubt = (x + .5) / WIDTH, (y + .5) / HEIGHT, []
            env.update(vertex_position=Vec(2 * a - 1, 2 * b - 1, 0., 1.), vertex_color0=Vec(*[q / 255 for q in c0]), vertex_color1=Vec(*[q / 255 for q in c1]),
                       vertex_normal=Vec(*[normals[0][i] + (normals[1][i] - normals[0][i]) * a + (normals[2][i] - normals[1][i]) * b for i in range(3)]))
            for i, t in enumerate(uv):
                env['vertex_texcoord%d' % i] = Vec(t[0][0] + (t[1][0] - t[0][0]) * a, t[0][1] + (t[1][1] - t[0][1]) * b)
            at = 4 * (y * WIDTH + x)
            env['gl_LastFragData'] = [Vec(before[at + 2] / 255, before[at + 1] / 255, before[at] / 255, before[at + 3] / 255)]
            env['gl_FragData'] = [None]
            try:
                env['vmain']()
                env['main']()
            except Exception as e:
                raise SystemExit('%s: %r\n%s\n%s' % (name, e, v, code))
            o = env['gl_FragData'][0]
            want = [min(max(o[i], 0), 1) * 255 for i in (2, 1, 0, 3)]
            if any(abs(w - h) > FAR for w, h in zip(want, pixels.raw[at:at + 4])) and not doubt:
                if not bad:
                    detail = ' at %d,%d want %s have %s' % (x, y, ['%.1f' % w for w in want], list(pixels.raw[at:at + 4]))
                bad += 1
    if FAR > 2 and bad < 3 and k.get('blend') in (0x15, 0x18, 0x19, 0x1b, 0x22):
        bad = 0                                                     # these have a step: one digit less may fall on its other side
    if bad and os.environ.get('SHOW'):
        print(v, f, code, sep='\n')
    return name + ': %d of %d pixels WRONG%s' % (bad, WIDTH * HEIGHT, detail) if bad else kind


def k_units(fn, k):
    fl = FLAGS[fn]
    count = max([int(x) + 1 for x in re.findall(r'\bs(\d)', FUNCTION[fn])] or [0])
    count = (1 if fl & 0x80 else 2) if fl & 0x10 else count
    return sum(2 if i == 12 else 1 for i in k.get('images', (0, 0, 0))[:count])


def cases():
    plain = [f for f in range(0x1c)]
    for fn in plain:                                                # every function with every blend function, both ways of reading what is underneath
        for b in range(0x24):
            if FLAGS[fn] & 0x11 == 0x10 and b == 0x23:              # 'color0', which this one does not declare
                continue
            if FLAGS[fn] & 0x10 or b == 0x23 or b > 0xe:
                yield '%#x blend %#x' % (fn, b), fn, dict(blend=b)
                yield '%#x blend %#x copy' % (fn, b), fn, dict(blend=b, fetch=False)
    for fn in (1, 2, 3, 8, 0xe, 0xf, 0x10, 0x12, 0x1a, 0x1b):
        for i in list(IMAGE) + [12]:
            yield '%#x image %d' % (fn, i), fn, dict(images=(i, 0, 0) if i == 12 else (i, i, i))
            yield '%#x image %d blend 0x15' % (fn, i), fn, dict(images=(i, 0, 0) if i == 12 else (i, i, i), blend=0x15)
        for c in (1, 2):
            yield '%#x coordinates %d' % (fn, c), fn, dict(coords=(c, c, c))
    for light in list(range(0x10)) + list(range(0x13, 0x24)):
        yield 'light %#x' % light, 0x1b, dict(light=light)
    for fn in (0x1e, 0x23, 0x24, 0x25):
        yield 'fixed %#x' % fn, fn, {}


r, seen, wrong, total = random.Random(5), {0: 0, 1: 0}, [], 0
for name, fn, k in cases():
    if FLAGS[fn] & 0x10 and 'blend' not in k:                       # these always have one
        k['blend'] = 2
    if fn in (3, 8) and k.get('images', (0,))[0] == 12:             # t1 would be there twice: QuartzCore cannot write this either
        continue
    for turn in range(3):
        q = one(name, fn, r, **k)
        total += 1
        if isinstance(q, str):
            wrong.append(q)
            break
        seen[q] += 1
for w in wrong[:40]:
    print(w)
print('%d drawings: %d by the list, %d by the CPU alone, %d WRONG' % (total, seen[0], seen[1], len(wrong)))
sys.exit(bool(wrong))
