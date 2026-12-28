r"""thick.py: 17, 20, 23 points and the short notices -> shots\island-thick.png. Screens: real pictures of the emulator; bar of web (bar-styles.png); island as in src\island.c, Arial instead of Helvetica."""
import runpy, sys, math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
T = Path(__file__).resolve().parent; H = T.parents[1]; W = H.parent
src = (T / 'mock.py').read_text(encoding='utf-8').split('\ndef small_music')[0]
exec(src.replace('Path(__file__).resolve().parents[2]', 'H'))
RED = (255, 69, 58); WHITE = (255, 255, 255)
part = lambda h, n: (h * n + 14) // 28


def sign(p, kind, c, x, y, n):              # as sign() in island.c, y upwards there
    k = n / 18; at = lambda a, b: ((x + a * k) * Z, (y + n - b * k) * Z)
    def line(pts, w):
        q = [at(*v) for v in pts]; r = w * k * Z / 2; p.d.line(q, fill=c, width=round(2 * r), joint='curve')
        for a, b in q: p.d.ellipse((a - r, b - r, a + r, b + r), fill=c)
    def cup(a, b, w, h, r): u, v = at(a, b + h), at(a + w, b); p.d.rounded_rectangle((*u, *v), r * k * Z, fill=c)
    if kind == 'bolt': p.d.polygon([at(*v) for v in ((10.8, 17.5), (3.6, 7.8), (8.2, 7.8), (7.2, .5), (14.4, 10.2), (9.8, 10.2))], fill=c)
    if kind == 'phones':
        line([(2.2, 7)] + [(9 + 6.8 * math.cos(math.radians(a)), 9 + 6.8 * math.sin(math.radians(a))) for a in range(180, -1, -5)] + [(15.8, 7)], 1.8)
        cup(1.3, 1.5, 4.2, 7, 1.6); cup(12.5, 1.5, 4.2, 7, 1.6)
    if kind == 'tick': line([(3, 8.6), (7.2, 4.2), (15, 13.6)], 2.4)


