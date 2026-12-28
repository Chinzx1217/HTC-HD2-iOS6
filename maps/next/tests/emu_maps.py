"""emu_maps.py card              maps\\out\\maps-sd.qcow2: overlay over the emulator's card (only read) with the map app in it and Apple's icon hidden
emu_maps.py net                the network of the emulated phone, until QEMU ends: gateway.py of the YouTube folder; names of the three services lead to a door
                               that looks at the name in the TLS greeting and passes the bytes, unread, to that service. Nothing else can be reached
emu_maps.py run KERNEL [ARGS] | log [WORD] | serial "CMD" ... | any hd2.py command (shot tap drag key hmp wait-lit status quit)
Emulator slot HD2_SLOT, hidden, below normal, no sound, nothing kept. Only with a turn from main, and out\\EMU<slot>.lock with the word "maps" in it."""
import os
import re
import socket
import struct
import subprocess
import sys
import threading
import time

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.dont_write_bytecode = True
sys.path[:0] = [W + r'\bt-rootfs\tools', W + r'\wifi-panel\tools', W + r'\tools', W + r'\youtube\tools']
N, LINK, DOOR = int(os.environ.get('HD2_SLOT', 6)), 47120, 47121
HOSTS = (b'tile.openstreetmap.org', b'photon.komoot.io', b'routing.openstreetmap.de')
OUT = W + r'\maps\next\out'
plain = subprocess.Popen


class Quiet(plain):
    def __init__(self, argv, *a, **k):
        if k.get('creationflags', 0) & 0x60:
            k['creationflags'] = k['creationflags'] & ~0x60 | 0x4000
        if isinstance(argv, list) and '-nic' in argv:
            nic = 'user,model=bcm4329,restrict=on'
            assert argv.count(nic) == 1, 'the network option looks different'
            argv = ['socket,model=bcm4329,connect=127.0.0.1:%d' % LINK if x == nic else x for x in argv]
        super().__init__(argv, *a, **k)


def door(log):
    def serve(c):
        up = None
        try:
            c.settimeout(600)
            head = b''
            while len(head) < 5 or len(head) < 5 + struct.unpack_from('>H', head, 3)[0]:
                d = c.recv(4096)
                if not d or len(head) > 16384:
                    return
                head += d
            host = next((h for h in HOSTS if b'\0' + struct.pack('>H', len(h)) + h in head), None)
            if head[0] != 22 or not host:
                print('REFUSED', head[:80], file=log, flush=True)
                return
            up = socket.create_connection((host.decode(), 443), 15)
            up.settimeout(600)
            up.sendall(head)
            print('to', host.decode(), file=log, flush=True)

            def back():
                n = 0
                try:
                    while d := up.recv(65536):
                        n += len(d)
                        c.sendall(d)
                    c.shutdown(socket.SHUT_WR)
                except OSError:
                    pass
                print('from', host.decode(), n, file=log, flush=True)
            t = threading.Thread(target=back, daemon=True)
            t.start()
            while d := c.recv(65536):
                up.sendall(d)
            up.shutdown(socket.SHUT_WR)
            t.join()
        except OSError as e:
            print('ended', e, file=log, flush=True)
        finally:
            for s in (c, up):
                if s:
                    s.close()
    s = socket.socket()
    s.bind(('127.0.0.1', DOOR))
    s.listen(16)
    while True:
        threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()


def net():
    import gateway as g
    g.DOOR = 443

    class Named(g.Gateway):
        def take(self, f):
            b = f[14:]
            if len(f) > 62 and f[12:14] == b'\x08\0' and b[9] == 17:
                p = b[(b[0] & 15) * 4:]
                sport, dport = struct.unpack_from('>HH', p)
                if dport == 53:
                    return self.name(sport, b[16:20], p[8:])
                if dport == 123 and len(p) >= 56:               # the phone's own clock setting asks the time; it gets this PC's
                    now, q = time.time() + 2208988800, p[8:]
                    stamp = struct.pack('>II', int(now), int(now % 1 * 4294967296))
                    r = bytes([0x24, 2, 6, 0xec]) + bytes(8) + b'TEST' + stamp + q[40:48] + stamp + stamp
                    self.note('time given')
                    return self.frame(0x800, g.ip(b[16:20], g.PHONE, 17, struct.pack('>HHHH', 123, sport, 8 + len(r), 0) + r))
            super().take(f)

        def name(self, sport, server, q):
            i, name = 12, []
            while q[i]:
                name.append(q[i + 1:i + 1 + q[i]])
                i += q[i] + 1
            end, kind = i + 5, struct.unpack_from('>H', q, i + 1)[0]
            ours = b'.'.join(name).lower() in HOSTS
            hit = ours and kind == 1
            r = q[:2] + (b'\x81\x80' if ours else b'\x81\x83') + b'\0\1' + (b'\0\1' if hit else b'\0\0') + bytes(4) + q[12:end]
            if hit:
                r += b'\xc0\x0c\0\1\0\1\0\0\1\x2c\0\4' + g.SERVER
            self.frame(0x800, g.ip(server, g.PHONE, 17, struct.pack('>HHHH', 53, sport, 8 + len(r), 0) + r))
            self.note('name', b'.'.join(name).decode('latin-1'), kind, 'known' if hit else 'unknown')
    g.Gateway = Named
    log = open(OUT + r'\door.log', 'a', encoding='utf-8')
    threading.Thread(target=door, args=(log,), daemon=True).start()
    sys.argv = ['gateway.py', str(LINK), str(DOOR), OUT + r'\gateway.log']
    g.main()


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'net':
        return net()
    import bt_emu as e
    e.OUT, e.DISK, e.N = OUT, OUT + r'\maps-sd.qcow2', N
    subprocess.Popen = Quiet
    if a[0] == 'card':
        import overlay_card as oc
        oc.DIRS[:0] = [W + r'\maps\next\tools', W + r'\compass']
        e.make_card(['card_compass.py --write', 'card_app.py', 'mark', 'card_app.py --write', 'card_app.py', 'hide_apple.py', 'hide_apple.py --write', 'hide_apple.py --show --write', 'hide_apple.py --write'])
    elif a[0] == 'run':
        lock = W + r'\out\EMU%d.lock' % N
        if not os.path.exists(lock) or 'maps' not in open(lock).read():
            sys.exit('EMU%d.lock is not ours' % N)
        e.emulator(a)
    elif a[0] == 'serial':
        sys.exit(subprocess.call([sys.executable, W + r'\qemu\serial-cmd.py', '--port', str(5560 + N)] + a[1:]))
    elif a[0] == 'log':
        want = re.compile(a[1] if len(a) > 1 else 'LEORETRY|LEOCRASH|panic|HD2Maps|jetsam|killed|dyld', re.I)
        for f in ('usb-serial.log', 'uart1.log', 'uart2.log'):
            p = W + r'\qemu\run-%d' % N + '\\' + f
            for line in (open(p, encoding='latin-1').read().splitlines() if os.path.exists(p) else ()):
                if want.search(line):
                    print(f[:5], line[:300])
    else:
        e.emulator(a)


main()
