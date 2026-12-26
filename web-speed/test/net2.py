"""net2.py LINK LOG     web\\test\\net.py with a time line: every event carries the PHONE's own clock (TCP time stamp option, ms of guest time;
emulator: 1 ns for each instruction, so ms = millions of instructions) and the PC's clock. LOG gets JSON lines.
RTT=ms in the environment adds a round trip in guest-independent PC time (default 0)."""
import json
import os
import struct
import sys
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
P = W + r'\web\test\net.py'
src = open(P, encoding='utf-8').read()
head, _, _tail = src.partition('g.Gateway = Way')
assert _tail
argv = sys.argv
exec(compile(head, P, 'exec'), {**globals(), '__file__': P})
ns = {'__file__': P, '__name__': 'net'}
exec(compile(head, P, 'exec'), ns)
Way, g, tcp, PHONE, SYN, ACK, FIN, RST = (ns[k] for k in ('Way', 'g', 'tcp', 'PHONE', 'SYN', 'ACK', 'FIN', 'RST'))
T0 = time.time()
events = open(argv[2] + '.jsonl', 'a', encoding='utf-8')
now_guest = [0]
serial = [0]


def log(what, conn=None, **k):
    events.write(json.dumps(dict(pc=round(time.time() - T0, 3), guest=now_guest[0], what=what, conn=conn, **k)) + '\n')
    events.flush()


def ts(options):
    i = 0
    while i < len(options) and options[i]:
        if options[i] == 1:
            i += 1
            continue
        if i + 1 >= len(options) or options[i + 1] < 2:
            break
        if options[i] == 8:
            return struct.unpack_from('>II', options, i + 2)
        i += options[i + 1]
    return None


NAMES = {1: 'client hello', 2: 'server hello', 4: 'ticket', 11: 'certificate', 12: 'server key', 14: 'server done', 16: 'client key'}


class Records:
    """names of the TLS records that pass; the content stays closed"""

    def __init__(self, who):
        self.buf, self.who, self.plain, self.data = b'', who, True, 0

    def take(self, b, note):
        self.buf += b
        while len(self.buf) >= 5:
            kind, _v, n = struct.unpack_from('>BHH', self.buf)
            if kind not in (20, 21, 22, 23):
                self.buf = b''
                return
            if kind == 22 and len(self.buf) > 5 and not getattr(self, 'told', None) == len(self.buf):
                pass
            if len(self.buf) < 5 + n:
                return
            rec, self.buf = self.buf[5:5 + n], self.buf[5 + n:]
            if kind == 22 and self.plain:
                i, kinds = 0, []
                while i + 4 <= len(rec):
                    kinds.append(NAMES.get(rec[i], str(rec[i])))
                    i += 4 + int.from_bytes(rec[i + 1:i + 4], 'big')
                note(self.who + ' ' + '+'.join(kinds), size=n)
            elif kind == 20:
                self.plain = False
                note(self.who + ' cipher on')
            else:
                note(self.who + {21: ' alert', 22: ' finished', 23: ' data'}[kind], size=n)


class Timed(Way):
    def take(self, f):
        if len(f) > 54 and f[12:14] == b'\x08\0' and f[23] == 6:
            n = (f[14] & 15) * 4
            off = (f[14 + n + 12] >> 4) * 4
            v = ts(f[14 + n + 20:14 + n + off])
            if v:
                now_guest[0] = v[0]
                self.stamp = v[0]
        super().take(f)

    def name(self, server, back, q):
        log('dns question', kind=struct.unpack_from('>H', q, len(q) - 4)[0] if len(q) > 16 else 0, name=q[12:].split(b'\0')[0][1:].decode('latin-1'))
        super().name(server, back, q)

    def send(self, t, flags, body=b'', seq=None, options=b''):
        if getattr(self, 'stamp', None):
            options += b'\x01\x01\x08\x0a' + struct.pack('>II', int(time.time() * 1000) & 0xffffffff, getattr(t, 'echo', self.stamp))
            options += b'\0' * (-len(options) % 4)
        if body and not getattr(t, 'plain80', False):
            new = (t.next if seq is None else seq) - t.sent_up_to
            if new >= 0:
                t.down.take(body[-new:] if False else body, lambda w, **k: log(w, t.nr, **k))
                t.sent_up_to = (t.next if seq is None else seq) + len(body)
        elif body and t.first:
            t.first = False
            log('server http', t.nr, size=len(body), line=body[:60].split(b'\r\n')[0].decode('latin-1'))
        super().send(t, flags, body, seq, options)

    def tcp(self, p, dst):
        sport, dport, seq, ack, off, flags, window = struct.unpack_from('>HHIIBBH', p)
        off = (off >> 4) * 4
        body, key = p[off:], (sport, dst, dport)
        v = ts(p[20:off])
        t = self.talks.get(key)
        if t and v:
            t.echo = v[0]
        super().tcp(p, dst)
        n = self.talks.get(key)
        if n and n is not t:
            serial[0] += 1
            n.nr, n.up, n.down, n.sent_up_to, n.first = serial[0], Records('phone'), Records('server'), 1000, True
            n.plain80, n.mss, n.seen, n.shook = dport == 80, min(n.mss, 1448), seq + 1 & 0xffffffff, False
            if v:
                n.echo = v[0]
            log('SYN', n.nr, port=dport, name=self.known.get(dst), window=window, mss=n.mss)
            return
        if not n or not hasattr(n, 'seen'):
            return
        if not n.shook and flags & ACK and not flags & SYN:
            n.shook = True
            log('tcp open', n.nr)
        if body:
            fresh = seq - n.seen & 0xffffffff
            if fresh == 0:
                n.seen = seq + len(body) & 0xffffffff
                if n.plain80:
                    log('phone http', n.nr, size=len(body), line=body[:50].split(b'\r\n')[0].decode('latin-1'))
                else:
                    n.up.take(body, lambda w, **k: log(w, n.nr, **k))
            else:
                log('phone sent again', n.nr, size=len(body))
        if flags & FIN:
            log('phone closes', n.nr)
        if window << n.scale == 0:
            log('window closed', n.nr)

    def end(self, key):
        t = self.talks.get(key) if isinstance(key, tuple) else next((v for k, v in self.talks.items() if k[0] == key), None)
        if t and hasattr(t, 'nr'):
            log('closed', t.nr, bytes=t.base - 1000)
        super().end(key)


# the SYN-ACK goes out before tcp() above can prepare the connection
old_init = ns['Talk'].__init__


def init(self, *a):
    self.nr, self.up, self.down, self.sent_up_to, self.first, self.plain80 = 0, Records('phone'), Records('server'), 1000, True, a[5] == 80
    old_init(self, *a)


ns['Talk'].__init__ = init
g.Gateway = Timed
sys.argv = [argv[0], argv[1], '0', argv[2]]
g.main()
