"""mock.py: PC picture of the island at the real size of the glass -> shots\\island.png. Places as in src\\island.c, pixels of 480x800. Song, cover and names are made up."""
import colorsys, math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
H = Path(__file__).resolve().parents[2]
Z = 4
TOP, SMALL, NOTICE, LARGE, ROUND = 3, (96, 28), (470, 28), (470, 178), 42
font = lambda s, b=1: ImageFont.truetype(r'C:\Windows\Fonts\arial%s.ttf' % ('bd' if b else ''), round(s * Z))
ORANGE, GREEN, GREY, PINK = (255, 159, 10), (48, 209, 88), (152, 152, 157), (255, 122, 150)


def cover(n):
    i = Image.new('RGB', (n, n)); p = i.load()
    for y in range(n):
        for x in range(n):
            r = math.hypot(x - n * .7, y - n * .3) / n
            p[x, y] = tuple(int(255 * v) for v in colorsys.hsv_to_rgb((.93 + .16 * r) % 1, .62, 1 - .55 * r))
    d = ImageDraw.Draw(i)
    for k in range(5):
        d.arc((n * (.7 - .12 * k - .1), n * (.3 - .12 * k - .1), n * (.8 + .12 * k), n * (.4 + .12 * k)), 0, 360, fill=(255, 235, 225), width=max(1, n // 60))
    return i


class Pill:
    def __init__(s, size, r):
        s.w, s.h = size
        s.i = Image.new('RGBA', (s.w * Z, s.h * Z)); s.d = ImageDraw.Draw(s.i)
        s.box(0, 0, s.w, s.h, r, (0, 0, 0))

    def box(s, x, y, w, h, r, c): s.d.rounded_rectangle((x * Z, y * Z, (x + w) * Z - 1, (y + h) * Z - 1), r * Z, fill=c)

    def text(s, x, y, t, size, c, b=1, a='ls'): s.d.text((x * Z, y * Z), t, font=font(size, b), fill=c, anchor=a)

    def art(s, x, y, n, r):
        m = Image.new('L', (n * Z, n * Z)); ImageDraw.Draw(m).rounded_rectangle((0, 0, n * Z - 1, n * Z - 1), r * Z, fill=255)
        s.i.paste(cover(n * Z), (x * Z, y * Z), m)

    def bars(s, x, y, high, w, gap, c):
        for k, v in enumerate((.45, .8, 1, .6, .35)): s.box(x + k * (w + gap), y - high * v / 2, w, high * v, w / 2, c)

    def poly(s, pts, c): s.d.polygon([(x * Z, y * Z) for x, y in pts], fill=c)

    def phone(s, x, y, n, c):
        c8, s8 = math.cos(2.356), math.sin(2.356)

        def at(px, py):                 # as phone() in island.c, y upwards there
            px, py = px * n / 16, (py + 1.5) * n / 16
            return (x + n / 2 + px * c8 - py * s8, y + n / 2 - px * s8 - py * c8)

        def curve(p):
            return [tuple(sum(w * q[i] for w, q in zip(((1 - u) ** 3, 3 * u * (1 - u) ** 2, 3 * u * u * (1 - u), u ** 3), p)) for i in (0, 1)) for u in [k / 20 for k in range(21)]]
        for bx in (-9, 3.4):
            pts = []
            for cx, cy, a0 in ((bx + 3.9, -.3, 0), (bx + 1.7, -.3, 90), (bx + 1.7, -3.3, 180), (bx + 3.9, -3.3, 270)):
                pts += [at(cx + 1.7 * math.cos(math.radians(a0 + 9 * k)), cy + 1.7 * math.sin(math.radians(a0 + 9 * k))) for k in range(11)]
            s.poly(pts, c)
        s.poly([at(*q) for q in curve([(-9, -.5), (-8, 5), (8, 5), (9, -.5)]) + curve([(4.5, -.5), (3.5, 1.2), (-3.5, 1.2), (-4.5, -.5)])], c)

    def clock(s, x, y, n, c):
        s.d.ellipse((x * Z, y * Z, (x + n) * Z, (y + n) * Z), outline=c, width=2 * Z)
        s.d.line(((x + n / 2) * Z, (y + n / 2) * Z, (x + n / 2) * Z, (y + 4) * Z), fill=c, width=2 * Z)
        s.d.line(((x + n / 2) * Z, (y + n / 2) * Z, (x + n - 5) * Z, (y + n / 2) * Z), fill=c, width=2 * Z)


def small_music():
    p = Pill(SMALL, 14); p.art(10, 4, 20, 5); p.bars(63, 14, 16, 3, 2, PINK); return p


def small_call():
    p = Pill(SMALL, 14); p.phone(10, 6, 16, GREEN); p.text(86, 19.5, '0:42', 15, GREEN, a='rs'); return p


def small_timer():
    p = Pill(SMALL, 14); p.clock(10, 6, 16, ORANGE); p.text(86, 19.5, '4:32', 15, ORANGE, a='rs'); return p


def charging():
    p = Pill(NOTICE, 14); p.text(18, 19.5, 'Charging', 15, 'white'); e = 470 - 50; p.text(e - 8, 19.5, '75%', 15, GREEN, a='rs')
    p.box(e, 7, 29, 14, 4.5, (61, 61, 64)); p.box(e, 7, 21, 14, 4.5, GREEN); p.box(e + 12, 7, 9.75, 14, 0, GREEN); p.box(e + 30, 11.5, 2, 5, 1, (61, 61, 64)); return p


def bluetooth():
    p = Pill(NOTICE, 14); p.text(18, 19.5, 'Headphones', 15, 'white'); p.text(452, 19.5, 'Connected', 15, GREY, a='rs'); return p


def large():
    p = Pill(LARGE, ROUND); p.art(26, 22, 66, 12); p.text(108, 47, 'Midnight Harbor', 21, 'white'); p.text(108, 73, 'The Paper Lanterns', 17, GREY, b=0)
    p.bars(408, 55, 28, 4, 3.5, PINK)
    p.text(26, 119, '1:07', 14, GREY); p.text(444, 119, '-2:46', 14, GREY, a='rs'); p.box(77, 111, 316, 6, 3, (69, 69, 74)); p.box(77, 111, 91, 6, 3, 'white')
    y = 147
    for m, way in ((135, -1), (335, 1)):
        for k in (15, 0): p.poly([(m + way * k, y), (m + way * (k - 15), y - 11), (m + way * (k - 15), y + 11)], 'white')
    for x in (225, 238): p.box(x, y - 14, 7, 28, 2, 'white')
    return p


home = Image.open(H / 'shots' / 'h6.png').convert('RGB')
bar = Image.open(H / 'shots' / 'bar-styles.png').convert('RGB').crop((1146, 354, 2106, 422)).resize((480, 34), Image.LANCZOS)
ImageDraw.Draw(bar).rectangle((186, 0, 290, 33), fill=bar.getpixel((183, 16)))
home.paste(bar, (0, 0))
shots = [('Small, music', small_music()), ('Held: large', large()), ('Call', small_call()), ('Charging (about 3 s)', charging()), ('Timer', small_timer())]
G = 24
sheet = Image.new('RGB', (len(shots) * (480 + G) + G, 40 + 800 + 30 + 260), (30, 31, 36)); d = ImageDraw.Draw(sheet)
f = ImageFont.truetype(r'C:\Windows\Fonts\arialbd.ttf', 20)
for i, (name, p) in enumerate(shots):
    x = G + i * (480 + G); s = home.copy()
    big = p.i.resize((p.w, p.h), Image.LANCZOS); s.paste(big, ((480 - p.w) // 2, 3), big); sheet.paste(s, (x, 40)); d.text((x, 10), name, font=f, fill='white')
x = G; d.text((x, 850), 'Three times larger', font=f, fill='white')
y = 884
for p in (small_music(), small_call(), small_timer(), None, charging(), bluetooth()):
    if not p: x, y = G, y + 120; continue
    k = 3 if p.w < 100 else 2.6
    b = p.i.resize((round(p.w * k), round(p.h * k)), Image.LANCZOS)
    sheet.paste((74, 110, 140), (x - 10, y, x + b.width + 10, y + b.height + 20)); sheet.paste(b, (x, y + 10), b); x += b.width + 30
sheet.save(H / 'shots' / 'island.png'); print(sheet.size)
