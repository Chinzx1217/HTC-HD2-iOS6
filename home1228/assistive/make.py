r"""make.py [PREVIEW.png]   the pictures of AssistiveTouch in the right shape on 480x800: home1228\assistive\out, Apple's own ones: apple (both private, never to github)
The 320x480 points are shown 1.5 x 1.667 times as large, so each picture is made 10 % lower inside its own canvas. Its size stays: place, touch and
layout of the daemon are not touched, no program is changed. Read from the untouched image in RUN55. The panel itself (MenuSquareSmall/Large)
stays, its buttons are placed by the daemon. Text cannot be changed this way."""
import ctypes
import hashlib
import io
import json
import os
import struct
import sys
import zlib

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
ME = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(ME))
sys.path[:0] = [W + r'\music', W + r'\hd2-settings\next\tools']
import numpy as np  # noqa: E402
from hfs_add import Changes, rp  # noqa: E402
from PIL import Image  # noqa: E402

APP = '/System/Library/CoreServices/AssistiveTouch.app'
KEEP = ('MenuSquareSmall', 'MenuSquareLarge', 'block.png', 'emptyblock.png')
LOW = 0.9


def apple(b):
    """a picture as Xcode packs it (CgBI: no zlib header, blue first, colour multiplied by alpha) -> float array h, w, 4: premultiplied RGBA"""
    at, data, cgbi, head = 8, b'', False, None
    while at < len(b):
        n, kind = struct.unpack_from('>I4s', b, at)
        body = b[at + 8:at + 8 + n]
        cgbi |= kind == b'CgBI'
        head = struct.unpack('>IIBBBBB', body) if kind == b'IHDR' else head
        data += body if kind == b'IDAT' else b''
        at += 12 + n
    if not cgbi:
        a = np.asarray(Image.open(io.BytesIO(b)).convert('RGBA')).astype(float)
        a[..., :3] *= a[..., 3:] / 255
        return a
    w, h, depth, colour, _c, _f, lace = head
    assert (depth, colour, lace) == (8, 6, 0), head
    raw = zlib.decompress(data, -15)
    row, out, p = 4 * w, [], bytearray(4 * w)
    assert len(raw) == h * (row + 1)
    for y in range(h):
        kind, line = raw[y * (row + 1)], bytearray(raw[y * (row + 1) + 1:(y + 1) * (row + 1)])
        for x in range(row):
            a, u, c = line[x - 4] if x > 3 else 0, p[x], p[x - 4] if x > 3 else 0
            if kind == 1:
                line[x] = line[x] + a & 255
            elif kind == 2:
                line[x] = line[x] + u & 255
            elif kind == 3:
                line[x] = line[x] + (a + u >> 1) & 255
            elif kind == 4:
                q = a + u - c
                da, du, dc = abs(q - a), abs(q - u), abs(q - c)
                line[x] = line[x] + (a if da <= du and da <= dc else u if du <= dc else c) & 255
        out.append(bytes(line))
        p = line
    return np.frombuffer(b''.join(out), np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]].astype(float)


def lower(a):
    h, w = a.shape[:2]
    pad = h
    big = np.zeros((3 * h, w, 4))
    big[pad:pad + h] = a
    span = h / LOW
    box = (0, pad + h / 2 - span / 2, w, pad + h / 2 + span / 2)
    r = np.stack([np.asarray(Image.fromarray(big[..., i].astype(np.float32), 'F').resize((w, h), Image.BICUBIC, box=box)) for i in range(4)], -1)
    alpha = np.clip(r[..., 3:], 0, 255)
    return np.concatenate([np.clip(r[..., :3], 0, alpha), alpha], -1)


def png(a):
    alpha = a[..., 3:]
    rgb = np.where(alpha > 0, a[..., :3] * 255 / np.maximum(alpha, 1e-6), 0)
    f = io.BytesIO()
    Image.fromarray(np.rint(np.clip(np.concatenate([rgb, alpha], -1), 0, 255)).astype(np.uint8), 'RGBA').save(f, 'PNG', optimize=True)
    return f.getvalue()


def main():
    os.makedirs(ME + r'\out', exist_ok=True)
    os.makedirs(ME + r'\apple', exist_ok=True)
    f, _ = rp.open_target(os.path.dirname(W) + r'\RUN55\BOOT\ios6\ROOTFS.HFS', None, False)
    v = Changes(f).v
    table, show = {}, {}
    for r in v.listdir(APP):
        n = r['name']
        if r['type'] != 2 or not n.endswith('.png') or n.startswith(KEEP):
            continue
        old = v.read_file(APP + '/' + n)
        a = apple(old)
        new = png(lower(a))
        assert Image.open(io.BytesIO(new)).size == (a.shape[1], a.shape[0])
        with open(ME + '\\out\\' + n, 'wb') as g:
            g.write(new)
        with open(ME + '\\apple\\' + n, 'wb') as g:
            g.write(old)
        table[n] = [hashlib.sha256(old).hexdigest(), hashlib.sha256(new).hexdigest()]
        show[n] = a, lower(a)
    f.close()
    with open(ME + r'\out\table.json', 'w', encoding='ascii', newline='\n') as g:
        json.dump(table, g, indent=0, sort_keys=True)
    print('%d pictures, %d KB' % (len(table), sum(os.path.getsize(ME + '\\out\\' + n) for n in table) >> 10))
    if sys.argv[1:]:
        names = ['MenuSquareNubbit~iphone.png', 'NubbitCenter~iphone.png', 'MenuSquare9Part~iphone.png', 'IconHome~iphone.png', 'IconFavorites~iphone.png', 'IconGestures~iphone.png', 'cursor_blue~iphone.png']
        sheet = Image.new('RGB', (len(names) * 170, 400), (70, 110, 150))
        for i, n in enumerate(names):
            for k in (0, 1):
                p = Image.open(io.BytesIO(png(show[n][k])))
                p = p.resize((round(p.width * 1.5), round(p.height * 800 / 480)), Image.BICUBIC)
                sheet.paste(p, (i * 170 + 20, 20 + 190 * k), p)
        sheet.save(sys.argv[1])
        for n in names[:2]:
            for k in (0, 1):
                m = show[n][k][..., 3] > 100
                ys, xs = np.where(m)
                print(n, 'before after'.split()[k], 'on the screen %.0f wide, %.0f high' % ((np.ptp(xs) + 1) * 1.5, (np.ptp(ys) + 1) / .6))


main()
