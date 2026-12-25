"""draw_art.py          draws every picture of the map app -> maps\\art\\*.png, and out\\preview.png to look at.
All of it is drawn here from measures; nothing is taken from another picture."""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = H + r'\art'
os.makedirs(ART, exist_ok=True)
K = 8                                               # drawn 8 times as large


class Pen:
    """a mask of W x H points"""
    def __init__(self, w, h=None):
        self.w, self.h = w, h or w
        self.m = Image.new('L', (self.w * K, self.h * K))
        self.d = ImageDraw.Draw(self.m)

    def line(self, *p, w=2.0, end=True, fill=255):
        q = [(x * K, y * K) for x, y in p]
        self.d.line(q, fill=fill, width=int(w * K), joint='curve')
        if end:
            for x, y in (p[0], p[-1]):
                self.oval(x, y, w / 2, fill=fill)
        return self

    def oval(self, x, y, r, ry=None, fill=255):
        ry = ry or r
        self.d.ellipse([(x - r) * K, (y - ry) * K, (x + r) * K - 1, (y + ry) * K - 1], fill=fill)
        return self

    def poly(self, *p, fill=255):
        self.d.polygon([(x * K, y * K) for x, y in p], fill=fill)
        return self

    def rect(self, a, b, c, d, r=0, fill=255):
        self.d.rounded_rectangle([a * K, b * K, c * K - 1, d * K - 1], r * K, fill=fill)
        return self

    def small(self, s=1):
        return self.m.resize((int(self.w * s), int(self.h * s)), Image.BOX)


def flat(mask, colour=(0, 0, 0)):
    im = Image.new('RGBA', mask.size, colour + (0,))
    im.putalpha(mask)
    return im


def slope(size, stops):
    w, h = size
    y = (np.arange(h) + .5) / h
    ch = [np.interp(y, [s[0] for s in stops], [s[1][i] for s in stops]) for i in range(len(stops[0][1]))]
    a = np.repeat(np.stack(ch, 1)[:, None, :], w, 1)
    return Image.fromarray(a.round().astype('uint8'), 'RGB' if len(ch) == 3 else 'RGBA')


def save(name, im):
    im.save(os.path.join(ART, name + '.png'), optimize=True)
    return im


# ---- glyphs of the bars: only their shape counts ----
def arrow_locate():
    return Pen(20).poly((18, 2), (11.6, 18.4), (9.6, 10.4), (1.6, 8.4))


def listing():
    p = Pen(20)
    for y in (4, 10, 16):
        p.oval(3, y, 1.4).rect(6.5, y - 1, 18.5, y + 1)
    return p


def page():
    p = Pen(20)
    p.rect(3, 1, 17, 19, 1).rect(4.7, 2.7, 15.3, 17.3, fill=0)
    p.poly((3, 11), (12, 19.2), (3, 19.2), fill=0)
    p.poly((3, 10.6), (10.5, 11.6), (11.8, 19))
    return p


def ways():
    p = Pen(22, 20)                                 # a sign with an arrow that turns
    p.poly((11, 0), (21, 10), (11, 20), (1, 10))
    p.line((7.6, 14), (7.6, 9.6), (13, 9.6), w=2, end=False, fill=0).poly((12.6, 6), (16.8, 9.6), (12.6, 13.2), fill=0)
    return p


def swap():
    p = Pen(20, 24)
    p.line((6, 21), (6, 6), w=2.4).poly((1.2, 8), (6, 1.6), (10.8, 8))
    p.line((14, 3), (14, 18), w=2.4).poly((9.2, 16), (14, 22.4), (18.8, 16))
    return p


def car():
    p = Pen(26, 18)
    p.poly((6.2, 2.4), (19.8, 2.4), (22.6, 8), (3.4, 8)).rect(2, 7.4, 24, 14, 2).rect(3.4, 13, 7.4, 17, 1).rect(18.6, 13, 22.6, 17, 1)
    p.poly((7.4, 4), (18.6, 4), (20.2, 7.6), (5.8, 7.6), fill=0).oval(5.8, 10.6, 1.4, fill=0).oval(20.2, 10.6, 1.4, fill=0)
    return p


