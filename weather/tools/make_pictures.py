"""make_pictures.py [PREVIEW.png]   out\\pictures: Apple's small source badges with the names of the sources that are really used.
Same size, colour, transparency and place in the picture as Apple's own; only the lettering is other. Drawn from Apple's pictures in ref\\root.
  Yahoo -> Open-Meteo (weather, CC BY 4.0)     The Weather Channel, weather.com -> GeoNames (city names, CC BY 4.0)"""
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

sys.dont_write_bytecode = True
H = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(H / 'tools'))
import applepng as ap  # noqa: E402

ROOT, OUT, N = H / 'ref' / 'root', H / 'out' / 'pictures', 8
FW, APP, WEE = 'System/Library/PrivateFrameworks/Weather.framework/', 'Applications/Weather.app/', 'System/Library/WeeAppPlugins/WeatherNotifications.bundle/'
F = r'C:\Windows\Fonts\%s.ttf'


def mask(size, paint):
    m = Image.new('L', (size[0] * N, size[1] * N), 0)
    paint(ImageDraw.Draw(m))
    return m.resize(size, Image.BOX)


def words(text, font, box, grow=1.0):
    """text stretched into box = left, top, right, bottom in pixels"""
    def paint(size):
        f = ImageFont.truetype(F % font, 400)
        l, t, r, b = f.getbbox(text)
        m = Image.new('L', (r - l + 8, b - t + 8), 0)
        ImageDraw.Draw(m).text((4 - l, 4 - t), text, font=f, fill=255)
        m = m.resize((round((box[2] - box[0]) * N), round((box[3] - box[1]) * N)), Image.LANCZOS)
        big = Image.new('L', (size[0] * N, size[1] * N), 0)
        big.paste(m, (round(box[0] * N), round(box[1] * N)))
        return big.resize(size, Image.BOX)
    return paint


def flat(size, colour, m):
    im = Image.new('RGBA', size, colour + (0,))
    im.putalpha(m)
    return im


def badge(size, box):
    """a filled oval with OM cut out, where Apple had an oval with Y"""
    l, t, r, b = box
    oval = mask(size, lambda d: d.ellipse([l * N, t * N, r * N - 1, b * N - 1], fill=255))
    w, h = r - l, b - t
    return ImageChops.subtract(oval, words('OM', 'arialbd', (l + w * .17, t + h * .27, r - w * .17, b - h * .25))(size))


made = {}
powered = ap.load((ROOT / FW / 'TwoButton_Yahoo.png').read_bytes())
new = powered.copy()
new.paste((255, 255, 255, 0), (0, 14, 101, 48))
new.alpha_composite(flat(new.size, (255, 255, 255), words('Open-Meteo', 'segoeuib', (2, 19, 99, 37))(new.size)))
made[FW + 'TwoButton_Yahoo.png'] = new

old = ap.load((ROOT / FW / 'TwoButton_TWC.png').read_bytes())
square = mask(old.size, lambda d: d.rectangle([10 * N, 0, 46 * N - 1, 36 * N - 1], fill=255))
for text, box in (('City', (12, 5, 26, 14)), ('names', (12, 16, 38, 23)), ('from', (12, 25, 32, 32))):
    square = ImageChops.subtract(square, words(text, 'segoeuib', box)(old.size))
square = ImageChops.lighter(square, words('GeoNames', 'segoeuib', (1, 39, 55, 47))(old.size))
made[FW + 'TwoButton_TWC.png'] = geo = flat(old.size, (255, 255, 255), square)

both = Image.new('RGBA', (159, 48), (255, 255, 255, 0))
both.alpha_composite(geo, (0, 0))
both.alpha_composite(new, (58, 0))
made[APP + 'yahoo.png'] = both

for name, box in ((FW + 'styled_yahoo_button.png', (1, 2, 31, 18)), (APP + 'new-yahoo.png', (0, 0, 29, 16)), (WEE + 'wee_app_y_logo.png', (0, 0, 20, 12))):
    old = ap.load((ROOT / name).read_bytes())
    px = [p for p in old.getdata() if p[3]]
    top = sorted(px, key=lambda p: p[3])[-len(px) // 3:]                      # Apple's colour and strength
    colour, a = tuple(sorted(p[i] for p in top)[len(top) // 2] for i in range(3)), sorted(p[3] for p in top)[len(top) // 2]
    made[name] = flat(old.size, colour, badge(old.size, box).point(lambda v, a=a: v * a // 255))
    print(name, 'colour', colour, 'alpha', a)

old = ap.load((ROOT / WEE / 'wee_app_y_Glow.png').read_bytes())                # shown behind the badge while it is touched
glow = mask(old.size, lambda d: d.ellipse([11 * N, 10 * N, 31 * N - 1, 22 * N - 1], fill=255)).filter(ImageFilter.GaussianBlur(3)).point(lambda v: min(255, v * 5 // 4))
made[WEE + 'wee_app_y_Glow.png'] = flat(old.size, (255, 255, 255), ImageChops.subtract(glow, words('OM', 'arialbd', (14.4, 13.2, 27.6, 19))(old.size)))

sheet = Image.new('RGBA', (1300, 1160), (60, 100, 160, 255))
y = 5
for name, im in made.items():
    was = (ROOT / name).read_bytes()
    old, new = ap.load(was), ap.save(im)
    assert im.size == old.size and ap.load(new).size == im.size and len(new) <= 8192
    p = OUT / name
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(new)
    for x, q in ((5, old), (655, ap.load(new))):
        sheet.alpha_composite(q.resize((q.width * 4, q.height * 4), 0), (x, y))
    y += old.height * 4 + 8
if len(sys.argv) > 1:
    sheet.crop((0, 0, 1300, y)).save(sys.argv[1])
print(len(made), 'pictures')
