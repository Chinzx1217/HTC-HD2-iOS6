"""make_cities.py   out\\leo-weather-cities.bin from GeoNames' cities15000.zip (www.geonames.org, licence CC BY 4.0) and the phone's own city lists.
  cities   towns above 15000 people, for the name of the place where the phone is
  woeids   Yahoo's numbers of the cities that iOS 6 brings along -> GeoNames' numbers, so that they go on working
  aliases  names in Chinese and Japanese writing (and Korean) -> GeoNames' numbers, for the search
The files of the phone were copied out by ref\\peek2.py. Nothing is asked of a server. Idle priority."""
import ctypes
import io
import math
import plistlib
import re
import sqlite3
import struct
import sys
import zipfile
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.stdout.reconfigure(encoding='utf-8')
H = Path(__file__).resolve().parents[1]
ROOT = H / 'ref' / 'root'
APP = ROOT / 'Applications' / 'Weather.app'
SUPPORT = ROOT / 'System' / 'Library' / 'PrivateFrameworks' / 'AppSupport.framework'

towns = []
with zipfile.ZipFile(H / 'geonames' / 'cities15000.zip') as z:
    assert z.testzip() is None
    for line in io.TextIOWrapper(z.open('cities15000.txt'), encoding='utf-8'):
        f = line.rstrip('\n').split('\t')
        assert len(f) == 19
        towns.append(dict(id=int(f[0]), names={f[1], f[2], *f[3].split(',')} - {''}, name=f[1], lat=float(f[4]), lon=float(f[5]), kind=f[7], land=f[8], people=int(f[14])))
by = {t['id']: t for t in towns}
print(len(towns), 'towns')


def km(a, b, c, d):
    x = math.radians(d - b + (360 if d - b < -180 else -360 if d - b > 180 else 0)) * math.cos(math.radians((a + c) / 2))
    return math.hypot(x, math.radians(c - a)) * 6371


def plain(s):
    return re.sub(r'[^\w]', '', s.lower())


# Yahoo's numbers
wanted = {}                                                                  # woeid -> [names], lat, lon
db = sqlite3.connect('file:%s?mode=ro' % (SUPPORT / 'CityInfo.db').as_posix(), uri=True)
for name, code, lat, lon in db.execute('select name,yahoocode,latitude,longitude from cities'):
    if code and '|' in code:
        w = wanted.setdefault(int(code.split('|')[1]), dict(names=set(), at=(lat, lon)))
        w['names'].add(name)
for where, rows in plistlib.loads((APP / 'DefaultCities.plist').read_bytes()).items():
    for r in rows:
        w = wanted.setdefault(int(r['CityID'].split('|')[1]), dict(names=set(), at=None))
        w['land'] = where.split('_')[-1]
        w['names'].add(r['CityName'])
# the ones written into Weather.framework itself
for code, name, at in ((12797509, 'Cupertino', (37.32, -122.03)), (2388327, 'Cupertino', (37.32, -122.03)), (1113469, 'Okinawa', (26.33, 127.8)),
                       (8676, 'Edmonton', (53.55, -113.47)), (2502265, 'Sunnyvale', (37.37, -122.04)), (1118370, 'Tokyo', (35.69, 139.69)),
                       (2459115, 'New York', (40.71, -74.01))):
    w = wanted.setdefault(code, dict(names=set(), at=at))
    w['names'].add(name)
    w['at'] = w['at'] or at
called = {}
for t in towns:
    for n in t['names']:
        called.setdefault(plain(n), []).append(t['id'])
