"""iOS 6 for the HTC HD2: update of a RUN55 card. Python 3.8 or newer, nothing else needed.

  python install.py CARD                      CARD = the card's drive, like G: or /media/me/HD2
  python install.py CARD --timezone Asia/Tokyo
  python install.py CARD --zimage FILE        when the card has no XNU6P/zImage: RUN55's own zImage
  python install.py CARD --check              only look, write nothing
  python install.py CARD --undo undo-....z    put the old system image back

The card must already hold RUN55 (ios6, IOS7, XNU6P). XNU6P stays as it is, so the
old version can always be started. The new one goes into the folder XNUNEW.
"""
import argparse
import hashlib
import json
import os
import re
import struct
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hfs  # noqa: E402

STARTUP = b'set mtype 2524\nset KERNEL zImage\nset cmdline "-v"\nboot\n'


def sha(b):
    return hashlib.sha256(b).hexdigest()


def stop(text):
    sys.exit('STOP: ' + text)


def load(name):
    return open(os.path.join(HERE, 'data', name), 'rb').read()


# ---- boot logo: made on this computer from the logo in the user's own system image

def png_rgb(b):
    """(width, height, rows of premultiplied RGB) of an 8-bit RGBA PNG, plain or Apple's CgBI kind"""
    at, idat, crushed, w, h = 8, b'', False, 0, 0
    while at < len(b):
        n, kind = struct.unpack_from('>I4s', b, at)
        data = b[at + 8:at + 8 + n]
        at += 12 + n
        if kind == b'CgBI':
            crushed = True
        elif kind == b'IHDR':
            w, h, depth, color = struct.unpack_from('>IIBB', data)
            if (depth, color) != (8, 6):
                raise ValueError('PNG kind')
        elif kind == b'IDAT':
            idat += data
    raw = zlib.decompress(idat, -15 if crushed else 15)
    step, prev, rows = w * 4, bytearray(w * 4), []
    for y in range(h):
        kind = raw[y * (step + 1)]
        line = bytearray(raw[y * (step + 1) + 1:(y + 1) * (step + 1)])
        for i in range(step):
            a, u, c = (line[i - 4] if i > 3 else 0), prev[i], (prev[i - 4] if i > 3 else 0)
            if kind == 1:
                p = a
            elif kind == 2:
                p = u
            elif kind == 3:
                p = (a + u) // 2
            elif kind == 4:
                q = a + u - c
                pa, pb, pc = abs(q - a), abs(q - u), abs(q - c)
                p = a if pa <= pb and pa <= pc else u if pb <= pc else c
            else:
                p = 0
            line[i] = (line[i] + p) & 255
        prev = line
        if crushed:
            rows.append([(line[x + 2], line[x + 1], line[x]) for x in range(0, step, 4)])
        else:
            rows.append([tuple(line[x + k] * line[x + 3] // 255 for k in range(3)) for x in range(0, step, 4)])
    return w, h, rows


def scaled(w, h, rows, W, H):
    lit = [(x, y) for y in range(h) for x in range(w) if max(rows[y][x]) > 0]
    left, top = min(x for x, _y in lit), min(y for _x, y in lit)
    w, h = max(x for x, _y in lit) + 1 - left, max(y for _x, y in lit) + 1 - top
    rows = [r[left:left + w] for r in rows[top:top + h]]
    out = bytearray()
    for Y in range(H):
        fy = min(max((Y + .5) * h / H - .5, 0), h - 1)
        y0 = int(fy)
        y1, ty = min(y0 + 1, h - 1), fy - y0
        for X in range(W):
            fx = min(max((X + .5) * w / W - .5, 0), w - 1)
            x0 = int(fx)
            x1, tx = min(x0 + 1, w - 1), fx - x0
            for k in range(3):
                top = rows[y0][x0][k] * (1 - tx) + rows[y0][x1][k] * tx
                low = rows[y1][x0][k] * (1 - tx) + rows[y1][x1][k] * tx
                out.append(int(top * (1 - ty) + low * ty + .5))
    return bytes(out)


def framed(picture, box, W, H):
    """the picture at its place in a black field of W x H"""
    left, top, w, h = box
    out = bytearray(W * H * 3)
    for y in range(h):
        at = ((top + y) * W + left) * 3
        out[at:at + w * 3] = picture[y * w * 3:(y + 1) * w * 3]
    return bytes(out)


# ---- kernel

def make_kernel(info, old, vol, packed=None):
    """The release kernel has holes where RUN55's private parts belong; fill them from RUN55."""
    if sha(old) != info['run55_zimage_sha256']:
        stop('this XNU6P/zImage is not the one of RUN55')
    new = bytearray(zlib.decompress(packed or load('kernel.z')))
    for part in info['parts']:
        data = bytearray(old[part['from']:part['from'] + part['size']])
        for at, text in part['changes']:
            data[at:at + len(text) // 2] = bytes.fromhex(text)
        if sha(data) != part['sha256']:
            stop('part %s of the old kernel is different' % part['name'])
        new[part['to']:part['to'] + part['size']] = data
    # an address of its own for every phone, marked "locally administered"
    mac = bytes([2]) + os.urandom(5)
    text = ':'.join('%02x' % x for x in mac).encode()
    new[info['mac_at']:info['mac_at'] + 6] = mac
    a, n = info['nvram_at'], info['nvram_size']
    nv, count = re.subn(rb'macaddr=(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}', b'macaddr=' + text, bytes(new[a:a + n]))
    if count != 1 or len(nv) != n:
        stop('Wi-Fi settings text not understood')
    new[a:a + n] = nv
    try:
        w, h, rows = png_rgb(vol.read_file('/usr/share/progressui/images-1x/applelogo.png'))
        logo = framed(scaled(w, h, rows, *info['logo_box'][2:]), info['logo_box'], info['logo_w'], info['logo_h'])
        new[info['logo_at']:info['logo_at'] + len(logo)] = logo
    except Exception as e:
        print('  boot logo left black:', e)
    return bytes(new)


# ---- system image

def read_at(f, at, n):
    f.seek(at)
    b = f.read(n)
    if len(b) != n:
        stop('the card ends too early')
    return b


def write_runs(f, runs):
    for at, data in runs:
        f.seek(at)
        f.write(data)
    f.flush()
    os.fsync(f.fileno())


def unpack(data):
    """({position of a place: position of its own bytes}, index, own bytes)"""
    raw = zlib.decompress(data)
    n = struct.unpack_from('<I', raw)[0]
    index, own = json.loads(raw[4:4 + n]), raw[4 + n:]
    where, at = {}, 0
    for r in index['runs']:
        where[r[0]] = at
        at += sum(op[1] for op in r[3] if op[0] == 'o')
    if at != len(own):
        stop('rootfs.z is damaged')
    return where, index, own


def new_bytes(f, run, where, own, files):
    """the new bytes of one place; f must still hold the old image"""
    out, at = bytearray(), where[run[0]]
    for op in run[3]:
        if op[0] == 'o':                                # ours
            out += own[at:at + op[1]]
            at += op[1]
        elif op[0] == 'z':
            out += bytes(op[1])
        elif op[0] == 'c':                              # from the user's own system image
            out += read_at(f, op[1], op[2])
        else:                                           # from a file the user gives; zeros without it
            data = files.get(op[1])
            out += data[op[2]:op[2] + op[3]] if data else bytes(op[3])
    if len(out) != run[1]:
        stop('rootfs.z is damaged')
    return bytes(out)


SECTOR = 512
SAVE_BYTES = 4 << 20


def save_undo(path, f, runs):
    """old bytes, and a checksum of every new sector, so that --undo can tell whether the card is still the same"""
    head, body = [], bytearray()
    for at, new in runs:
        body += read_at(f, at, len(new))
        head.append([at, len(new), [zlib.crc32(new[i:i + SECTOR]) for i in range(0, len(new), SECTOR)]])
    text = json.dumps(head, separators=(',', ':')).encode()
    raw = struct.pack('<I', len(text)) + text + body
    put(path, zlib.compress(raw + hashlib.sha256(raw).digest(), 1))


def undo(path, image):
    """Every sector must be the new or the old one, also after an installation that broke off."""
    try:
        with open(path, 'rb') as u:
            raw = zlib.decompress(u.read())
        good = hashlib.sha256(raw[:-32]).digest() == raw[-32:]
    except (OSError, zlib.error):
        good = False
    if not good:
        stop('%s is not a complete undo file. Nothing was written.' % path)
    n = struct.unpack_from('<I', raw)[0]
    at_body, runs = 4 + n, []
    with open(image, 'r+b') as f:
        for at, size, sums in json.loads(raw[4:4 + n]):
            old, have = raw[at_body:at_body + size], read_at(f, at, size)
            at_body += size
            for i, want in zip(range(0, size, SECTOR), sums):
                if have[i:i + SECTOR] != old[i:i + SECTOR] and zlib.crc32(have[i:i + SECTOR]) != want:
                    stop('something else has changed the system image since. Nothing was written.')
            runs.append((at, old))
        write_runs(f, runs)
        if any(read_at(f, at, len(d)) != d for at, d in runs):
            stop('read back wrong; run --undo again')


def zone_runs(f, zone):
    """Point the time zone link at ZONE, in place."""
    v = hfs.Volume(f)
    path = '/private/var/db/timezone/localtime'
    v.lookup('/usr/share/zoneinfo/' + zone)
    rec = v.lookup(path)
    fork = v.data_fork(rec)
    text = ('/usr/share/zoneinfo/' + zone).encode()
    size_at = v.catalog_image_offset(rec['catalog_pos'] + 88)
    return [(fork.extents[0][0] * v.bs, text.ljust(512, b'\0')), (size_at, len(text).to_bytes(8, 'big'))]


def laid_over(runs, more):
    """MORE wins where it overlaps RUNS; the rest of it is added"""
    out = []
    for at, d in runs:
        d = bytearray(d)
        for m, new in more:
            lo, hi = max(at, m), min(at + len(d), m + len(new))
            if lo < hi:
                d[lo - at:hi - at] = new[lo - m:hi - m]
        out.append((at, bytes(d)))
    for m, new in more:
        cover = [(max(at, m), min(at + len(d), m + len(new))) for at, d in runs]
        cover = sorted(c for c in cover if c[0] < c[1])
        pos = m
        for lo, hi in cover + [(m + len(new), m + len(new))]:
            if pos < lo:
                out.append((pos, new[pos - m:lo - m]))
            pos = hi
    return out


class Later:
    """the image as it will be: RUNS laid over the file"""
    def __init__(self, f, runs):
        self.f, self.runs, self.at = f, runs, 0

    def seek(self, at):
        self.at = at

    def read(self, n):
        self.f.seek(self.at)
        b = bytearray(self.f.read(n))
        for at, d in self.runs:
            lo, hi = max(at, self.at), min(at + len(d), self.at + len(b))
            if lo < hi:
                b[lo - self.at:hi - self.at] = d[lo - at:hi - at]
        self.at += len(b)
        return bytes(b)


def installed(f, have, pack, where, own):
    """Is this release on the card? Copied and supplied bytes cannot be compared (the old image is gone), all others can.
    The length of the time zone's name may be another one."""
    try:
        v = hfs.Volume(f)
        zone = v.catalog_image_offset(v.lookup('/private/var/db/timezone/localtime')['catalog_pos'] + 88)
    except (ValueError, OSError, struct.error, IndexError):
        return False
    for r in pack['runs']:
        pos, at = 0, where[r[0]]
        for op in r[3]:
            n = op[1] if op[0] in 'oz' else op[2] if op[0] == 'c' else op[3]
            if op[0] == 'o':
                a, b = have[r[0]][pos:pos + n], own[at:at + n]
                if a != b and any(x != y and not zone <= r[0] + pos + i < zone + 8 for i, (x, y) in enumerate(zip(a, b))):
                    return False
                at += n
            pos += n
    return True


def no_storage(image):
    """The permanent storage fits only the system image it was made for."""
    try:
        os.stat(os.path.join(os.path.dirname(image), 'HD2DATA.BIN'))
    except FileNotFoundError:
        return
    stop('ios6/HD2DATA.BIN (permanent storage) is on this card, so ios6/ROOTFS.HFS must not be written. Nothing was '
         'written. Remove the storage first (persist.py remove); that deletes everything the phone kept in it.')


def put(path, data):
    with open(path, 'wb') as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    if open(path, 'rb').read() != data:
        stop('%s reads back wrong; try another card reader' % path)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('card')
    p.add_argument('--timezone')
    p.add_argument('--zimage')
    p.add_argument('--check', action='store_true')
    p.add_argument('--undo')
    a = p.parse_args()
    card = a.card + os.sep if re.fullmatch('[A-Za-z]:', a.card) else a.card
    image = os.path.join(card, 'ios6', 'ROOTFS.HFS')
    info = json.loads(load('info.json'))
    if not os.path.isfile(image) or os.path.getsize(image) != info['rootfs_bytes']:
        stop('no RUN55 on this card: %s is missing or has another size' % image)

    if a.undo:
        no_storage(image)
        undo(a.undo, image)
        print('Old system image is back. Start XNU6P.')
        return

    zimage = a.zimage or os.path.join(card, 'XNU6P', 'zImage')
    if not os.path.isfile(zimage):
        stop('no %s; give RUN55\'s zImage with --zimage' % zimage)

    where, pack, own = unpack(load('rootfs.z'))
    files = {}
    for who, want in pack['supply'].items():
        given = getattr(a, who)
        if given:
            try:
                with open(given, 'rb') as h:
                    files[who] = h.read()
            except OSError:
                stop('%s cannot be read' % given)
            if sha(files[who]) != want['sha256']:
                stop('%s is another version than the one this release was tested with. Nothing was written.' % given)
        elif not getattr(a, 'no_' + who):
            stop('give the %s file with --%s FILE, or say --no-%s' % (who, who, who))
    f = open(image, 'rb')
    have = {r[0]: read_at(f, r[0], r[1]) for r in pack['runs']}
    fresh = [sha(have[r[0]]) == r[2] for r in pack['runs']]
    runs = []
    if all(fresh):
        runs = [(r[0], new_bytes(f, r, where, own, files)) for r in pack['runs']]
        kernel = make_kernel(info, open(zimage, 'rb').read(), hfs.Volume(f))
    elif installed(f, have, pack, where, own):
        kernel = make_kernel(info, open(zimage, 'rb').read(), hfs.Volume(f))
        for r in pack['runs']:                          # a file that was not there the first time
            if files and any(op[0] == 's' for op in r[3]):
                new = new_bytes(f, r, where, own, files)
                runs += [(r[0], new)] if new != have[r[0]] else []
    else:
        stop('ios6/ROOTFS.HFS is not the one of RUN55. Nothing was written. If an older release or a broken-off '
             'installation is on this card, use its undo file first (--undo).')
    if a.timezone:
        try:
            zone = zone_runs(Later(f, runs), a.timezone)
        except Exception:
            stop('time zone %s does not exist, use a name like Europe/Rome' % a.timezone)
        if all(fresh):
            runs = laid_over(runs, zone)
        else:
            runs += [(at, d) for at, d in zone if read_at(f, at, len(d)) != d]
    print('%s, kernel can be made, %d places of the system image to change.'
          % ('Card is RUN55' if all(fresh) else 'This release is on the card already', len(runs)))
    if a.check:
        return
    if runs:
        no_storage(image)
        back = os.path.join(os.getcwd(), 'undo-%s.z' % time.strftime('%Y%m%d-%H%M%S'))
        save_undo(back, f, runs)
        print('Old bytes saved in', back)
        f.close()
        with open(image, 'r+b') as f:
            write_runs(f, runs)
        with open(image, 'rb') as f:
            if any(read_at(f, at, len(d)) != d for at, d in runs):
                stop('system image reads back wrong; use --undo ' + back)
    folder = os.path.join(card, 'XNUNEW')
    os.makedirs(folder, exist_ok=True)
    put(os.path.join(folder, 'zImage'), kernel)
    put(os.path.join(folder, 'startup.txt'), STARTUP)
    wifi = os.path.join(card, 'HD2WIFI.CFG')
    if not os.path.exists(wifi):
        put(wifi, bytes.fromhex(info['empty_wifi_cfg']))
    keep = os.path.join(card, 'HD2SAVE.BIN')            # the phone keeps settings here; without it the GPU does not start by itself
    if not os.path.exists(keep):
        put(keep, bytes(SAVE_BYTES))
    print('DONE. Eject the card safely, then MAGLDR > AD SD > XNUNEW.')


if __name__ == '__main__':
    main()
