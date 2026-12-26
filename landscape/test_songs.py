"""test_songs.py   songs for the emulator only -> out\\songs: ten albums with round-and-square covers, one track of each with words"""
import io, struct, sys
from pathlib import Path
from PIL import Image, ImageDraw
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
S = H.parent / 'music/out/test-songs'
O = H / 'out/songs'
O.mkdir(parents=True, exist_ok=True)
raw = b''.join((S / n).read_bytes()[-(1 << 20):] for n in ('test one.mp3', 'test two.mp3'))


def cover(n, size, kind, high=None):
    high = high or size
    im = Image.new('RGB', (size, high), tuple((40 + 61 * n * k) % 200 for k in (1, 2, 3)))
    d = ImageDraw.Draw(im)
    a = size // 10
    d.rectangle([a, a, size - a, size - a], outline='white', width=a // 5)
    d.ellipse([a, a, size - a, size - a], outline='yellow', width=a // 5)
    for k in range(n + 1):
        d.rectangle([a * 2 + k * a // 2, size // 2 - a, a * 2 + k * a // 2 + a // 4, size // 2 + a], fill='white')
    o = io.BytesIO()
    im.save(o, kind)
    return o.getvalue()


def text(s):
    return b'\x01' + s.encode('utf-16')


def song(name, title, artist, album, track, pic, sound, words=None):
    fr = [(b'TIT2', text(title)), (b'TPE1', text(artist)), (b'TALB', text(album)), (b'TRCK', b'\0' + track)]
    if words:
        fr.append((b'USLT', b'\x01eng' + '\0'.encode('utf-16') + words.encode('utf-16')))
    if pic:
        fr.append((b'APIC', b'\0image/' + (b'png' if pic[:1] == b'\x89' else b'jpeg') + b'\0\x03\0' + pic))
    body = b''.join(a + struct.pack('>IH', len(b), 0) + b for a, b in fr)
    n = len(body)
    (O / name).write_bytes(b'ID3\3\0\0' + bytes(n >> k & 127 for k in (21, 14, 7, 0)) + body + sound)


for n in range(10):
    pic = cover(n, 1400, 'JPEG') if n == 2 else cover(n, 500, 'PNG', 350) if n == 3 else None if n == 7 else cover(n, 500, 'JPEG')
    for t in range(3 if n == 2 else 1):
        at = (n * 180000 + t * 90000) % 1500000
        song('a%d-%d.mp3' % (n, t), 'Song %d of %d' % (t + 1, n), 'Artist %d' % n, 'Album %d' % n, b'%d/3' % (t + 1), pic, raw[at:at + 480000],
             'Plain words\nin the tag\nof this song' if n == 1 else None)
(O / 'a2-0.lrc').write_text(''.join('[00:%02d.00]Line %d of the song\n' % (3 * i, i + 1) for i in range(20)), encoding='utf-8')
print(sum(p.stat().st_size for p in O.iterdir()))