def foot():
    p = Pen(18, 18)
    p.oval(9.8, 2.2, 1.9).line((9.4, 5.6), (8.6, 10.6), w=3.2).line((9, 10.6), (11.4, 13.2), (12, 16.8), w=2).line((8.4, 10.6), (7.4, 13.6), (4.6, 16.8), w=2)
    p.line((9, 5.8), (5.8, 7.6), (5.2, 10.2), w=1.6).line((9.8, 5.8), (11.4, 8.4), (13.8, 9.4), w=1.6)
    return p


def bike():
    p = Pen(26, 18)
    for x in (5.6, 20.4):
        p.oval(x, 12, 4.9).oval(x, 12, 3.5, fill=0)
    for q in (((5.6, 12), (9.6, 5.4), (17, 5.4), (12.2, 12), (5.6, 12)), ((8.6, 3.4), (12.2, 12)), ((20.4, 12), (16.4, 3), (19, 2.6))):
        p.line(*q, w=1.5)
    return p.line((7, 3.2), (10.4, 3.2), w=1.6)


# ---- the steps: white on the green sign, 44 points ----
def head(p, x, y, a, s=8.5):
    """an arrow head whose point is at X, Y; A = where it looks to, 0 = up, clockwise"""
    c, n = math.cos(math.radians(a)), math.sin(math.radians(a))
    p.poly(*[(x + u * c - v * n, y + u * n + v * c) for u, v in ((0, 0), (s, s * 1.15), (-s, s * 1.15))])


def curve(x0, y0, x1, y1, x2, y2, n=24):
    return [((1 - t) ** 2 * x0 + 2 * t * (1 - t) * x1 + t * t * x2, (1 - t) ** 2 * y0 + 2 * t * (1 - t) * y1 + t * t * y2) for t in np.linspace(0, 1, n)]


def step(kind):
    p = Pen(44)
    W = 5.6
    if kind == 'straight':
        p.line((22, 40), (22, 12), w=W, end=False)
        head(p, 22, 3, 0)
    elif kind == 'left':
        p.line((28, 40), *curve(28, 24, 28, 17, 21, 17), (13, 17), w=W, end=False)
        head(p, 4, 17, -90)
    elif kind == 'bearleft':
        p.line((27, 40), *curve(27, 28, 27, 22, 22, 17), (15, 10), w=W, end=False)
        head(p, 9.5, 4.5, -45)
    elif kind == 'uturn':
        p.line((32, 40), (32, 16), *curve(32, 16, 32, 6.5, 22.5, 6.5), *curve(22.5, 6.5, 13, 6.5, 13, 16), (13, 26), w=W, end=False)
        head(p, 13, 36, 180)
    elif kind == 'roundabout':
        p.oval(20, 20, 13).oval(20, 20, 7.8, fill=0)
        p.poly((20, 20), (44, 14), (44, 44), (22, 44), fill=0)
        p.line((20, 31), (20, 42), w=W, end=False)
        p.line((31, 13), (34, 10), w=W, end=False)
        head(p, 41, 4, 45, 7.6)
    elif kind == 'arrive':
        p.oval(22, 15, 12).poly((10.7, 19), (33.3, 19), (22, 41)).oval(22, 15, 4.6, fill=0)
    return p


def steps():
    r = {k: step(k).m for k in ('straight', 'left', 'bearleft', 'uturn', 'roundabout', 'arrive')}
    for a in ('left', 'bearleft'):
        r[a.replace('left', 'right')] = r[a].transpose(Image.FLIP_LEFT_RIGHT)
    return r