woeids, lost = {}, []
for code, w in wanted.items():
    if w['names'] == {'UTC'}:                                                # a clock, not a place
        continue
    names = {plain(n.split(',')[0]) for n in w['names']}
    same = [by[i] for i in sorted({i for n in names for i in called.get(n, ())})]
    if w['at']:
        near = sorted((km(*w['at'], t['lat'], t['lon']) / (1 + math.log10(1 + t['people'])), t['id']) for t in same if km(*w['at'], t['lat'], t['lon']) < 90)
        pick = near[0][1] if near else None
        big = [t for t in same if t['people'] > 50000]
        if pick is None and big:                                             # some places are wrong in Apple's list
            pick = max(big, key=lambda t: t['people'])['id']
            print('  by name: %s -> %s %s' % (sorted(w['names']), by[pick]['name'], by[pick]['land']))
        if pick is None:                                                     # another spelling, or too small for the list: the town beside it
            d, i = min((km(*w['at'], t['lat'], t['lon']), t['id']) for t in towns)
            pick = i if d < 40 else None
            print('  by place: %s -> %s (%.0f km)' % (sorted(w['names']), by[i]['name'], d), '' if pick else 'TOO FAR')
    else:
        same = [t for t in same if t['land'] == w['land']] or same
        pick = max(same, key=lambda t: t['people'])['id'] if same else None
        print('  by name: %s -> %s %s' % (sorted(w['names']), pick and by[pick]['name'], pick and by[pick]['land']))
    if pick:
        woeids[code] = pick
    else:
        lost.append((code, sorted(w['names']), w['at']))
print(len(woeids), 'of', len(wanted), "of Yahoo's numbers known; not known:", lost)

# names for the search
east = re.compile(r'^[\u3005\u3040-\u30ff\u3400-\u9fff\uac00-\ud7af\u30fb\u00b7]+$')
aliases = {}
for t in towns:
    if t['kind'] == 'PPLX':
        continue
    for n in t['names']:
        if east.match(n) and len(n) > 1:
            for x in {n, n[:-1] if n[-1] in '市縣县' and len(n) > 2 else n, n.replace('臺', '台')}:
                aliases.setdefault(x, set()).add(t['id'])
# common names that GeoNames' list has only in the other writing or not at all; these come first
first = {}
for line in (H / 'tools' / 'more_names.txt').read_text(encoding='utf-8').splitlines():
    land, latin, names = line.split('|')
    found = [t for t in towns if t['land'] == land and latin in t['names']]
    if not found:
        print('  more_names: no', latin)
        continue
    for n in names.split():
        first[n] = max(found, key=lambda t: t['people'])['id']
        aliases.setdefault(n, set()).add(first[n])
rows, heap = [], bytearray()
for n in sorted(aliases, key=lambda s: s.encode()):
    at = len(heap)
    heap += n.encode() + b'\0'
    rows += [(at, i) for i in sorted(aliases[n], key=lambda i: (first.get(n) != i, -by[i]['people']))[:4]]

# where the phone is: a quarter inside a big city (Paris 04 Hotel-de-Ville) must not take the city's place
cells = {}
for t in towns:
    if t['people'] > 200000 and t['kind'] != 'PPLX':
        cells.setdefault((round(t['lat']), round(t['lon'])), []).append(t)


def quarter(t):
    for a in (-1, 0, 1):
        for b in (-1, 0, 1):
            for c in cells.get((round(t['lat']) + a, round(t['lon']) + b), ()):
                if c['people'] > 3 * t['people'] and km(c['lat'], c['lon'], t['lat'], t['lon']) < min(10, 6 * math.sqrt(c['people'] / 2e6)):
                    return True


places = sorted((t for t in towns if t['kind'] != 'PPLX' and not quarter(t)), key=lambda t: t['id'])
out = b'LWC1' + struct.pack('<4I', len(places), len(woeids), len(rows), len(heap))
out += b''.join(struct.pack('<Ihh', t['id'], round(t['lat'] * 100), round(t['lon'] * 100)) for t in places)
out += b''.join(struct.pack('<II', *x) for x in sorted(woeids.items())) + b''.join(struct.pack('<II', *x) for x in rows) + heap
(H / 'out' / 'leo-weather-cities.bin').write_bytes(out)
print('%d towns, %d numbers, %d names, %d bytes' % (len(places), len(woeids), len(rows), len(out)))
for n in ('东京', '東京', '台北', '纽约', '槟城', '吉隆坡', '香港', '大阪', '伦敦'):
    print(n, [(by[i]['name'], by[i]['land']) for at, i in rows if heap[at:heap.index(0, at)] == n.encode()])
default = {int(r['CityID'].split('|')[1]) for x in plistlib.loads((APP / 'DefaultCities.plist').read_bytes()).values() for r in x}
print("of Weather.app's own default cities missing:", default - set(woeids) or 'none')
