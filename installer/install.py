"""iOS 6 for the HTC HD2: update of a RUN55 card. Python 3.8 or newer, nothing else needed.

  python install.py CARD                      CARD = the card's drive, like G: or /media/me/HD2
  python install.py CARD --timezone Asia/Tokyo
  python install.py CARD --zimage FILE        when the card has no XNU6P/zImage: RUN55's own zImage
  python install.py CARD --check              only look, write nothing
  python install.py CARD --undo undo-....json  put the old system image bytes back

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


# ---- kernel

def make_kernel(info, old, vol):
    """The release kernel has holes where RUN55's private parts belong; fill them from RUN55."""
    if sha(old) != info['run55_zimage_sha256']:
        stop('this XNU6P/zImage is not the one of RUN55')
    new = bytearray(zlib.decompress(load('kernel.z')))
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
        logo = scaled(w, h, rows, info['logo_w'], info['logo_h'])
        new[info['logo_at']:info['logo_at'] + len(logo)] = logo
    except Exception as e:
        print('  boot logo left black:', e)
    return bytes(new)


# ---- system image

def read_runs(f, runs):
    out = []
    for at, n in runs:
        f.seek(at)
        out.append(f.read(n))
    return out


def write_runs(f, runs):
    for at, data in runs:
        f.seek(at)
        f.write(data)
    f.flush()
    os.fsync(f.fileno())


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
        saved = [(at, bytes.fromhex(t)) for at, t in json.loads(open(a.undo).read())]
        with open(image, 'r+b') as f:
            write_runs(f, saved)
            if read_runs(f, [(at, len(d)) for at, d in saved]) != [d for _a, d in saved]:
                stop('read back wrong')
        print('Old system image is back. Start XNU6P.')
        return

    zimage = a.zimage or os.path.join(card, 'XNU6P', 'zImage')
    if not os.path.isfile(zimage):
        stop('no %s; give RUN55\'s zImage with --zimage' % zimage)

    pack = json.loads(zlib.decompress(load('rootfs.z')))
    f = open(image, 'rb')
    have = read_runs(f, [(r['at'], len(r['new']) // 2) for r in pack])
    state = {'new' if h.hex() == r['new'] else 'old' if sha(h) == r['old_sha256'] else 'other' for h, r in zip(have, pack)}
    if 'other' in state:
        stop('ios6/ROOTFS.HFS is not the one of RUN55. Nothing was written.')
    runs = [(r['at'], bytes.fromhex(r['new'])) for r, h in zip(pack, have) if h.hex() != r['new']]
    kernel = make_kernel(info, open(zimage, 'rb').read(), hfs.Volume(f))
    if a.timezone:
        try:
            runs += zone_runs(f, a.timezone)
        except Exception:
            stop('time zone %s does not exist, use a name like Europe/Rome' % a.timezone)
    print('Card is RUN55, kernel can be made, %d places of the system image to change.' % len(runs))
    if a.check:
        return
    old = read_runs(f, [(at, len(d)) for at, d in runs])
    f.close()
    if runs:
        no_storage(image)
        undo = os.path.join(os.getcwd(), 'undo-%s.json' % time.strftime('%Y%m%d-%H%M%S'))
        with open(undo, 'w') as u:
            json.dump([(at, d.hex()) for (at, _n), d in zip(runs, old)], u)
        print('Old bytes saved in', undo)
        with open(image, 'r+b') as f:
            write_runs(f, runs)
        with open(image, 'rb') as f:
            if read_runs(f, [(at, len(d)) for at, d in runs]) != [d for _a, d in runs]:
                stop('system image reads back wrong; use --undo ' + undo)
    folder = os.path.join(card, 'XNUNEW')
    os.makedirs(folder, exist_ok=True)
    put(os.path.join(folder, 'zImage'), kernel)
    put(os.path.join(folder, 'startup.txt'), STARTUP)
    wifi = os.path.join(card, 'HD2WIFI.CFG')
    if not os.path.exists(wifi):
        put(wifi, bytes.fromhex(info['empty_wifi_cfg']))
    print('DONE. Eject the card safely, then MAGLDR > AD SD > XNUNEW.')


if __name__ == '__main__':
    main()
