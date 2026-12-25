"""make_clip.py   two short films of our own drawing -> kernel/IOS6LeoVdecClip.inc, with the checksums of the correct pictures.
Encoder: x264, decoder for the sums: FFmpeg (H.264 decoding is exact, every right decoder gives the same bytes)."""
import sys, os, zlib, fractions
import numpy as np
import av
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def draw(w, h, n):
    y, x = np.mgrid[0:h, 0:w]
    r = (x * 200 // w).astype(np.int32)
    g = (y * 200 // h).astype(np.int32)
    b = np.full((h, w), 60, np.int32)
    cx, cy = 40 + n * 9 % (w - 80), h // 2 + int(h * 0.25 * np.sin(n / 3))
    ball = (x - cx) ** 2 + (y - cy) ** 2 < (h // 8) ** 2
    r[ball], g[ball], b[ball] = 250, 230, 30
    s = h // 6
    ox = (n * 5) % (w - s)
    r[h - s:h - 4, ox:ox + s], g[h - s:h - 4, ox:ox + s], b[h - s:h - 4, ox:ox + s] = 20, 90, 240
    for i in range(8):                                  # a row that counts the pictures
        v = 255 if n >> i & 1 else 0
        r[8:24, 8 + i * 20:24 + i * 20] = g[8:24, 8 + i * 20:24 + i * 20] = b[8:24, 8 + i * 20:24 + i * 20] = v
    return np.stack([r, g, b], -1).astype(np.uint8)


def units(b):
    out, i, start = [], 0, None
    while True:
        j = b.find(b'\0\0\1', i)
        if start is not None:
            out.append(b[start:(j if j >= 0 else len(b))].rstrip(b'\0') if j >= 0 else b[start:])
        if j < 0:
            return out
        start = i = j + 3


def film(w, h, count, opts, profile):
    import io
    raw = io.BytesIO()
    c = av.open(raw, 'w', format='h264')
    s = c.add_stream('libx264', rate=30)
    s.width, s.height, s.pix_fmt = w, h, 'yuv420p'
    s.codec_context.profile = profile
    s.options = opts
    s.codec_context.time_base = fractions.Fraction(1, 30)
    packets = []
    for i in list(range(count)) + [None]:
        f = None
        if i is not None:
            f = av.VideoFrame.from_ndarray(draw(w, h, i), format='rgb24').reformat(format='yuv420p')
            f.pts = i
            f.time_base = fractions.Fraction(1, 30)
        packets += [(p.pts, bytes(p)) for p in s.encode(f)]
    head = bytes(s.codec_context.extradata or b'')
    aus = []
    for pts, b in packets:
        us = units(b)
        head = head or b''.join(b'\0\0\0\1' + u for u in us if u[0] & 31 in (7, 8))
        aus.append((pts, b''.join(b'\0\0\0\1' + u for u in us if u[0] & 31 in (1, 5))))
    head = b''.join(b'\0\0\0\1' + u for u in units(head) if u[0] & 31 in (7, 8))
    # what is right: decode exactly the bytes that go into the kernel
    d = av.CodecContext.create('h264', 'r')
    d.thread_count = 1
    sums, order = {}, []
    for k, (pts, b) in enumerate(aus):
        p = av.Packet((head if k == 0 else b'') + b)
        p.pts = pts
        for f in d.decode(p):
            order.append(f)
    order += d.decode(None)
    for f in order:
        a = f.reformat(format='nv21') if False else f.to_ndarray()          # yuv420p, tight
        assert a.shape == (h * 3 // 2, w)
        flat = a.reshape(-1)
        Y, U, V = flat[:w * h], flat[w * h:w * h * 5 // 4], flat[w * h * 5 // 4:]
        vu = np.empty(w * h // 2, np.uint8)
        vu[0::2], vu[1::2] = V, U
        sums[f.pts] = (zlib.crc32(Y.tobytes()), zlib.crc32(vu.tobytes()))
    assert sorted(sums) == list(range(count)), sorted(sums)
    return head, aus, [sums[i] for i in range(count)]


def dump(name, b):
    lines = [','.join(str(x) for x in b[i:i + 40]) for i in range(0, len(b), 40)]
    return 'static const uint8_t %s[]={\n%s};\n' % (name, ',\n'.join(lines))


text = '/* made by tests/make_clip.py: our own drawing, H.264 by x264. Do not edit. */\n'
rows = []
common = {'threads': '1', 'preset': 'slow', 'x264-params': ''}
for n, (w, h, count, profile, x) in enumerate([
        (320, 240, 12, 'Baseline', 'cabac=0:bframes=0:ref=1:keyint=250:crf=30:annexb=1:repeat-headers=1:sliced-threads=0'),
        (640, 360, 24, 'Main', 'cabac=1:bframes=2:b-pyramid=0:ref=3:keyint=250:crf=32:annexb=1:repeat-headers=1:sliced-threads=0:weightp=1')], 1):
    head, aus, sums = film(w, h, count, dict(common, **{'x264-params': x}), profile)
    data = b''.join(b for _, b in aus)
    text += dump('vdecClip%dHead' % n, head) + dump('vdecClip%dData' % n, data)
    text += 'static const uint32_t vdecClip%dSizes[]={%s};\n' % (n, ','.join(str(len(b)) for _, b in aus))
    text += 'static const uint8_t vdecClip%dOrder[]={%s};   /* which picture each piece is, in the order of showing */\n' % (n, ','.join(str(p) for p, _ in aus))
    text += 'static const uint32_t vdecClip%dSums[][2]={%s};   /* CRC-32 of Y, of VU */\n' % (n, ','.join('{0x%08xU,0x%08xU}' % s for s in sums))
    rows.append('{%d,%d,%d,vdecClip%dHead,sizeof(vdecClip%dHead),vdecClip%dData,vdecClip%dSizes,vdecClip%dOrder,vdecClip%dSums}' % ((w, h, count) + (n,) * 6))
    print(profile, w, h, count, 'pictures,', len(data), 'bytes; order', [p for p, _ in aus], 'SPS', head[4:16].hex())
text += ('typedef struct {uint32_t w,h,count;const uint8_t *head;uint32_t headBytes;const uint8_t *data;const uint32_t *sizes;const uint8_t *order;const uint32_t (*sums)[2];} VdecClip;\n'
         'static const VdecClip vdecClips[2]={%s};\n' % ',\n '.join(rows))
open(N + r'\kernel\IOS6LeoVdecClip.inc', 'w', newline='\n').write(text)