def small(h, kind):
    p = Pill((96, h), h / 2); art, sg, dg, lv, lw, ls = (part(h, n) for n in (20, 18, 15, 16, 3, 5)); y = (h - sg) / 2; base = h / 2 + dg * .36
    if kind == 'music': p.art(8, (h - art) // 2, art, part(h, 5)); p.bars(87 - lw - 4 * ls, h // 2, lv, lw, ls - lw, PINK)
    if kind == 'call': p.phone(9, y + 1, sg - 2, GREEN); p.text(87, base, '0:42', dg, GREEN, a='rs')
    if kind == 'charge': sign(p, 'bolt', GREEN, 9, y, sg); p.text(87, base, '75%', dg, GREEN, a='rs')
    if kind == 'phones': sign(p, 'phones', WHITE, 9, y, sg); sign(p, 'tick', GREEN, 87 - sg, y, sg)
    return p


def middle(h, kind):
    f = 16; base = h / 2 + f * .36; wide = lambda t: font(f).getlength(t) / Z
    if kind == 'charge':
        a, b = 'Charging', '75%'; w = round(14 + wide(a) + 8 + wide(b) + 7 + 32 + 12); p = Pill((w, h), h / 2)
        p.text(14, base, a, f, 'white'); e = w - 44; p.text(e - 7, base, b, f, GREEN, a='rs'); y = h / 2 - 7
        p.box(e, y, 29, 14, 4.5, (61, 61, 64)); p.box(e, y, 21, 14, 4.5, GREEN); p.box(e + 12, y, 9.75, 14, 0, GREEN); p.box(e + 30, y + 4.5, 2, 5, 1, (61, 61, 64))
    else:
        sg = part(h, 18); t = 'Living Room Speaker'; x = 12 + sg + 8
        while x + wide(t) + 14 > 195: t = t.rstrip('.')[:-1].rstrip() + '...'
        w = round(x + wide(t) + 14); p = Pill((w, h), h / 2); sign(p, 'phones', WHITE, 12, (h - sg) / 2, sg); p.text(x, base, t, f, 'white')
    return p


sheet_bars = Image.open(H / 'shots' / 'bar-styles.png').convert('RGB')
def bar_of(y, screen, wipe=()):             # web's new bar from its drawing, on the screen's own ground
    b = sheet_bars.crop((1146, y, 2106, y + 68)).resize((480, 34), Image.LANCZOS); d = ImageDraw.Draw(b); g = b.crop((180, 0, 181, 34))
    for a, e in ((186, 290),) + tuple(wipe):
        for x in range(a, e): b.paste(g, (x, 0))
    return b
def screen(path, y, wipe=()):
    s = Image.open(path).convert('RGB'); s.paste(bar_of(y, s, wipe), (0, 0)); return s
HOME, BLACK, ALL = 354, 162, 942
home = H / 'shots/one/bar-1.png'
apps = [('Home', home, HOME), ('Safari', W / 'b3/emu/pics/x11.png', BLACK), ('Settings', W / 'search-smooth2/out/settings.png', HOME), ('Music', W / 'music/ios6/out/pics/m-songs.png', BLACK),
        ('Music, now playing', W / 'music/ios6/out/pics/m-flip.png', BLACK)]
def on(s, p, top):
    s = s.copy(); b = p.i.resize((p.w, p.h), Image.LANCZOS); s.paste(b, ((480 - p.w) // 2, top), b); return s
f1, f2 = (ImageFont.truetype(r'C:\Windows\Fonts\arialbd.ttf', n) for n in (26, 19)); G, CH = 24, 250
heights = [('17 points (before)', 28, 3), ('20 points (recommended)', 34, 2), ('23 points', 38, 2)]
wide = 5 * (480 + G) + G; out = Image.new('RGB', (wide, 60 + 3 * (CH + 70) + 1180), (30, 31, 36)); d = ImageDraw.Draw(out); y = 14
for name, h, top in heights:
    d.text((G, y), name, font=f1, fill='white'); y += 38
    for i, (n, path, b) in enumerate(apps):
        s = on(screen(path, b), small(h, 'music'), top); out.paste(s.crop((0, 0, 480, CH)), (G + i * (480 + G), y))
        if name.startswith('17'): d.text((G + i * (480 + G) + 280, y - 26), n, font=f2, fill=(150, 200, 255))
    y += CH + 28
d.text((G, y), 'Three times larger, 17 / 20 / 23, over Music and Safari', font=f1, fill='white'); y += 38
for i, (name, h, top) in enumerate(heights):
    for j, a in enumerate((apps[4], apps[1])):
        s = on(screen(a[1], a[2]), small(h, 'music'), top).crop((105, 0, 375, 62)).resize((810, 186), Image.LANCZOS); out.paste(s, (G + i * 834, y + j * 196))
y += 2 * 196 + 20
ALL_GONE = ((120, 151), (292, 345))         # speed; degrees and Bluetooth
rows = [('A  compact: covers nothing in the bar', [('charge', HOME, ()), ('phones', HOME, ()), ('charge', ALL, ()), ('phones', ALL, ())], small),
        ('B  middle: speed, degrees and small signs beside it have to fade out for 3 seconds', [('charge', HOME, ((313, 367),)), ('phones', HOME, ((313, 367),)), ('charge', ALL, ((292, 330),)), ('phones', ALL, ALL_GONE)], middle)]
for name, l, fn in rows:
    d.text((G, y), name, font=f1, fill='white'); y += 38
    for i, (k, b, wipe) in enumerate(l):
        s = on(screen(home, b, wipe), fn(34, k), 2); x = G + i * 624
        out.paste(s.crop((0, 0, 480, 100)), (x, y)); out.paste(s.crop((90, 0, 390, 48)).resize((600, 96), Image.LANCZOS), (x, y + 108)); print(name[0], k, fn(34, k).w)
    y += 230
out = out.crop((0, 0, wide, y)); out.save(H / 'shots' / 'island-thick.png'); print(out.size)
