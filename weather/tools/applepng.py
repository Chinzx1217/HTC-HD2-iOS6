"""applepng.py   Apple's own PNG kind (chunk CgBI: raw deflate, BGRA, colours multiplied by alpha) <-> PIL pictures"""
import struct
import zlib

from PIL import Image


def chunks(d):
    p = 8
    while p < len(d):
        n, kind = struct.unpack_from('>I4s', d, p)
        yield kind, d[p + 8:p + 8 + n]
        p += 12 + n


def load(d):
    c = list(chunks(d))
    w, h, depth, kind, _z, _f, lace = struct.unpack('>IIBBBBB', dict(c)[b'IHDR'])
    if c[0][0] != b'CgBI':
        import io
        return Image.open(io.BytesIO(d)).convert('RGBA')
    assert (depth, kind, lace) == (8, 6, 0)
    raw = zlib.decompress(b''.join(x for k, x in c if k == b'IDAT'), -15)
    out, prev, n = bytearray(), bytearray(4 * w), 4 * w
    for y in range(h):
        f, line = raw[y * (n + 1)], bytearray(raw[y * (n + 1) + 1:(y + 1) * (n + 1)])
        for i in range(n):
            a, b, cc = line[i - 4] if i > 3 else 0, prev[i], prev[i - 4] if i > 3 else 0
            if f == 1:
                line[i] = line[i] + a & 255
            elif f == 2:
                line[i] = line[i] + b & 255
            elif f == 3:
                line[i] = line[i] + (a + b) // 2 & 255
            elif f == 4:
                q = a + b - cc
                line[i] = line[i] + min((abs(q - a), 0, a), (abs(q - b), 1, b), (abs(q - cc), 2, cc))[2] & 255
        out += line
        prev = line
    for i in range(0, len(out), 4):
        b, g, r, a = out[i:i + 4]
        out[i:i + 3] = bytes(min(255, (x * 255 + a // 2) // a) if a else 0 for x in (r, g, b))
    return Image.frombytes('RGBA', (w, h), bytes(out))


def save(im):
    im = im.convert('RGBA')
    w, h = im.size
    px, raw = im.tobytes(), bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            r, g, b, a = px[4 * (y * w + x):4 * (y * w + x) + 4]
            raw += bytes(((b * a + 127) // 255, (g * a + 127) // 255, (r * a + 127) // 255, a))
    z = zlib.compressobj(9, zlib.DEFLATED, -15)
    body = z.compress(bytes(raw)) + z.flush()

    def chunk(k, x):
        return struct.pack('>I', len(x)) + k + x + struct.pack('>I', zlib.crc32(k + x))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'CgBI', b'\x50\x00\x20\x02') + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', body) + chunk(b'IEND', b''))
