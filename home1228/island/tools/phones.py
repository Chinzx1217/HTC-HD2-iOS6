r"""phones.py: headphones 52 points beside music 64, 18 points high, eight times larger -> shots\island-phones.png"""
from pathlib import Path
exec((Path(__file__).resolve().parent / 'bar.py').read_text(encoding='utf-8').split("\ndef tall")[0].replace('Path(__file__)', "Path(r'%s')" % __file__))
def two():
    p = Pill((78, 30), 15); sign(p, 'phones', WHITE, 11, 5, 20); sign(p, 'tick', GREEN, 47, 5, 20); return p
f = ImageFont.truetype(r'C:\Windows\Fonts\arialbd.ttf', 20); o = Image.new('RGB', (1000, 330), (30, 31, 36)); d = ImageDraw.Draw(o)
for i, (n, p) in enumerate((('Music, 64 points', small(30, 'music')), ('Headphones, 52 points', two()))):
    s = on(screen(home, HOME), p, 2); x = 15 + i * 495; d.text((x, 10), n, font=f, fill='white')
    o.paste(s.crop((0, 0, 480, 60)), (x, 40)); o.paste(s.crop((160, 0, 320, 60)).resize((480, 180), Image.LANCZOS), (x, 120))
o.save(H / 'shots/island-phones.png')
