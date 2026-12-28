"""The two thumbnail tables of iOS 6 on a phone without a Retina screen, Media/PhotoData/Thumbnails/120x120.ithmb and 79x79.ithmb.

One entry for every picture, all of the same size: rows of 16-bit points (x 5 5 5, every row filled up to 16 bytes), then 28 bytes: the
picture's UUID, width and height of the part with the picture, 0. 120x120 holds the whole picture in the middle; 79x79 is what the page
"Albums" shows: the middle of the picture, 75 x 75 at the top left, with a thin line around it on white."""
import plistlib
import struct

FOLDER = '/private/var/mobile/Media/PhotoData/Thumbnails'
CONFIG = FOLDER + '/thumbnailConfiguration'
KNOWN = {'PLThumbnailManagerThumbnailFormatKey': 1095, 'PLThumbnailManagerVersionKey': 12}


def points(im, side):
    raw, out = im.tobytes(), bytearray()
    row = (side * 2 + 15) & ~15
    for y in range(side):
        line = raw[y * side * 3:(y + 1) * side * 3]
        out += b''.join(struct.pack('<H', 0x8000 | line[i] >> 3 << 10 | line[i + 1] >> 3 << 5 | line[i + 2] >> 3) for i in range(0, len(line), 3)).ljust(row, b'\0')
    return bytes(out)


def whole(small, uid):
    from PIL import Image
    w, h = small.size
    k = 120 / max(w, h)
    w, h = max(round(w * k), 1), max(round(h * k), 1)
    out = Image.new('RGB', (120, 120))
    out.paste(small.resize((w, h), Image.LANCZOS), ((120 - w) // 2, (120 - h + 1) // 2))
    return points(out, 120) + uid + struct.pack('<IIi', w, h, 0)


def index(small, uid):
    from PIL import Image, ImageOps
    out = Image.new('RGB', (79, 79), 'white')
    im = ImageOps.fit(small, (75, 75), Image.LANCZOS)
    px = im.load()
    for i in range(75):                         # black, 15 percent
        for at in {(i, 0), (i, 74), (0, i), (74, i)}:
            px[at] = tuple(v * 85 // 100 for v in px[at])
    out.paste(im, (0, 0))
    return points(out, 79) + uid + struct.pack('<IIi', 75, 75, 0)


TABLES = ((FOLDER + '/120x120.ithmb', whole), (FOLDER + '/79x79.ithmb', index))


def put(c, old, first, pictures):
    """pictures = [(Picture, UUID)] get the places first, first + 1 ... Without tables of the known kind iOS makes new ones by itself for all pictures"""
    try:
        config = plistlib.loads(old(CONFIG) or b'')
    except (plistlib.InvalidFileException, ValueError):
        return
    tables = [old(path) for path, _make in TABLES]
    if any(config.get(k) != v for k, v in KNOWN.items()) or None in tables:
        return
    for (path, make), have in zip(TABLES, tables):
        new = [make(p.small, uid) for p, uid in pictures]
        n = len(new[0])
        have = have[:len(have) // n * n]
        have = have[:first * n].ljust(first * n, b'\0') + b''.join(new) + have[(first + len(new)) * n:]
        c.put(path, have, 501, 501)
