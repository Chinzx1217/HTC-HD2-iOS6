"""Method tables of the phone's own SpringBoard file and of UIKit in its shared cache; both read in place out of ROOTFS.HFS."""
import hashlib
import struct

import dyldcache
import hfs

SPRINGBOARD = '/System/Library/CoreServices/SpringBoard.app/SpringBoard'


def u32(d, o):
    return struct.unpack_from('<I', d, o)[0]


def cdhash(data):
    """SHA-1 of the CodeDirectory, computed from the file itself"""
    at, found = 28, None
    for _ in range(u32(data, 16)):
        cmd, size, off = struct.unpack_from('<III', data, at)
        if cmd == 0x1d:
            found = off
        at += size
    assert found, 'not signed'
    magic, _, count = struct.unpack_from('>III', data, found)
    assert magic == 0xfade0cc0
    for i in range(count):
        kind, off = struct.unpack_from('>II', data, found + 12 + 8 * i)
        if kind == 0:
            magic, size = struct.unpack_from('>II', data, found + off)
            assert magic == 0xfade0c02
            return hashlib.sha1(data[found + off:found + off + size]).digest()
    raise AssertionError('no CodeDirectory')


def springboard(d):
    """{(kind, class, selector): types}, methods that the class itself has"""
    segs, lists, o = [], {}, 28
    for _ in range(u32(d, 16)):
        cmd, size = struct.unpack_from('<2I', d, o)
        if cmd == 1:
            segs.append(struct.unpack_from('<3I', d, o + 24))
            for k in range(u32(d, o + 48)):
                q = o + 56 + 68 * k
                lists[d[q:q + 16].rstrip(b'\0')] = struct.unpack_from('<2I', d, q + 32)
        o += size

    def f(va):
        return next(va - v + fo for v, vs, fo in segs if v <= va < v + vs)

    def text(va):
        a = f(va)
        return d[a:d.index(b'\0', a)].decode('latin1')

    out = {}
    at, size = lists[b'__objc_classlist']
    for i in range(0, size, 4):
        cls = u32(d, f(at + i))
        name = text(u32(d, f((u32(d, f(cls) + 16) & ~3) + 16)))
        for kind, k in (('-', cls), ('+', u32(d, f(cls)))):
            ml = u32(d, f((u32(d, f(k) + 16) & ~3) + 20))
            if ml:
                step, n = u32(d, f(ml)) & ~3, u32(d, f(ml) + 4)
                for j in range(n):
                    sel, types, _imp = struct.unpack_from('<3I', d, f(ml + 8 + j * step))
                    out[kind, name, text(sel)] = text(types)
    return out


def check(image, rows):
    own = springboard(hfs.Volume(str(image)).read_file(SPRINGBOARD))
    cache = dyldcache.Cache(str(image))
    classes = cache.classes(cache.find('/UIKit')[1])

    def uikit(kind, cls, sel):
        while cls:
            info = cache.class_info(classes[cls])
            for n, t, _imp in info['class_methods' if kind == '+' else 'instance_methods']:
                if n == sel:
                    return t
            cls = info['superclass'] if info['superclass'] in classes else None
        return None

    for kind, cls, sel, types in rows:
        have = own.get((kind, cls, sel)) if cls.startswith('SB') else uikit(kind, cls, sel)
        assert have == types, '%s[%s %s]: phone has %s, source says %s' % (kind, cls, sel, have, types)
    print('%d methods: names, classes and types are those of the phone' % len(rows))
