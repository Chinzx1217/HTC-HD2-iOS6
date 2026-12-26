"""run_pc.py            builds the server part for the PC (msys gcc) and tests it on 127.0.0.1. Everything made is under out\\pc and removed at the end.
run_pc.py serve PORT  leaves it running with some pictures and songs, code 123456, to look at the page in a browser; ends with Enter or end of input"""
import ctypes
import hashlib
import io
import json
import os
import random
import shutil
import socket
import struct
import subprocess
import sys
import threading
import time

sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D, EXE = H + r'\out\pc', H + r'\out\pc_host.exe'
env = dict(os.environ, PATH=r'E:\Tools\msys64\usr\bin' + os.pathsep + os.environ['PATH'], LC_ALL='C.UTF-8')
from PIL import Image  # noqa: E402

checks = 0


def ok(what, good, *more):
    global checks
    checks += 1
    if not good:
        raise SystemExit('FAILED: %s %s' % (what, more))


def build():
    os.makedirs(H + r'\out', exist_ok=True)
    r = subprocess.run([r'E:\Tools\msys64\usr\bin\gcc.exe', '-std=gnu11', '-D_GNU_SOURCE', '-O1', '-g', '-Wall', '-Wextra', '-Wno-format-truncation', '-Werror', '-fstack-protector-all',
                        'tests/pc_host.c', 'app/share.c', '-o', 'out/pc_host.exe'], cwd=H, env=env, capture_output=True, text=True, errors='replace')
    print((r.stdout + r.stderr)[:5000])
    ok('compile', not r.returncode)


def picture(w, h, kind='JPEG', noise=0, **k):
    im = Image.effect_noise((w, h), noise).convert('RGB') if noise else Image.linear_gradient('L').resize((w, h)).convert('RGB')
    b = io.BytesIO()
    im.save(b, kind, **k)
    return b.getvalue()