# ---- what lies on the map ----
def pin(colour):
    w, h = 32, 39                                   # the point is at 8, 35: HD2MapView.m
    im = Image.new('RGBA', (w * K, h * K))
    sh = Pen(w, h).line((8, 35), (21, 20), w=1.6).oval(23, 17.5, 6.2, 5)
    im.alpha_composite(flat(sh.m.filter(ImageFilter.GaussianBlur(1.1 * K)).point(lambda v: int(v * .42))))
    im.alpha_composite(flat(Pen(w, h).poly((7, 13), (9, 13), (8.3, 35), (7.7, 35)).m, (120, 122, 128)))
    im.alpha_composite(flat(Pen(w, h).poly((7, 13), (7.7, 13), (7.95, 34), (7.7, 34)).m, (205, 207, 212)))
    ball = Pen(w, h).oval(8, 8, 7.4).m
    y, x = np.mgrid[0:h * K, 0:w * K] / K
    d = np.clip(np.hypot(x - 5.6, y - 5.2) / 11, 0, 1)[..., None]
    c = np.array(colour, float)
    a = c * (1.12 - .72 * d ** 1.6) + 38 * (1 - d) ** 2
    body = Image.fromarray(np.clip(a, 0, 255).astype('uint8'), 'RGB').convert('RGBA')
    body.putalpha(ball)
    im.alpha_composite(body)
    im.alpha_composite(flat(Pen(w, h).oval(5.6, 4.9, 2.5, 1.9).m.filter(ImageFilter.GaussianBlur(.5 * K)).point(lambda v: int(v * .9)), (255, 255, 255)))
    return im.resize((w, h), Image.LANCZOS)


def dot():
    n = 26
    im = Image.new('RGBA', (n * K, n * K))
    im.alpha_composite(flat(Pen(n).oval(13, 14, 9).m.filter(ImageFilter.GaussianBlur(1.3 * K)).point(lambda v: int(v * .5))))
    im.alpha_composite(flat(Pen(n).oval(13, 13, 9).m, (255, 255, 255)))
    b = slope(im.size, [(0, (120, 185, 255)), (.25, (110, 178, 252)), (.5, (38, 122, 236)), (.8, (24, 98, 216)), (1, (90, 170, 255))]).convert('RGBA')
    b.putalpha(Pen(n).oval(13, 13, 7).m)
    im.alpha_composite(b)
    im.alpha_composite(flat(Pen(n).oval(13, 9.6, 4.6, 2.6).m.filter(ImageFilter.GaussianBlur(.4 * K)).point(lambda v: int(v * .45)), (255, 255, 255)))
    return im.resize((n, n), Image.LANCZOS)


def accuracy():
    n = 240
    a = Pen(n).oval(120, 120, 119).m.point(lambda v: int(v * .16))
    edge = Pen(n).oval(120, 120, 119).oval(120, 120, 117.6, fill=0).m.point(lambda v: int(v * .55))
    im = flat(a, (40, 120, 235))
    im.alpha_composite(flat(edge, (40, 120, 235)))
    return im.resize((n, n), Image.LANCZOS)


