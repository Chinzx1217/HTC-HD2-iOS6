"""pics.py FOLDER: Apple's pictures for mock.py from the system image, decoded: private, only into a scratch folder, delete them after use"""
import struct
import sys
import zlib
from pathlib import Path
from PIL import Image
sys.path.append(str(Path(__file__).resolve().parents[3] / 'wifi-panel/tools'))
import hfs


def png(path):
    b = open(path, 'rb').read()
    if b[12:16] != b'CgBI':
        return Image.open(path).convert('RGBA')
    p, idat, w, h = 8, b'', 0, 0
    while p < len(b):
        n, t = struct.unpack_from('>I4s', b, p)
        d = b[p + 8:p + 8 + n]
        if t == b'IHDR':
            w, h, _depth, colour, _c, _f, inter = struct.unpack('>IIBBBBB', d)
            assert inter == 0
        elif t == b'IDAT':
            idat += d
        p += 12 + n
    raw, n = zlib.decompress(idat, -15), {6: 4, 2: 3}[colour]
    out, prev, at = bytearray(), bytearray(w * n), 0
    for _y in range(h):
        f, line = raw[at], bytearray(raw[at + 1:at + 1 + w * n])
        at += 1 + w * n
        for i in range(w * n):
            a, up, c = line[i - n] if i >= n else 0, prev[i], prev[i - n] if i >= n else 0
            if f == 1:
                line[i] = line[i] + a & 255
            elif f == 2:
                line[i] = line[i] + up & 255
            elif f == 3:
                line[i] = line[i] + (a + up >> 1) & 255
            elif f == 4:
                q = a + up - c
                pa, pb, pc = abs(q - a), abs(q - up), abs(q - c)
                line[i] = line[i] + (a if pa <= pb and pa <= pc else up if pb <= pc else c) & 255
        prev = line
        out += line
    i = Image.frombytes('RGBA' if n == 4 else 'RGB', (w, h), bytes(out), 'raw', 'BGRA' if n == 4 else 'BGR').convert('RGBA')
    if n == 4:
        px = i.load()
        for y in range(h):
            for x in range(w):
                r, g, bl, a = px[x, y]
                if a:
                    px[x, y] = tuple(min(255, c * 255 // a) for c in (r, g, bl)) + (a,)
    return i


v = hfs.Volume(str(Path(__file__).resolve().parents[3] / 'release-pack/ref/ROOTFS.HFS')); out = Path(sys.argv[1])
SB = '/System/Library/CoreServices/SpringBoard.app/'
for name, path in (('_FolderSwitcherBG', SB + 'FolderSwitcherBG~iphone.png'), ('_SwitcherShadowTop', SB + 'SwitcherShadowTop.png'), ('_FolderShadowBottom', SB + 'FolderShadowBottom~iphone.png'),
                   ('icon-0', '/Applications/Compass.app/Icon.png'), ('icon-1', '/Applications/Preferences.app/icon~iphone.png'), ('icon-2', '/Applications/Music~iphone.app/icon.png'), ('icon-3', '/Applications/Radio.app/Icon.png')):
    try:
        raw = out / 'raw.png'; raw.write_bytes(v.read_file(path)); png(str(raw)).save(out / (name + '.png')); raw.unlink()
    except Exception as x:
        print(name, 'not made:', x)