class Phone:
    def __init__(self, port=0, code='123456'):
        shutil.rmtree(D, ignore_errors=True)
        for d in (r'\DCIM\100APPLE', r'\Music'):
            os.makedirs(D + d)
        with open(D + r'\clip.png', 'wb') as f:
            f.write(picture(300, 200, 'PNG'))
        self.p = subprocess.Popen([EXE, H + r'\app\page.html', D, str(port), code], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8')
        w = self.p.stdout.readline().split()
        ok('start', w[1] == '0', w)
        self.port, self.token = int(w[3]), None

    def say(self, t):
        self.p.stdin.write(t + '\n')
        self.p.stdin.flush()
        a = self.p.stdout.readline()
        j = json.loads(a[a.index('{'):])
        self.port = j['port'] or self.port
        return j

    def set(self, name, v):
        with open(D + '\\%s.txt' % name, 'w') as f:
            f.write(str(v))

    def raw(self, data, wait=15, slow=None):
        s = socket.create_connection(('127.0.0.1', self.port), 5)
        s.settimeout(wait)
        try:
            if slow:
                for i in range(0, len(data), slow):
                    s.sendall(data[i:i + slow])
                    time.sleep(.001)
            else:
                s.sendall(data)
        except OSError:
            pass
        out = b''
        try:
            while d := s.recv(65536):
                out += d
        except OSError:
            pass
        s.close()
        return out

    def head(self, method, path, n=None, token=0, more=()):
        t = self.token if token == 0 else token
        h = ['%s %s HTTP/1.1' % (method, path), 'Host: 127.0.0.1:%d' % self.port] + (['X-Share: ' + t] if t else []) + ([] if n is None else ['Content-Length: %d' % n]) + list(more)
        return '\r\n'.join(h).encode() + b'\r\n\r\n'

    def ask(self, method, path, body=None, token=0, more=(), slow=None):
        r = self.raw(self.head(method, path, None if body is None else len(body), token, more) + (body or b''), slow=slow)
        if not r:
            return 0, None, b''
        top, _, rest = r.partition(b'\r\n\r\n')
        ok('length', int(next(x for x in top.split(b'\r\n') if x.startswith(b'Content-Length'))[15:]) == len(rest) or method == 'HEAD', path)
        try:
            j = json.loads(rest)
        except ValueError:
            j = None
        return int(top.split()[1]), j, rest

    def login(self, code='123456'):
        return self.ask('POST', '/api/login', code.encode(), None)

    def begin(self, kind, name, data, size=None, token=0):
        from urllib.parse import quote
        return self.ask('POST', '/api/begin?kind=%s&size=%d&head=%s&name=%s' % (kind, len(data) if size is None else size, data[:12].hex(), quote(name, safe='')), b'', token)

    def send(self, kind, name, data, token=0, slow=None):
        s, j, _ = self.begin(kind, name, data, token=token)
        return self.ask('POST', '/api/put?up=%d' % j['up'], data, token, slow=slow)[:2] if s == 200 else (s, j)

    def end(self):
        self.p.stdin.close()
        self.p.wait(20)
        shutil.rmtree(D, ignore_errors=True)


MP3 = b'ID3\x03\0\0\0\0\0\0' + b'\xff\xfb\x90\0' * 3000


def names():
    head = {'mp3': 'ID3', 'wav': 'RIFF1234WAVE', 'm4a': '1234ftypM4A ', 'caf': 'caff', 'aif': 'FORM1234AIFF', 'aiff': 'FORM1234AIFC'}
    cases = [('a.mp3', 'ID3', 1, 'a.mp3', 1), ('../../etc/x.mp3', 'ID3', 1, 'x.mp3', 1), ('..\\..\\x.mp3', 'ID3', 1, 'x.mp3', 1), ('/', 'ID3', 0, '', 0), ('..', 'x', 0, '', 0),
             ('...mp3', 'ID3', 1, 'mp3', 0), ('.hidden.mp3', 'ID3', 1, 'hidden.mp3', 1), ('a:b*?"<>|.mp3', 'ID3', 1, 'a-b------.mp3', 1), ('\u6b4c \u66f2.MP3', 'ID3', 1, '\u6b4c \u66f2.MP3', 1),
             ('\x01.x.mp3', 'ID3', 1, 'x.mp3', 1), ('a\u202egpj.mp3', 'ID3', 1, 'agpj.mp3', 1), ('a\n\tb.mp3', 'ID3', 1, 'ab.mp3', 1), ('x.exe', 'ID3', 1, 'x.exe', 0), ('x.mp3.sh', 'ID3', 1, 'x.mp3.sh', 0),
             ('x.mp3', '<html>', 1, 'x.mp3', 0), ('x', 'ID3', 1, 'x', 0), ('\U0001f600.mp3', 'ID3', 1, '-.mp3', 1)]
    cases += [('s.' + k, v, 1, 's.' + k, 1) for k, v in head.items()] + [('\u6b4c' * 300 + '.mp3', 'ID3', 1, None, 1), ('a' * 500 + '.m4a', head['m4a'], 1, None, 1)]
    r = subprocess.run([EXE, 'names'] + [x for c in cases for x in (c[0].encode().hex(), c[1])], env=env, capture_output=True, text=True, encoding='utf-8').stdout.splitlines()
    ok('names', len(r) == len(cases), r)
    for c, line in zip(cases, r):
        k, name, song = line.split('|')
        ok('name', int(k) == c[2] and (c[3] is None or name == c[3]) and int(song) == c[4] and '/' not in name and len(name.encode()) <= 120, c, line)


def doors(p):
    """who is not signed in gets the page and nothing else"""
    s, _, page = p.ask('GET', '/', token=None)
    ok('page', s == 200 and page == open(H + r'\app\page.html', 'rb').read())
    ok('head', p.ask('HEAD', '/', token=None)[::2] == (200, b''))
    for m, path in (('GET', '/api/state'), ('GET', '/api/photos'), ('GET', '/api/photo?id=100APPLE/IMG_0001.JPG'), ('GET', '/api/thumb?id=100APPLE/IMG_0001.JPG'), ('GET', '/api/text'), ('GET', '/api/picture')):
        for t in (None, 'x', '0' * 32, '0' * 200):
            ok('signin ' + path, p.ask(m, path, token=t)[0] == 401, t)
    for path in ('/api/text', '/api/begin?kind=song&size=99&head=494433&name=a.mp3', '/api/put?up=1'):
        ok('signin ' + path, p.ask('POST', path, b'hello', None)[0] == 401)
    for path in ('/x', '/../../etc/passwd', '/DCIM/', '/page.html', '//', '/spool'):
        ok('nothing else', p.ask('GET', path, token=None)[0] == 404, path)
    good = 'Host: 127.0.0.1:%d\r\n' % p.port
    for t, want in ((b'GET / HTTP/1.1\r\nHost: evil.example\r\n\r\n', 403), (b'GET / HTTP/1.1\r\n\r\n', 403), (b'GET http://x/ HTTP/1.1\r\n\r\n', 400), (b'nonsense\r\n\r\n', 400), (b'A' * 5000, 431),
                    (b'GET /' + b'a' * 3000 + b' HTTP/1.1\r\n\r\n', 400), (b'GET / HTTP/1.1\r\n' + good.encode() * 2 + b'\r\n', 403), (b'PUT / HTTP/1.1\r\n' + good.encode() + b'\r\n', 405),
                    (b'GET /\0 HTTP/1.1\r\n' + good.encode() + b'\r\n', 400),
                    (b'POST /api/login HTTP/1.1\r\n' + good.encode() + b'Transfer-Encoding: chunked\r\n\r\n6\r\n123456\r\n0\r\n\r\n', 411),
                    (b'POST /api/login HTTP/1.1\r\n' + good.encode() + b'\r\n', 411), (b'POST /api/login HTTP/1.1\r\n' + good.encode() + b'Content-Length: -6\r\n\r\n', 411),
                    (b'POST /api/login HTTP/1.1\r\n' + good.encode() + b'Content-Length: 6\r\nContent-Length: 6\r\n\r\n123456', 411),
                    (b'POST /api/login HTTP/1.1\r\n' + good.encode() + b'Content-Length: 99999999999\r\n\r\n', 413)):
        r = p.raw(t)
        ok('bad request', r.split()[1:2] == [str(want).encode()], t[:80], r[:60])
    for o in ('http://evil.example', 'null', 'https://127.0.0.1:%d' % p.port, 'http://127.0.0.1:%d.evil.example' % p.port):
        ok('other origin', p.ask('POST', '/api/login', b'123456', None, ['Origin: ' + o])[0] == 403, o)
    ok('preflight', p.ask('OPTIONS', '/api/text', token=None, more=['Origin: http://evil.example'])[0] == 405)
    top = p.raw(p.head('GET', '/', token=None)).split(b'\r\n\r\n')[0]
    ok('no permission for other origins', b'Access-Control' not in top and b"default-src 'none'" in top)


def codes(p):
    ok('wrong', p.login('000000')[:2] == (403, {'error': 'code', 'left': 4}))
    s, j, _ = p.login()
    ok('slowed, also for the right code', s == 429 and 0 < j['wait'] <= 2, s, j)
    time.sleep(j['wait'] + .1)
    ok('short code', p.login('12345')[:2] == (403, {'error': 'code', 'left': 3}))
    time.sleep(3.1)
    s, j, _ = p.login()
    ok('right', s == 200 and len(j['token']) == 32)
    p.token = j['token']
    two = Phone.login(p)[1]['token']
    ok('own origin', p.ask('GET', '/api/state', more=['Origin: http://127.0.0.1:%d' % p.port])[0] == 200 and two != p.token)
    return two


def lock(p):
    left = []
    for _ in range(5):
        s, j, _r = p.login('999999')
        while s == 429:
            time.sleep(j['wait'] + .1)
            s, j, _r = p.login('999999')
        left.append((s, j.get('left')))
    ok('locked after five', left == [(403, 4), (403, 3), (403, 2), (403, 1), (423, None)], left)
    time.sleep(1)
    ok('locked for the right code too', p.login()[0] == 423 and p.say('look')['locked'] == 1)
    ok('who is signed in stays', p.ask('GET', '/api/state')[0] == 200)
    p.say('code 654321')
    ok('new code ends all', p.ask('GET', '/api/state')[0] == 401 and p.login()[0] == 403)
    time.sleep(2.1)
    s, j, _ = p.login('654321')
    ok('new code works', s == 200)
    p.token = j['token']


def files(p, two):
    small = picture(400, 300)
    s = p.send('photo', 'a.jpg', small)
    ok('picture', s == (200, {'ok': 1}), s)
    with open(D + r'\DCIM\100APPLE\IMG_0001.JPG', 'rb') as f:
        ok('same bytes', f.read() == small)
    ok('song', p.send('song', '../../\u6b4c.mp3', MP3) == (200, {'ok': 1}) and p.send('song', '\u6b4c.mp3', MP3 + b'2') == (200, {'ok': 1}))
    ok('song names', sorted(os.listdir(D + r'\Music')) == ['\u6b4c 2.mp3', '\u6b4c.mp3'], os.listdir(D + r'\Music'))
    ok('nothing beside', sorted(os.listdir(D)) == ['DCIM', 'Music', 'clip.png', 'spool'], os.listdir(D))
    # large ones, in odd pieces, compared by hash
    for words in (b'[00:01.00]one line of words\n', b'[00:02.00]other words, longer\n'):
        ok('lyrics', p.send('song', 'words.lrc', words) == (200, {'ok': 1}))
    with open(D + r'\Music\words.lrc', 'rb') as f:
        ok('lyrics replaced', f.read() == words and not os.path.exists(D + r'\Music\words 2.lrc'))
    big = MP3 + random.Random(1).randbytes(7_654_321)
    p.set('space', 60 << 20)
    ok('large song', p.send('song', 'big.mp3', big, slow=70001)[0] == 200)
    with open(D + r'\Music\big.mp3', 'rb') as f:
        ok('large song the same', hashlib.sha256(f.read()).digest() == hashlib.sha256(big).digest())
    large = picture(2000, 1500, noise=90, quality=95)
    ok('large picture', len(large) > 2 << 20 and p.send('photo', 'l.jpg', large)[0] == 200)
    ok('small after large', p.send('photo', 'b.png', picture(100, 100, 'PNG'))[0] == 200)
    with open(D + r'\DCIM\100APPLE\IMG_0003.JPG', 'rb') as f:
        ok('no rest of the large one', f.read() == picture(100, 100, 'PNG'))
    # refusals, all before the file is sent
    def why(*a, **k):
        s, j, _ = p.begin(*a, **k)
        return s, j.get('error')
    ok('no song', why('song', 'x.exe', MP3) == (415, 'type') and why('song', 'x.mp3', b'<html>' * 20) == (415, 'type') and why('photo', 'x.jpg', MP3) == (415, 'type'))
    ok('webp', why('photo', 'x.jpg', b'RIFF1234WEBPVP8 ' * 9) == (415, 'type'))
    ok('too big', why('photo', 'x.jpg', small, size=(10 << 20) + 1) == (413, 'size') and why('song', 'x.mp3', MP3, size=(40 << 20) + 1) == (413, 'size') and why('song', 'x.mp3', MP3, size=10**14)[0] == 400)
    p.set('space', 300000)
    ok('no space', why('song', 'x.mp3', MP3, size=299999) == (507, 'space') and why('photo', 'x.jpg', small, size=60000) == (507, 'space'))
    p.set('space', 60 << 20)
    p.set('allowed', 0)
    ok('not allowed', why('photo', 'x.jpg', small) == (403, 'photos') and p.ask('GET', '/api/photos')[0] == 403 and p.ask('GET', '/api/photo?id=100APPLE/IMG_0001.JPG')[0] == 403)
    p.set('allowed', 1)
    ok('bad names', why('song', '..', MP3) == (400, 'name') and why('film', 'a.mp3', MP3) == (400, 'request'))
    # said one thing, sent another
    for data, claim, want in ((b'\0' * 5000, MP3[:12], 'type'), (picture(3000, 2900, 'PNG'), None, 'pixels'), (picture(3000, 2900, progressive=True), None, 'pixels'), (small[:100] + b'\0' * 900, None, 'type')):
        kind = 'song' if want == 'type' and claim else 'photo'
        s, j, _ = p.ask('POST', '/api/begin?kind=%s&size=%d&head=%s&name=a.mp3' % (kind, len(data), (claim or data[:12]).hex()), b'')
        r = p.ask('POST', '/api/put?up=%d' % j['up'], data)
        ok('contents ' + want, r[1] and r[1]['error'] == want, r)
    s, j, _ = p.begin('song', 'a.mp3', MP3)
    ok('other length', p.ask('POST', '/api/put?up=%d' % j['up'], MP3[:-1])[0] == 409)
    ok('other device', p.ask('POST', '/api/put?up=%d' % j['up'], MP3, two)[0] == 409 and p.ask('POST', '/api/put?up=%d' % j['up'], MP3)[0] == 200)
    ok('twice', p.ask('POST', '/api/put?up=%d' % j['up'], MP3)[0] == 409)
    # broken off in the middle, and two at once
    before = sorted(os.listdir(D + r'\Music'))
    s, j, _ = p.begin('song', 'broken.mp3', big)
    c = socket.create_connection(('127.0.0.1', p.port))
    c.sendall(p.head('POST', '/api/put?up=%d' % j['up'], len(big)) + big[:3_000_000])
    time.sleep(.5)
    look = p.say('look')
    ok('is shown', look['name'] == 'broken.mp3', look)
    ok('one at a time', p.begin('song', 'x.mp3', MP3, token=two)[:2] == (409, {'error': 'busy'}) and p.ask('GET', '/api/state', token=two)[0] == 200)
    c.close()
    time.sleep(.5)
    look = p.say('look')
    ok('broken: nothing left', sorted(os.listdir(D + r'\Music')) == before and look['trouble'] == 'broken' and not look['name'], look)
    ok('goes on', p.send('song', 'x.mp3', MP3, token=two)[0] == 200)


def two_clients(p, two):
    p.set('slow', 30)
    bad, sent = [], {}

    def one(token, who):
        for i in range(20):
            data = MP3 + bytes([who, i]) * random.Random(i).randrange(1, 90000)
            kind, name = ('song', 'm%d-%d.mp3' % (who, i)) if i % 2 else ('photo', 'p.jpg')
            if kind == 'photo':
                data = picture(200 + i, 100 + 50 * who)
            for _ in range(400):
                r = p.send(kind, name, data, token=token)
                if r[0] != 409:
                    break
                time.sleep(.02)
            if r[0] != 200:
                bad.append((who, i, r))
            if kind == 'song':
                sent[name] = data
    was = len(os.listdir(D + r'\DCIM\100APPLE'))
    t = [threading.Thread(target=one, args=a) for a in ((p.token, 1), (two, 2))]
    [x.start() for x in t]
    [x.join() for x in t]
    ok('two clients', not bad, bad[:3])
    for n, data in sent.items():
        with open(D + '\\Music\\' + n, 'rb') as f:
            ok('their songs', f.read() == data, n)
    ok('their pictures', len(os.listdir(D + r'\DCIM\100APPLE')) == was + 20)
    p.set('slow', 5)


def reading(p):
    folder = D + r'\DCIM\100APPLE'
    os.makedirs(D + r'\DCIM\101APPLE')
    for i in range(200):
        with open(D + r'\DCIM\101APPLE\IMG_%04d.PNG' % (3000 + i), 'wb') as f:
            f.write(b'x' * i)
    for n in (r'\DCIM\101APPLE\IMG_1.MOV', r'\DCIM\101APPLE\a b.jpg', r'\DCIM\secret.jpg', r'\secret.jpg'):
        with open(D + n, 'wb') as f:
            f.write(b'secret')
    got, count = [], 1
    while len(got) < count:
        s, j, _ = p.ask('GET', '/api/photos?from=%d' % len(got))
        count = j['count']
        got += j['photos']
    ok('list', len(got) == count == 200 + len(os.listdir(folder)) and got[0] == {'id': '101APPLE/IMG_3199.PNG', 'size': 199} and len({g['id'] for g in got}) == count, count)
    with open(folder + r'\IMG_0002.JPG', 'rb') as f:
        ok('picture back', p.ask('GET', '/api/photo?id=100APPLE%2FIMG_0002.JPG')[2] == f.read())
    for i in ('../secret.jpg', '100APPLE/../../secret.jpg', '100APPLE%2F..%2F..%2Fsecret.jpg', '100APPLE/%2e%2e/x.jpg', '101APPLE/a%20b.jpg', '101APPLE/IMG_1.MOV', 'secret.jpg', '/etc/passwd', '100APPLE/IMG_0001.JPG%00.png', '100APPLE/IMG_0001.JPG/', ''):
        for w in ('photo', 'thumb'):
            ok('only pictures of the library', p.ask('GET', '/api/%s?id=%s' % (w, i))[0] == 400, i)
    ok('gone', p.ask('GET', '/api/photo?id=100APPLE/IMG_9999.JPG')[0] == 404)
    ok('small', p.ask('GET', '/api/thumb?id=100APPLE/IMG_0001.JPG')[0] == 200)
    t = 'Zeile "1"\n\\ \u4f60\u597d \U0001f600 </script>'
    ok('text', p.ask('POST', '/api/text', t.encode())[0] == 200 and p.ask('GET', '/api/text')[1] == {'picture': 1, 'text': t})
    ok('text split', p.ask('POST', '/api/text', b'q' * 60000, slow=7001)[0] == 200 and p.ask('GET', '/api/text')[1]['text'] == 'q' * 60000)
    ok('text refused', p.ask('POST', '/api/text', b'\xff\xfe')[0] == 400 and p.ask('POST', '/api/text', b'a\0b')[0] == 400 and p.ask('POST', '/api/text', b'q' * 65537)[0] == 413 and p.ask('POST', '/api/text', b'')[0] == 400)
    ok('clipboard picture', p.ask('GET', '/api/picture')[2] == open(D + r'\clip.png', 'rb').read())


def deleting(p):
    M = D + r'\Music'
    for n in os.listdir(M):
        os.remove(M + '\\' + n)
    names = ['a.mp3', 'a.lrc', 'b.mp3', 'b.m4a', 'b.lrc', "c 'x' \u6b4c.mp3", 'only.lrc', 'a b.mp3', 'a.b.mp3', '.hidden.mp3', 'note.txt']
    for n in names:
        with open(M + '\\' + n, 'wb') as f:
            f.write(b'x' * 30)
    os.makedirs(M + r'\folder.mp3')
    with open(D + r'\outside.mp3', 'wb') as f:
        f.write(b'x')
    odd = ('link.mp3', 'folder.mp3', '.hidden.mp3', 'note.txt')
    subprocess.run([r'E:\Tools\msys64\usr\bin\ln.exe', '-s', '../outside.mp3', 'link.mp3'], cwd=M, env=dict(env, MSYS='winsymlinks:sys'), check=True)

    def left():
        return set(os.listdir(M)) - set(odd)

    def rm(n, **k):
        return p.ask('POST', '/api/delete', n.encode() if isinstance(n, str) else n, **k)[:2]
    s, j, _ = p.ask('GET', '/api/songs')
    ok('songs', s == 200 and {x['name'] for x in j['songs']} == left() and all(x['size'] == 30 for x in j['songs']), j)
    ok('signed in only', p.ask('GET', '/api/songs', token=None)[0] == 401 and rm('a.mp3', token=None)[0] == 401 and rm('a.mp3', more=['Origin: http://evil.example'])[0] == 403)
    ok('only by POST', p.ask('GET', '/api/delete')[0] == 404)
    was = left()
    for n in ('../outside.mp3', '../Music/a.mp3', '/etc/x.mp3', '..', '', '.hidden.mp3', 'note.txt', b'a.mp3\0', b'\xff.mp3', 'x/../a.mp3', '..\\outside.mp3', 'link.mp3', 'folder.mp3', 'none.mp3', 'a.mp3\n'):
        ok('not outside', rm(n)[0] in (400, 404), n)
    ok('nothing gone', left() == was and os.path.exists(D + r'\outside.mp3') and set(odd) <= set(os.listdir(M)))
    with open(D + r'\playing.txt', 'w') as f:
        f.write('a.mp3')
    ok('playing', rm('a.mp3') == (423, {'error': 'playing'}) and left() == was)
    os.remove(D + r'\playing.txt')
    ok('song with words', rm('a.mp3') == (200, {'ok': 1}) and left() == was - {'a.mp3', 'a.lrc'}, left())
    ok('words of another song stay', rm('b.mp3')[0] == 200 and 'b.lrc' in left() and rm('b.m4a')[0] == 200 and left() == was - {'a.mp3', 'a.lrc', 'b.mp3', 'b.m4a', 'b.lrc'}, left())
    ok('words alone', rm('only.lrc')[0] == 200 and rm('only.lrc') == (404, {'error': 'gone'}))
    ok('odd names', all(rm(n)[0] == 200 for n in left()) and not left())
    ok('empty', p.ask('GET', '/api/songs')[1] == {'songs': []})
    shutil.rmtree(M)
    os.makedirs(M)


def rude(p):
    """connections that say nothing, garbage, and many at once: the server stays"""
    hold = [socket.create_connection(('127.0.0.1', p.port)) for _ in range(14)]
    t = time.time()
    ok('silent ones are put out', p.ask('GET', '/api/state')[0] == 200 and time.time() - t < 14, time.time() - t)
    [c.close() for c in hold]
    r = random.Random(5)
    for i in range(300):
        c = socket.create_connection(('127.0.0.1', p.port))
        base = bytearray(p.head('POST', r.choice(('/api/begin?kind=song&size=9&head=49&name=%41', '/api/put?up=1', '/api/text', '/api/photo?id=100APPLE/%4', '/?%')), 40) + r.randbytes(40))
        for _ in range(r.randrange(0, 9)):
            base[r.randrange(len(base))] = r.randrange(256)
        try:
            c.sendall(bytes(base[:r.randrange(1, len(base) + 1)]))
        except OSError:
            pass
        c.close()
    ok('still there', p.ask('GET', '/api/state')[0] == 200 and p.p.poll() is None)


def stopping(p):
    s, j, _ = p.begin('song', 'half.mp3', MP3, size=9_000_000)
    c = socket.create_connection(('127.0.0.1', p.port))
    c.sendall(p.head('POST', '/api/put?up=%d' % j['up'], 9_000_000) + MP3)
    time.sleep(.3)
    t = time.time()
    p.say('stop')
    ok('stops at once', time.time() - t < 1)
    ok('half song gone', not [n for n in os.listdir(D + r'\Music') if 'half' in n or n[0] == '.'])
    try:
        socket.create_connection(('127.0.0.1', p.port), 1)
        ok('closed', False)
    except OSError:
        ok('closed', True)
    c.close()
    # stopped while the library still reads the picture, started again: the next picture has to wait for it
    p.set('slow', 0)
    p.say('start 111111')
    ok('old token is dead', p.ask('GET', '/api/state')[0] == 401)
    p.token = p.login('111111')[1]['token']
    p.set('slow', 1500)
    s, j, _ = p.begin('photo', 'a.jpg', picture(50, 50))
    c = socket.create_connection(('127.0.0.1', p.port))
    c.sendall(p.head('POST', '/api/put?up=%d' % j['up'], len(picture(50, 50))) + picture(50, 50))
    time.sleep(.4)
    p.say('stop')
    p.say('start 222222')
    p.token = p.login('222222')[1]['token']
    ok('spool file still in use', p.begin('photo', 'b.jpg', picture(60, 60))[1] == {'error': 'busy'})
    time.sleep(1.6)
    p.set('slow', 5)
    ok('free again', p.send('photo', 'b.jpg', picture(60, 60))[0] == 200)
    c.close()


def main():
    build()
    if sys.argv[1:2] == ['serve']:
        p = Phone(int(sys.argv[2]))
        for i in range(9):
            with open(D + r'\DCIM\100APPLE\IMG_%04d.JPG' % (i + 1), 'wb') as f:
                f.write(picture(320 + 40 * i, 480 - 30 * i, noise=20 * i))
        print('http://127.0.0.1:%d' % p.port, flush=True)
        sys.stdin.readline()
        p.end()
        return
    names()
    p = Phone()
    try:
        doors(p)
        two = codes(p)
        files(p, two)
        two_clients(p, two)
        reading(p)
        deleting(p)
        rude(p)
        lock(p)
        stopping(p)
        look = p.say('look')
        ok('alive', p.p.poll() is None and look['port'])
    finally:
        p.end()
    ok('ended by itself', p.p.returncode == 0, p.p.returncode)
    print('ALL OK, %d checks' % checks)


main()
