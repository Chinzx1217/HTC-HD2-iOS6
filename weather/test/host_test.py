"""host_test.py [--record]   the real program, built for the PC, against a server on 127.0.0.1 that plays recorded answers.
--record asks open-meteo.com once for everything that is not recorded yet (big cities only) and keeps it in test\\recorded.
The XML goes through a copy of the rules that Weather.framework's own parser has. Idle priority."""
import ctypes
import http.server
import json
import os
import re
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path
from urllib.parse import quote

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.stdout.reconfigure(encoding='utf-8')
H = Path(__file__).resolve().parents[1]
BOX = H / 'test' / 'recorded'
BOX.mkdir(exist_ok=True)
MSYS = Path(r'E:\Tools\msys64\usr\bin')
EXE = H / 'out' / 'host-leo-weather.exe'
RECORD = '--record' in sys.argv
env = dict(os.environ, PATH=str(MSYS) + ';' + os.environ['PATH'])
posix = lambda p: '/' + p.drive[0].lower() + p.as_posix()[2:]
r = subprocess.run([str(MSYS / 'gcc.exe'), '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Wshadow', '-DLEO_TEST_PORT', "-DLEO_CITIES=\"%s\"" % posix(H / 'out' / 'leo-weather-cities.bin'),
                    '-o', posix(EXE), posix(H / 'src' / 'core.c'), posix(H / 'src' / 'main.c'), '-lm'], env=env, capture_output=True, text=True)
print(r.stdout + r.stderr, end='')
if r.returncode:
    sys.exit('does not compile')

mode, asked = 'good', []


def recorded(host, path):
    f = BOX / (re.sub(r'[^\w=.,-]+', '_', host.split('.')[0] + path)[:60] + '_%08x.json' % __import__('zlib').crc32((host + path).encode()))
    if not f.exists():
        if not RECORD:
            print('NOT RECORDED', host, path)
            return 500, b'{"error":true}'
        assert host.endswith('.open-meteo.com')
        try:
            with urllib.request.urlopen(urllib.request.Request('http://%s%s' % (host, path), headers={'User-Agent': 'leo-weather/1.0'}), timeout=20) as a:
                got = a.status, a.read()
        except urllib.error.HTTPError as e:
            got = e.code, e.read()
        f.write_bytes(b'%d\n' % got[0] + got[1])
        time.sleep(0.3)
    status, body = f.read_bytes().split(b'\n', 1)
    return int(status), body