def icon():
    """a sheet of map with a crossing, water, a park, and a pin in it"""
    n = 57
    im = Image.new('RGB', (n * K, n * K), (236, 230, 214))
    def put(c, p, soft=0):
        im.paste(c, (0, 0), p.m.filter(ImageFilter.GaussianBlur(soft * K)) if soft else p.m)
    put((158, 198, 236), Pen(n).poly((0, 0), (22, 0), (15, 9), (12, 20), (0, 27)))
    put((178, 214, 142), Pen(n).poly((34, 57), (38, 40), (57, 33), (57, 57)))
    put((222, 212, 190), Pen(n).rect(4, 38, 14, 48).rect(42, 5, 53, 14).rect(22, 45, 30, 53))
    for a, b, c, wide in (((-3, 33), (60, 21), (214, 170, 70), 9.4), ((26, -3), (31, 60), (190, 184, 172), 7)):
        put(c, Pen(n).line(a, b, w=wide, end=False))
    put((255, 255, 255), Pen(n).line((26, -3), (31, 60), w=5.4, end=False))
    put((255, 214, 92), Pen(n).line((-3, 33), (60, 21), w=7.4, end=False))
    put((255, 255, 255), Pen(n).line((-3, 52), (16, 42), (29, 38), w=3, end=False).line((44, -3), (47, 25), w=3, end=False))
    put((40, 34, 28), Pen(n).poly((37, 43), (50, 27), (51.5, 29.5)), 1.2)
    put((92, 94, 100), Pen(n).poly((35.7, 24), (38.3, 24), (37.3, 45), (36.7, 45)))
    y, x = np.mgrid[0:n * K, 0:n * K] / K
    d = np.clip(np.hypot(x - 32.8, y - 12.2) / 17, 0, 1)[..., None]
    a = np.array((232, 40, 34), float) * (1.12 - .72 * d ** 1.6) + 40 * (1 - d) ** 2
    im.paste(Image.fromarray(np.clip(a, 0, 255).astype('uint8'), 'RGB'), (0, 0), Pen(n).oval(37, 17, 10.6).m)
    put((255, 255, 255), Pen(n).oval(33.4, 12.4, 3.5, 2.6), .7)
    shine = Pen(n).oval(28.5, -22, 62, 49).m.point(lambda v: int(v * .2))       # the gloss of that time
    im.paste((255, 255, 255), (0, 0), shine)
    edge = Pen(n).rect(0, 0, 57, 57, 10).rect(.7, .9, 56.3, 56.6, 9.4, fill=0).m.point(lambda v: int(v * .4))
    im.paste((60, 50, 40), (0, 0), edge)
    return im


def tile(im, s):
    """57 -> 59 x 60: iOS takes the icon of an app in /Applications as it is, corners and shadow are drawn here (youtube\\tools\\draw_art.py)"""
    r = im.resize((57 * s, 57 * s), Image.LANCZOS).convert('RGBA')
    r.putalpha(Pen(57).rect(0, 0, 57, 57, 10).small(s))
    out = Image.new('RGBA', (59 * s, 60 * s))
    dark = Image.new('L', out.size)
    dark.paste(r.getchannel('A'), (s, 2 * s))
    out.putalpha(dark.filter(ImageFilter.GaussianBlur(.8 * s)).point(lambda v: int(v * .45)))
    out.alpha_composite(r, (s, 0))
    return out


def sign():
    w, h = 310, 72
    im = Image.new('RGBA', (w * 4, h * 4))
    def rr(a, r):
        m = Image.new('L', im.size)
        ImageDraw.Draw(m).rounded_rectangle([a * 4, a * 4, (w - a) * 4 - 1, (h - a) * 4 - 1], r * 4, fill=255)
        return m
    im.paste((255, 255, 255, 255), (0, 0), rr(0, 9))
    im.paste(slope(im.size, [(0, (62, 150, 84)), (.48, (24, 116, 52)), (.5, (12, 102, 40)), (1, (10, 90, 36))]).convert('RGBA'), (0, 0), rr(2, 7))
    return im.resize((w, h), Image.LANCZOS)


