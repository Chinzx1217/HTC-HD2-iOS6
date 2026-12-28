"""server.py PORT          a map service on this PC (127.0.0.1 only), for the tests and the emulator. Nothing of it comes from the internet.
/tile/Z/X/Y.png  drawn here: colours, a grid and the numbers of the tile        /search?q=  /reverse?  /route/v1/driving/...   made-up places and ways
/plain /count /chunks /closes /hangup /go /loop /short /badchunk /noise /longhead /slow     what http_test.c needs"""
import io
import json
import math
import re
import sys
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

LOG = []


def tile(z, x, y):
    from PIL import Image, ImageDraw
    im = Image.new('RGB', (256, 256), (242, 239, 233))
    d = ImageDraw.Draw(im)
    h = (x * 7 + y * 13 + z) % 5
    d.polygon([(0, 180), (90, 140 + 10 * h), (256, 200), (256, 256), (0, 256)], (200, 224, 190))
    d.line([(0, 128), (256, 128)], (255, 255, 255), 10)
    d.line([(128, 0), (128, 256)], (252, 214, 120), 12)
    d.line([(0, 0), (256, 256)], (255, 255, 255), 5)
    d.rectangle((0, 0, 255, 255), outline=(170, 170, 200))
    d.text((8, 8), '%d / %d / %d' % (z, x, y), (60, 60, 60))
    b = io.BytesIO()
    im.quantize(64).save(b, 'PNG')
    return b.getvalue()


def poly(points):
    out, was = '', [0, 0]
    for p in points:
        for i in (0, 1):
            v = round(p[i] * 1e5)
            n, was[i] = v - was[i], v
            n = ~(n << 1) if n < 0 else n << 1
            while n >= 32:
                out += chr((n & 31 | 32) + 63)
                n >>= 5
            out += chr(n + 63)
    return out


def place(name, lat, lon, **more):
    return {'type': 'Feature', 'geometry': {'type': 'Point', 'coordinates': [lon, lat]},
            'properties': dict(name=name, street='Test Street', housenumber='1', city='Berlin', country='Germany', postcode='10117', **more)}


def route(a, b):
    mid = [a[0], b[1]]
    s1 = [[a[0], a[1] + (b[1] - a[1]) * i / 40 + 0] for i in range(41)]
    s2 = [[a[0] + (b[0] - a[0]) * i / 40, b[1]] for i in range(41)]

    def far(p, q):
        return math.hypot((p[0] - q[0]) * 111320, (p[1] - q[1]) * 111320 * math.cos(math.radians(p[0])))

    def step(line, name, kind, turn=None):
        m = {'type': kind, 'location': line[0][::-1], 'bearing_after': 90, 'bearing_before': 0}
        if turn:
            m['modifier'] = turn
        n = far(line[0], line[-1])
        return {'geometry': poly(line), 'maneuver': m, 'name': name, 'distance': n, 'duration': n / 9, 'mode': 'driving', 'driving_side': 'right', 'intersections': []}
    steps = [step(s1, 'First Avenue', 'depart'), step(s2, 'Second Street', 'turn', 'left'), step([b, b], '', 'arrive')]
    n = far(a, mid) + far(mid, b)
    return {'code': 'Ok', 'waypoints': [], 'routes': [{'legs': [{'steps': steps, 'summary': 'First Avenue', 'distance': n, 'duration': n / 9}], 'distance': n, 'duration': n / 9}]}


class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    asked = 0

    def log_message(self, *a):
        LOG.append(self.path)
        print(time.strftime('%H:%M:%S'), self.client_address[1], self.path[:120], self.headers.get('User-Agent'), flush=True)

    def give(self, data, kind='text/plain', status=200, **head):
        self.send_response(status)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        for k, v in head.items():
            self.send_header(k.replace('_', '-'), v)
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.asked += 1
        u = urllib.parse.urlsplit(self.path)
        q = dict(urllib.parse.parse_qsl(u.query))
        m = re.match(r'/tile/(\d+)/(\d+)/(\d+)\.png$', u.path)
        if m:
            z, x, y = map(int, m.groups())
            if not (z <= 19 and x < 1 << z and y < 1 << z):
                return self.give(b'no such tile', status=404)
            e = '"t%d-%d-%d"' % (z, x, y)
            if self.headers.get('If-None-Match') == e:
                self.send_response(304)
                self.send_header('Cache-Control', 'max-age=600')
                return self.end_headers()
            return self.give(tile(z, x, y), 'image/png', Cache_Control='max-age=600', ETag=e)
        if u.path == '/search':
            lat, lon = float(q.get('lat', 52.5)), float(q.get('lon', 13.4))
            there = [] if 'nothing' in q['q'] else [place('%s %d' % (q['q'], i + 1), lat + 0.004 * i, lon + 0.006 * (i % 3), osm_value='cafe') for i in range(4)]
            return self.give(json.dumps({'type': 'FeatureCollection', 'features': there}).encode(), 'application/json')
        if u.path == '/reverse':
            return self.give(json.dumps({'type': 'FeatureCollection', 'features': [place('', float(q['lat']), float(q['lon']))]}).encode(), 'application/json')
        m = re.match(r'/(?:car|foot|bike)/([-\d.]+),([-\d.]+);([-\d.]+),([-\d.]+)$', u.path)
        if m:
            v = list(map(float, m.groups()))
            return self.give(json.dumps(route([v[1], v[0]], [v[3], v[2]])).encode(), 'application/json')
        p = u.path
        if p == '/plain':
            if self.headers.get('If-None-Match') == '"e1"':
                self.send_response(304)
                self.send_header('Cache-Control', 'max-age=100')
                self.send_header('Age', '10')
                return self.end_headers()
            return self.give(b'hello', Cache_Control='public, max-age=100', Age='10', ETag='"e1"')
        if p == '/count':
            return self.give(b'%d' % self.asked)
        if p == '/chunks':
            self.send_response(200)
            self.send_header('Transfer-Encoding', 'chunked')
            self.end_headers()
            for n in (1, 7, 60000, 39992):
                self.wfile.write(b'%x;note=1\r\n' % n + b'x' * n + b'\r\n')
                self.wfile.flush()
            return self.wfile.write(b'0\r\n\r\n')
        if p == '/go':
            return self.give(b'', status=302, Location='/plain')
        if p == '/loop':
            return self.give(b'', status=302, Location='/loop')
        if p == '/hangup':
            self.give(b'bye')
            self.close_connection = True
            return None
        raw = {'/closes': b'HTTP/1.0 200 OK\r\n\r\nuntil the end', '/short': b'HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\nabc',
               '/badchunk': b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\nabc', '/noise': b'SSH-2.0-hello\r\n\r\n',
               '/longhead': b'HTTP/1.1 200 OK\r\nX: ' + b'y' * 20000 + b'\r\n\r\n'}.get(p)
        if p == '/slow':
            time.sleep(6)
            raw = b''
        if raw is None:
            return self.give(b'nothing here', status=404)
        self.wfile.write(raw)
        self.close_connection = True


if __name__ == '__main__':
    s = ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H)
    s.daemon_threads = True
    if len(sys.argv) > 2:                                     # seconds to live, so that a forgotten one ends by itself
        threading.Timer(float(sys.argv[2]), s.shutdown).start()
    s.serve_forever()