class Play(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def do_GET(self):
        asked.append((self.headers['Host'], self.path, dict(self.headers)))
        weather = self.path.startswith('/v1/forecast')
        status, body = recorded(self.headers['Host'], self.path)
        cut = False
        if weather:
            if mode == '429':
                status, body = 429, b'{"error":true,"reason":"Too many"}'
            elif mode == '500 html':
                status, body = 502, b'<html>bad gateway</html>'
            elif mode == 'empty':
                body = b''
            elif mode == 'half json':
                body = body[:len(body) // 2]
            elif mode == 'cut off':
                cut = True
            elif mode == 'hang up':
                self.close_connection = True
                return
            elif mode == 'login page':
                body = b'<html><script>location="http://hotel/"</script></html>'
            elif mode == 'nulls':
                j = json.loads(body)
                first = j[0] if isinstance(j, list) else j
                first['daily']['temperature_2m_max'][3] = None
                body = json.dumps(j).encode()
            elif mode == 'no rain chance':
                j = json.loads(body)
                for c in j if isinstance(j, list) else [j]:
                    c['daily']['precipitation_probability_max'] = [None] * 6
                    c['hourly']['precipitation_probability'] = [None] * 13
                body = json.dumps(j).encode()
            elif mode == '23 h':
                j = json.loads(body)
                for c in j if isinstance(j, list) else [j]:
                    c['current']['time'] = '2026-12-24T23:45'
                    c['hourly']['time'] = ['2026-12-24T23:00'] + ['2026-12-25T%02d:00' % h for h in range(12)]
                body = json.dumps(j).encode()
            elif mode == 'deep':
                body = b'[' * 5000
            elif mode == 'few days':
                j = json.loads(body)
                for c in j if isinstance(j, list) else [j]:
                    c['daily']['time'] = c['daily']['time'][:4]
                body = json.dumps(j).encode()
        self.send_response(status)
        if mode == 'chunked' or mode == 'close':
            if mode == 'close':
                self.close_connection = True
                self.end_headers()
                self.wfile.write(body)
                return
            self.send_header('Transfer-Encoding', 'chunked')
            self.end_headers()
            for i in range(0, len(body), 777):
                part = body[i:i + 777]
                self.wfile.write(b'%x\r\n' % len(part) + part + b'\r\n')
                self.wfile.flush()
            self.wfile.write(b'0\r\n\r\n')
            return
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body[:len(body) // 2] if cut else body)
        self.close_connection |= cut


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Play)
server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()


def ask(yql, port=None, raw=None):
    """-> (body or None when closed without an answer, seconds)"""
    q = raw if raw is not None else ('GET /v1/yql?q=%s&env=store%%3A%%2F%%2Fx&crossProduct=optimized&oauth_nonce=1 HTTP/1.1\r\nHost: 127.0.0.1:8021\r\nUser-Agent: Apple iPhone\r\n\r\n' % quote(yql, safe='')).encode()
    t = time.time()
    p = subprocess.run([str(EXE)], input=q, capture_output=True, env=dict(env, LEO_TEST_PORT=str(port or server.server_address[1])), timeout=55)
    t = time.time() - t
    if not p.stdout:
        return None, t
    head, body = p.stdout.split(b'\r\n\r\n', 1)
    assert head.startswith(b'HTTP/1.1 200 OK') and int(re.search(rb'Content-Length: (\d+)', head)[1]) == len(body), head
    return body, t


HHMM = re.compile(r'^\d\d:\d\d$')


def weather(body):
    """what the app keeps, by Apple's rules; {} = "Update failed" """
    root = ET.fromstring(body)
    assert root.tag == 'query'
    results = root.find('results')
    if results is None or not len(results):
        return {}
    assert root.find('meta/first/weather/units').get('tempUnits') == 'C' and root.find('meta/second/weather') is not None
    first, second = results.findall('results')
    out = {}
    for l in first.findall('location'):
        c = l.find('currently')
        assert HHMM.match(c.get('time24')) and HHMM.match(c.get('sunrise24')) and HHMM.match(c.get('sunset24')) and re.match(r'^GMT[+-]\d+$', c.get('timezone')), ET.tostring(c)
        days = [(int(d.get('dayOfWeek')), int(d.find('temp').get('high')), int(d.find('temp').get('low')), int(d.find('condition').get('code'))) for d in l.find('forecast')]
        assert len(days) == 6 and all(1 <= d[0] <= 7 and d[1] >= d[2] for d in days) and all(b[0] == a[0] % 7 + 1 for a, b in zip(days, days[1:])), days
        assert 0 <= int(c.get('moonphase')) < 8 and 0 <= int(c.get('moonfacevisible')) <= 100
        out[l.get('woeid')] = dict(name=l.get('city'), temp=int(c.get('temp')), time=c.get('time24'), zone=c.get('timezone'), sun=(c.get('sunrise24'), c.get('sunset24')),
                                   code=int(c.find('condition').get('code')), days=days, at=(l.get('latitude'), l.get('longitude')), moon=(c.get('moonphase'), c.get('moonfacevisible')))
    for l in second.findall('location'):
        h = [(x.get('time24'), int(x.find('condition').get('code')), int(x.find('condition').get('temp')), int(x.find('condition').get('poP'))) for x in l.find('hourlyforecast')]
        assert len(h) == 12 and all(HHMM.match(x[0]) for x in h)
        out[l.get('woeid')]['hours'] = h
    assert all('hours' in x for x in out.values())
    return out


def towns(body):
    return [(l.get('city'), l.get('stateAbbr') if l.get('countryAbbr') == 'US' else l.get('country'), l.get('woeid')) for l in ET.fromstring(body).find('results')]


def cities(*woeids, lang='en-US'):
    w = ' or '.join('woeid=%s' % x for x in woeids)
    return ("select * from yql.query.multi where queries=\"select * from partner.weather.forecasts where (%s) and lang='%s' and unit='c'; "
            "select woeid,hourlyforecast from partner.weather.forecasts where (%s) and lang='%s' and unit='c'\"" % (w, lang, w, lang))


def local(lat, lon, lang='en-US'):
    return "select * from yql.query.multi where queries=\"select * from partner.weather.forecasts where (lat=%f and lon=%f) and lang='%s' and unit='c'\"" % (lat, lon, lang)


def find(name, lang='en-US'):
    return "select city, country, countryAbbr, state, stateAbbr, locationID, woeid from partner.weather.locations where query=\"%s\" and lang='%s'" % (name, lang)


bad = 0


def check(what, ok, more=''):
    global bad
    bad += not ok
    print('ok  ' if ok else 'BAD ', what, more)


TOKYO, NEWYORK, CUPERTINO, OSLO = '1118370', '2459115', '2388327', str(10**9 + 3133895)      # the last: Tromso, polar night
one = weather(ask(cities(TOKYO))[0])
check('one city', list(one) == [TOKYO] and one[TOKYO]['zone'] == 'GMT+9' and one[TOKYO]['name'] == 'Tokyo', one)
many = weather(ask(cities(TOKYO, NEWYORK, CUPERTINO, OSLO))[0])
check('four cities, one question for the weather', list(many) == [TOKYO, NEWYORK, CUPERTINO, OSLO] and sum(a[1].startswith('/v1/forecast') for a in asked[-5:]) == 1,
      {k: (v['name'], v['time'], v['zone'], v['temp'], v['code'], v['sun']) for k, v in many.items()})
check('polar night', many[OSLO]['sun'] == ('00:00', '00:00'))
check('Chinese names', weather(ask(cities(TOKYO, NEWYORK, lang='zh-Hans'))[0])[TOKYO]['name'] in ('东京', '東京', '东京都'), '')
paris = weather(ask(local(48.8566, 2.3522))[0])
check('where the phone is', len(paris) == 1 and list(paris.values())[0]['name'] == 'Paris', paris)
check('only two decimals leave the phone', all('48.8566' not in a[1] and '2.3522' not in a[1] for a in asked) and any('latitude=48.86&' in a[1] for a in asked))
check('nothing else leaves the phone', all(set(a[2]) == {'Host', 'User-Agent', 'Accept'} for a in asked))
check('unknown number: no invented weather', weather(ask(cities('4711'))[0]) == {})
check('unknown beside a known one', list(weather(ask(cities('4711', TOKYO))[0])) == [TOKYO])
for name, want in (('Paris', 'France'), ('Springfield', 'IL'), ('London', 'United Kingdom'), ('São Paulo', 'Brazil')):
    got = towns(ask(find(name))[0])
    check('search ' + name, any(want == g[1] for g in got) and len({g[2] for g in got}) == len(got), got[:4])
for name, want in (('东京', '1001850147'), ('台北', '1001668341'), ('纽约', '1005128581'), ('檳城', '1001735106')):
    got = towns(ask(find(name, 'zh-Hans'))[0])
    check('search ' + name, bool(got) and got[0][2] == want, got[:3])
check('search nonsense', towns(ask(find('qqxxzzqq'))[0]) == [])
check('search with quotes and signs', towns(ask(find('a"b<c>&\'%'))[0]) is not None)
check('search for nothing', towns(ask(find(''))[0]) == [])
check('search with 300 letters', ask(find('x' * 300))[0] is not None)
for mode in ('chunked', 'close', 'no rain chance'):
    check(mode, list(weather(ask(cities(TOKYO, NEWYORK))[0])) == [TOKYO, NEWYORK])
mode = '23 h'
x = weather(ask(cities(TOKYO, NEWYORK))[0])
check(mode, x[TOKYO]['hours'][0][0] == '23:00', x[TOKYO]['hours'][:2])
mode = 'nulls'
check('a missing value: only that city is left out', list(weather(ask(cities(TOKYO, NEWYORK))[0])) == [NEWYORK])
for mode in ('429', '500 html', 'empty', 'half json', 'login page', 'deep', 'few days'):
    check(mode + ': update failed, nothing invented', weather(ask(cities(TOKYO, NEWYORK))[0]) == {})
for mode in ('cut off', 'hang up'):
    a, t = ask(cities(TOKYO, NEWYORK))
    check(mode + ': closed like a network error', a is None, '%.1f s' % t)
mode = 'good'
a, t = ask(cities(TOKYO), port=9)
check('no network: closed after the wait', a is None and 18 < t < 30, '%.1f s' % t)
for raw in (b'', b'POST / HTTP/1.1\r\n\r\n', b'GET / HTTP/1.1\r\n\r\n', b'GET /v1/yql?q=%zz%0 HTTP/1.1\r\n\r\n', b'GET /v1/yql?env=1 HTTP/1.1\r\n\r\n', b'\xff\0\r\n\r\n', b'GET /?' + b'A' * 70000):
    check('odd request %r' % raw[:30], ask('', raw=raw)[0] is None)
print('PASS' if not bad else '%d BAD' % bad)
sys.exit(bool(bad))
