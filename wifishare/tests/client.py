"""client.py login CODE | state | photo FILE [NAME] | song FILE [NAME] | text "WORDS" | clip | clippic OUT | photos | get ID OUT | thumb ID OUT | break FILE
                                      talks to the app in the emulator as the web page does: 127.0.0.1:8180 is the phone's 10.0.2.15:8080.
Another phone: HD2_SHARE=IP:PORT. The session word is kept in out\\session.txt."""
import http.client
import json
import os
import sys
import time
from urllib.parse import quote

H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REAL = os.environ.get('HD2_SHARE')
HOST, AT = REAL or '10.0.2.15:8080', REAL or '127.0.0.1:8180'
KEEP = H + r'\out\session.txt'


def ask(method, path, body=None, wait=120):
    c = http.client.HTTPConnection(AT, timeout=wait)
    head = {'Host': HOST}
    if os.path.exists(KEEP) and 'login' not in path:
        head['X-Share'] = open(KEEP).read()
    c.request(method, path, body, head)
    r = c.getresponse()
    d = r.read()
    return r.status, json.loads(d) if 'json' in r.getheader('Content-Type', '') else d


def main(a):
    if a[0] == 'login':
        s, r = ask('POST', '/api/login', a[1].encode())
        if s == 200:
            open(KEEP, 'w').write(r.pop('token'))
        print(s, r)
    elif a[0] in ('photo', 'song', 'break'):
        with open(a[1], 'rb') as f:
            d = f.read()
        kind = 'song' if a[0] == 'break' else a[0]
        s, r = ask('POST', '/api/begin?kind=%s&size=%d&head=%s&name=%s' % (kind, len(d), d[:12].hex(), quote(a[2] if a[2:] else os.path.basename(a[1]))), b'')
        if s != 200:
            return print(s, r)
        t = time.time()
        if a[0] == 'break':
            c = http.client.HTTPConnection(AT, timeout=60)
            c.putrequest('POST', '/api/put?up=%d' % r['up'], skip_host=True)
            for k, v in (('Host', HOST), ('X-Share', open(KEEP).read()), ('Content-Length', str(len(d)))):
                c.putheader(k, v)
            c.endheaders()
            c.send(d[:len(d) // 2])
            time.sleep(4)
            return c.close()
        s, r = ask('POST', '/api/put?up=%d' % r['up'], d, 300)
        print(s, r, '%d KB in %.1f s' % (len(d) >> 10, time.time() - t))
    elif a[0] == 'text':
        print(*ask('POST', '/api/text', a[1].encode()))
    elif a[0] in ('state', 'clip', 'photos'):
        print(*ask('GET', '/api/' + {'clip': 'text'}.get(a[0], a[0])))
    else:
        s, r = ask('GET', '/api/picture' if a[0] == 'clippic' else '/api/%s?id=%s' % ({'get': 'photo'}.get(a[0], a[0]), a[1]))
        if s != 200:
            return print(s, r)
        with open(a[-1], 'wb') as f:
            f.write(r)
        print(s, len(r), r[:4])


main(sys.argv[1:])
