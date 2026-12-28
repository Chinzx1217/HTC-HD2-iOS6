r"""mock.py ICONS PICS (both folders made by pics.py): the app switcher, original and with previews, at the real size of the glass -> ../../shots/switcher.png. Private: Apple's pictures are in it, never into github.
Real: the linen (FolderSwitcherBG, shown from 26 points down as SBLinenView type 1 does), SwitcherShadowTop, FolderShadowBottom, the white line, the home screen with its faded icons (pictures of the emulator).
Drawn here: letters in Arial, keys, the Close All button (in the code UIKit draws it), badge; places as in ../src/switcher.c, those of the original tray are near, not measured."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
H = Path(__file__).resolve().parents[2]; W = H.parent
Z = 3                                       # drawn three times larger; points: 1.5 x 1.667 pixels
X, Y = lambda v: v * 1.5, lambda v: v * 5 / 3
TALL, ROW, TILE_Y, TILE_W, TILE_H, ICON_W, ICON_H = 158, 44, 52, 64, 96, 30, 27
font = lambda s, b=1: ImageFont.truetype(r'C:\Windows\Fonts\arial%s.ttf' % ('bd' if b else ''), round(s * Z))
pages = [('Compass', 'home1228/shots/two/compass.png'), ('Settings', 'home1228/shots/one/22.png'), ('Music', 'home1228/shots/one/m4.png'), ('Radio', 'music/ios6/out/pics/radio1.png')]


def rounded(im, r):
    m = Image.new('L', im.size); ImageDraw.Draw(m).rounded_rectangle((0, 0, im.width - 1, im.height - 1), r, fill=255); im = im.convert('RGBA'); im.putalpha(m); return im


def linen(high):                            # what Apple's tray shows by itself at this height, in points
    h = round(Y(high)); i = LOOK('FolderSwitcherBG').convert('RGB').crop((0, 26, 320, 26 + high)).resize((480, h), Image.BICUBIC)
    for n, y in (('SwitcherShadowTop', 0), ('FolderShadowBottom', h - round(Y(17)))):
        s = LOOK(n); s = s.resize((480, round(Y(s.height))), Image.BICUBIC); i.paste((0, 0, 0), (0, y), s.getchannel('A'))
    return i.resize((480 * Z, h * Z), Image.NEAREST)


def ghosts():                               # the home screen under the open tray: Apple fades the icons of the page, not the picture behind, not the dock; no page dots
    f, p = (Image.open(H / 'shots/two' / n).convert('RGB') for n in ('folder.png', 'page-3.png'))
    o = p.copy(); o.paste(f.crop((0, 393, 480, 800)), (0, 188)); o.paste(f.crop((0, 0, 480, 177)), (0, 0)); o.paste(p.crop((156, 145, 210, 177)), (156, 145)); o.paste(p.crop((0, 595, 480, 800)), (0, 595))
    for x in (213, 238, 263): o.paste(o.crop((x - 8, 618, x + 8, 634)), (x - 8, 634), Image.new('L', (16, 16), 255))
    return o


def tray(kind):
    t = linen(TALL); d = ImageDraw.Draw(t)
    box = lambda x, y, w, h, r, c, o=None: d.rounded_rectangle((X(x) * Z, Y(y) * Z, X(x + w) * Z, Y(y + h) * Z), r * Z, fill=c, outline=o, width=Z)
    my = Y(ROW / 2) * Z
    for k, x in enumerate((26, 66, 106)):   # back, play, next
        c = X(x) * Z; tri = lambda a, b, way: d.polygon([(a, my), (a - way * b * Z, my - 9 * Z), (a - way * b * Z, my + 9 * Z)], fill='white')
        if k == 1:
            for q in (-8, 2): d.rectangle((c + q * Z, my - 10 * Z, c + (q + 6) * Z, my + 10 * Z), fill='white')
        else:
            way = 1 if k else -1; tri(c + way * 13 * Z, 13, way); tri(c, 13, way)
    d.text((X(130) * Z, my), 'Midnight Harbor', font=font(18), fill='white', anchor='lm')
    bw, bh = round(X(78)) * Z, round(Y(30)) * Z; g = Image.new('RGB', (1, bh)); [g.putpixel((0, q), (v, v, v + 3)) for q in range(bh) for v in [round(96 - 34 * q / bh * 2) if q < bh // 2 else round(44 - 14 * (q / bh - .5) * 2)]]
    g = rounded(g.resize((bw, bh)), 8 * Z); at = round(X(232)) * Z, round(Y(7)) * Z; t.paste(g, at, g); d.rounded_rectangle((*at, at[0] + bw, at[1] + bh), 8 * Z, outline=(12, 12, 14), width=Z)
    d.text((X(271) * Z, my), 'Close All', font=font(17), fill='white', anchor='mm')
    for i, (name, path) in enumerate(pages[:4]):
        x, y = 8 + 80 * i, TILE_Y; lift = 34 if kind == 'swipe' and i == 1 else 0; y -= lift
        s = Image.open(W / path).convert('RGB').resize((round(X(TILE_W)) * Z, round(Y(TILE_H)) * Z), Image.LANCZOS)
        if kind == 'locked': s = Image.new('RGB', s.size, (74, 75, 80))
        s = rounded(s, 5 * Z)
        if lift: s.putalpha(s.getchannel('A').point(lambda v: v * 6 // 10))
        px, py = round(X(x)) * Z, round(Y(y)) * Z
        d.rounded_rectangle((px - Z, py - Z, px + s.width, py + s.height), 6 * Z, fill=(20, 20, 22)) if not lift else None
        t.paste(s, (px, py), s)
        ic = ICONS[i].resize((45 * Z, 45 * Z), Image.LANCZOS); ix, iy = px + (s.width - ic.width) // 2, py + s.height - ic.height - 7 * Z
        t.paste(ic, (ix, iy), ic)
        if i == 1 and kind != 'edit':       # a badge: at the upper right corner
            bx, by = px + s.width - 14 * Z, py - 7 * Z
            d.ellipse((bx, by, bx + 25 * Z, by + 25 * Z), fill=(214, 24, 24), outline='white', width=2 * Z); d.text((bx + 12.5 * Z, by + 12.5 * Z), '2', font=font(16), fill='white', anchor='mm')
        if kind == 'edit':
            bx, by = px - 9 * Z, py - 9 * Z
            d.ellipse((bx, by, bx + 28 * Z, by + 28 * Z), fill=(200, 20, 20), outline='white', width=3 * Z); d.rectangle((bx + 8 * Z, by + 12 * Z, bx + 20 * Z, by + 16 * Z), fill='white')
    return t.resize((480, round(Y(TALL))), Image.BOX)


def old():
    h = round(Y(94)); t = linen(94); f = font(17)
    for i, (name, _) in enumerate(pages[:4]):
        ic = ICONS[i].resize((85 * Z, 85 * Z), Image.LANCZOS); t.paste(ic, (round(X(15 + 77 * i)) * Z, 20 * Z), ic); ImageDraw.Draw(t).text((round(X(15 + 77 * i) + 42) * Z, 124 * Z), name, font=f, fill='white', anchor='mm')
    return t.resize((480, h), Image.BOX)


def phone(t):
    s = Image.new('RGB', (480, 800)); h = t.height; s.paste(ghosts().crop((0, h, 480, 800)), (0, 0)); s.paste(t, (0, 800 - h))
    s.paste((255, 255, 255), (0, 800 - h - 2, 480, 800 - h), Image.new('L', (480, 2), 38)); return s     # Apple's line: white, 0.3 x 0.5


if __name__ == '__main__':
    ICONS = [Image.open(p).convert('RGBA') for p in sorted((Path(sys.argv[1])).glob('icon-*.png'))]     # Compass, Settings, Music, Radio
    LOOK = lambda n: Image.open(Path(sys.argv[2]) / ('_%s.png' % n)).convert('RGBA')
    f = ImageFont.truetype(r'C:\Windows\Fonts\arialbd.ttf', 20); G = 24
    all_ = [('Original (iOS 6)', old()), ('Previews', tray(''))]
    o = Image.new('RGB', (len(all_) * (480 + G) + G, 864), (30, 31, 36)); d = ImageDraw.Draw(o)
    for i, (n, t) in enumerate(all_): d.text((G + i * (480 + G), 12), n, font=f, fill='white'); o.paste(phone(t), (G + i * (480 + G), 44))
    o.save(H / 'shots/switcher.png'); print(o.size)