def main():
    for name, p in (('Locate', arrow_locate()), ('List', listing()), ('Page', page()), ('Ways', ways()), ('By-car', car()), ('By-foot', foot()), ('By-bike', bike())):
        save(name, flat(p.small(), (255, 255, 255)))
    save('Swap', flat(swap().small(), (70, 86, 110)))
    for k, m in steps().items():
        save('Step-' + k, flat(m.resize((44, 44), Image.LANCZOS), (255, 255, 255)))
        save('Small-Step-' + k, flat(m.resize((28, 28), Image.LANCZOS), (30, 110, 56)))
    save('Back', flat(Pen(14, 20).poly((12, 3), (12, 17), (3, 10)).small(), (255, 255, 255)))
    save('Next', flat(Pen(14, 20).poly((2, 3), (2, 17), (11, 10)).small(), (255, 255, 255)))
    for n, plus in (('in', True), ('out', False)):
        im = flat(Pen(34).rect(1, 2, 33, 34, 6).m.filter(ImageFilter.GaussianBlur(.8 * K)).point(lambda v: int(v * .5)))
        im.alpha_composite(flat(Pen(34).rect(1, 1, 33, 33, 6).m, (118, 126, 138)))
        f = slope(im.size, [(0, (255, 255, 255)), (1, (222, 226, 232))]).convert('RGBA')
        f.putalpha(Pen(34).rect(2, 2, 32, 32, 5).m)
        im.alpha_composite(f)
        p = Pen(34).rect(9, 15.5, 25, 18.5)
        if plus:
            p.rect(15.5, 9, 18.5, 25)
        im.alpha_composite(flat(p.m, (70, 86, 110)))
        save('Zoom-' + n, im.resize((34, 34), Image.LANCZOS))
    save('Sign', sign())
    save('Ask', slope((4, 84), [(0, (200, 208, 219)), (.02, (188, 198, 211)), (.98, (160, 173, 191)), (.99, (90, 102, 122)), (1, (90, 102, 122))]))
    save('Curl', slope((320, 20), [(0, (250, 250, 250, 255)), (.35, (225, 225, 226, 255)), (.55, (150, 150, 152, 255)), (.6, (0, 0, 0, 110)), (1, (0, 0, 0, 0))]))
    for n, c in (('red', (232, 38, 32)), ('green', (52, 178, 52)), ('purple', (150, 62, 206))):
        save('Pin-' + n, pin(c))
    save('Dot', dot())
    save('Accuracy', accuracy())
    save('Row-pin', flat(Pen(22, 22).oval(11, 8, 6).poly((5.6, 11), (16.4, 11), (11, 21)).oval(11, 8, 2.3, fill=0).small(), (120, 126, 138)))
    save('Row-here', flat(arrow_locate().m.resize((22, 22), Image.LANCZOS), (30, 110, 230)))
    p = Pen(22, 22).oval(9, 9, 7).oval(9, 9, 5, fill=0).line((14, 14), (19.4, 19.4), w=2.8)
    save('Row-search', flat(p.small(), (120, 126, 138)))
    big = icon()
    save('Icon', tile(big, 1))
    save('Icon@2x', tile(big, 2))
    # what is seen until the app runs: the bars, empty, and the map's ground. Drawn as UIKit draws them, only roughly
    d = Image.new('RGB', (320, 460), (237, 235, 227))
    bar = slope((320, 44), [(0, (205, 215, 228)), (.02, (176, 192, 213)), (.5, (136, 158, 188)), (.51, (128, 151, 183)), (.98, (108, 131, 163)), (.99, (45, 54, 66)), (1, (45, 54, 66))])
    d.paste(bar, (0, 0))
    d.paste(bar, (0, 416))
    g = ImageDraw.Draw(d)
    for i in range(0, 320, 32):
        g.line([(i, 44), (i, 415)], fill=(219, 217, 207))
    for i in range(44, 416, 32):
        g.line([(0, i), (319, i)], fill=(219, 217, 207))
    save('Default', d)
    s, x, y = Image.new('RGB', (1000, 800), (128, 140, 160)), 10, 10
    for f in sorted(os.listdir(ART)):
        im = Image.open(os.path.join(ART, f)).convert('RGBA')
        k = 4 if im.width < 60 else 2 if im.width < 130 else 1
        im = im.resize((im.width * k, im.height * k), Image.NEAREST)
        if x + im.width > 990:
            x, y = 10, y + 170
        s.paste(im, (x, y), im)
        x += im.width + 12
    s.save(H + r'\out\preview.png')


main()
