r"""bar.py: island fully inside the 20-point bar against a 25-point bar -> shots\island-bar.png. Real pictures of the emulator, bar of web, Arial."""
from pathlib import Path
T = Path(__file__).resolve().parent
src = (T / 'thick.py').read_text(encoding='utf-8').split("\nf1, f2 = ")[0]
exec(src)
from PIL import ImageChops


def small(h, kind):                         # as island.c: cover and bars as large as the height allows
    p = Pill((96, h), h / 2); art, sg = h - 6, h - 10; y = 5; base = h / 2 + 17 * .36
    if kind == 'music': p.art(7, 3, art, 7); p.bars(87 - 4 - 24, h // 2, h - 10, 4, 2, PINK)
    if kind == 'call': p.phone(9, y + 1, sg - 2, GREEN); p.text(87, base, '0:42', 17, GREEN, a='rs')
    if kind == 'charge': sign(p, 'bolt', GREEN, 9, y, sg); p.text(87, base, '75%', 17, GREEN, a='rs')
    if kind == 'phones': sign(p, 'phones', WHITE, 9, y, sg); sign(p, 'tick', GREEN, 87 - sg, y, sg)
    return p


def tall(path, y, n=42):                    # the page begins at n, moved down, the bar's ground stretched, its signs as large as before
    s = Image.open(path).convert('RGB'); b = bar_of(y, s); o = Image.new('RGB', (480, 800)); o.paste(s.crop((0, 34, 480, 800 - n + 34)), (0, n))
    g = b.crop((180, 0, 181, 34)); flat = g.resize((480, 34)); o.paste(g.resize((1, n), Image.BILINEAR).resize((480, n)), (0, 0))
    m = ImageChops.difference(b, flat).convert('L').point(lambda v: 255 if v > 10 else 0); o.paste(b, (0, (n - 34) // 2), m); return o


f1, f2 = (ImageFont.truetype(r'C:\Windows\Fonts\arialbd.ttf', n) for n in (26, 19)); G, CH = 24, 200
rows = [('1  Bar as it is (20 points), island 18 points, nothing hangs out', screen, 30, 2), ('2  New bar 25 points, island 22 points: every page moves down 5 points', tall, 36, 3)]
wide = 5 * (480 + G) + G; out = Image.new('RGB', (wide, 1300), (30, 31, 36)); d = ImageDraw.Draw(out); y = 14
for name, fn, h, top in rows:
    d.text((G, y), name, font=f1, fill='white'); y += 60
    for i, (n, path, b) in enumerate(apps):
        out.paste(on(fn(path, b), small(h, 'music'), top).crop((0, 0, 480, CH)), (G + i * (480 + G), y)); d.text((G + i * (480 + G), y - 24), n, font=f2, fill=(150, 200, 255))
    y += CH + 14
    for i, (kind, a) in enumerate((('music', 0), ('call', 2), ('charge', 0), ('phones', 1))):
        out.paste(on(fn(apps[a][1], apps[a][2]), small(h, kind), top).crop((90, 0, 390, 56)).resize((600, 112), Image.LANCZOS), (G + i * 632, y))
    y += 112 + 30
out = out.crop((0, 0, wide, y)); out.save(H / 'shots' / 'island-bar.png'); print(out.size)
