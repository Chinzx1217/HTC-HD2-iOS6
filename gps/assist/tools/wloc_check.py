"""wloc_check.py   does Apple's Wi-Fi location service still answer a request in the old form, over the TLS that iOS 6 has?
Sends three INVENTED addresses (locally administered, 02:..., no real network has them) and nothing about a phone or a place.
The form (header, then protobuf: 2 = network {1 = address}, 3 and 4 = how many answers) is the publicly described one of /clls/wloc.
Prints status, sizes and, for each address, only whether the service knows it. No coordinates are printed. Certificate is not checked here."""
import http.client
import ssl
import sys

sys.path.insert(0, __file__.rsplit('\\', 1)[0])
IOS6 = 'ECDHE-ECDSA-AES128-SHA:ECDHE-RSA-AES128-SHA:ECDHE-RSA-AES256-SHA:ECDHE-RSA-AES128-SHA256:AES128-SHA:AES256-SHA'
FAKE = ['2:0:0:%x:%x:%x' % (i, 7 * i, 11 * i) for i in (1, 2, 3)]


def field(n, data):
    return bytes([n << 3 | 2, len(data)]) + data


def parts(b):
    i = 0
    while i < len(b):
        def var():
            nonlocal i
            v = s = 0
            while True:
                c = b[i]
                i += 1
                v |= (c & 127) << s
                s += 7
                if c < 128:
                    return v
        k = var()
        if k & 7 == 0:
            yield k >> 3, var()
        elif k & 7 == 2:
            n = var()
            yield k >> 3, b[i:i + n]
            i += n
        else:
            n = {5: 4, 1: 8}[k & 7]
            yield k >> 3, b[i:i + n]
            i += n


def text(t):
    return len(t).to_bytes(2, 'big') + t.encode()


for version in ('6.1.6.10B500', '8.1.12B411'):
    body = b''.join(field(2, field(1, m.encode())) for m in FAKE) + b'\x18\x00\x20\x01'
    head = b'\x00\x01' + text('en_US') + text('com.apple.locationd') + text(version) + b'\x00\x00\x00\x01\x00\x00\x00'
    c = ssl.create_default_context()
    c.check_hostname, c.verify_mode = False, ssl.CERT_NONE
    c.maximum_version = ssl.TLSVersion.TLSv1_2
    c.set_ciphers(IOS6 + ':@SECLEVEL=0')
    h = http.client.HTTPSConnection('gs-loc.apple.com', timeout=20, context=c)
    h.request('POST', '/clls/wloc', head + bytes([len(body)]) + body, {'User-Agent': 'curl', 'Content-Type': 'application/x-www-form-urlencoded'})
    r = h.getresponse()
    data = r.read()
    print('version text', version, '| status', r.status, '|', len(data), 'bytes |', h.sock.version() if h.sock else 'closed')
    try:
        for n, v in parts(data[10:]):
            if n == 2:
                d = dict(parts(v))
                place = dict(parts(d.get(2, b'')))
                lat = place.get(1, 0)
                lat -= 1 << 64 if isinstance(lat, int) and lat >> 63 else 0
                print('  ', 'invented address' if [int(x, 16) for x in d.get(1, b'0').decode().split(':')] in [[int(x, 16) for x in m.split(':')] for m in FAKE] else 'another address', 'known' if place and abs(lat) <= 9000000000 else 'NOT known')
    except Exception as e:  # noqa: BLE001
        print('   answer not in the known form:', type(e).__name__)
    h.close()
