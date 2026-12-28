"""make.py [PREVIEW.png]   yahoo\\out: the pictures of Weather, as near to iOS 6 as they can be (owner's wish of 28 Dec 2026).
In front and in Notification Centre: Apple's own pictures, unchanged, out of weather\\ref\\root (private, never into github).
On the back: Yahoo!'s logo where Apple had it, without "powered by:", and below it the true source, "Weather data: Open-Meteo.com" (CC BY 4.0 asks for it).
Beside it "City names from GeoNames" as since 24 Dec. yahoo.png is used by nothing on an iPhone (no name of it in the program): Apple's again."""
import hashlib
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.dont_write_bytecode = True
H = Path(__file__).resolve().parent
WE = H.parent
sys.path.insert(0, str(WE / 'tools'))
import applepng as ap  # noqa: E402

ROOT, OUR, OUT = WE / 'ref/root', WE / 'out/pictures', H / 'out'
FW, APP, WEE = 'System/Library/PrivateFrameworks/Weather.framework/', 'Applications/Weather.app/', 'System/Library/WeeAppPlugins/WeatherNotifications.bundle/'
apple = [FW + 'styled_yahoo_button.png', APP + 'new-yahoo.png', APP + 'yahoo.png', WEE + 'wee_app_y_logo.png', WEE + 'wee_app_y_Glow.png']
made = {n: (ROOT / n).read_bytes() for n in apple}

old = ap.load((ROOT / FW / 'TwoButton_Yahoo.png').read_bytes())
new = Image.new('RGBA', old.size, (255, 255, 255, 0))
logo = old.crop((0, 16, old.width, 38))
new.paste(logo, (0, 0))
N = 8
for text, y, size in (('Weather data:', 22, 10.5), ('Open-Meteo.com', 34, 11.5)):
    f = ImageFont.truetype(r'C:\Windows\Fonts\segoeuib.ttf', round(size * N))
    l, t, r, b = f.getbbox(text)
    assert r - l <= 99 * N, (text, (r - l) / N)
    m = Image.new('L', (new.width * N, new.height * N))
    ImageDraw.Draw(m).text((3 * N - l, y * N - f.getbbox('H')[1]), text, font=f, fill=255)
    line = Image.new('RGBA', new.size, (255, 255, 255, 0))
    line.putalpha(m.resize(new.size, Image.BOX))
    new.alpha_composite(line)
made[FW + 'TwoButton_Yahoo.png'] = ap.save(new)
made[FW + 'TwoButton_TWC.png'] = (OUR / FW / 'TwoButton_TWC.png').read_bytes()

table, sheet, x = {}, Image.new('RGBA', (1300, 220), (60, 100, 160, 255)), 5
for n, b in sorted(made.items()):
    im = ap.load(b)
    assert im.size == ap.load((ROOT / n).read_bytes()).size
    p = OUT / n
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(b)
    table['/' + n] = dict(new=hashlib.sha256(b).hexdigest(), ours=hashlib.sha256((OUR / n).read_bytes()).hexdigest(), apple=hashlib.sha256((ROOT / n).read_bytes()).hexdigest())
    k = im.resize((im.width * 3, im.height * 3), 0)
    sheet.alpha_composite(k, (x, 5))
    x += k.width + 10
(H / 'FILES.json').write_text(json.dumps(table, indent=1), encoding='utf-8')
if len(sys.argv) > 1:
    sheet.save(sys.argv[1])
print(len(made), 'pictures')
