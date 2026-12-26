"""Puts the words of a .lrc file into the lyrics tag of the song with the same name: ID3 USLT for mp3 and aac, the lyrics atom for m4a.
The sound is not touched. Whatever is not understood stays as it is: then the song goes to the phone without words."""
import os
import struct


def decode(b):
    """the same rules as on the phone (lyrics\\lrc.c)"""
    for mark, code in ((b'\xef\xbb\xbf', 'utf-8'), (b'\xff\xfe', 'utf-16-le'), (b'\xfe\xff', 'utf-16-be')):
        if b.startswith(mark):
            return b[len(mark):].decode(code)
    if b[1:4096:2].count(0) > 4 or b[0:4096:2].count(0) > 4:
        return b.decode('utf-16-le' if b[1:4096:2].count(0) > b[0:4096:2].count(0) else 'utf-16-be')
    try:
        return b.decode('utf-8')
    except UnicodeDecodeError:
        pass
    try:
        t = b.decode('cp932')
        wide = [c for c in t if c > '\u00ff' and not '\uff61' <= c <= '\uff9f']
        if wide and sum('\u3040' <= c <= '\u30ff' for c in wide) * 4 >= len(wide):
            return t
    except UnicodeDecodeError:
        pass
    try:
        t, pairs, low, i = b.decode('big5'), 0, 0, 0
        while i < len(b) - 1:
            if b[i] < 0x80:
                i += 1
                continue
            pairs += 1
            low += 0xa4 <= b[i] <= 0xc6 and b[i + 1] < 0x7f
            i += 2
        if low * 6 >= pairs:
            return t
    except UnicodeDecodeError:
        pass
    return b.decode('gb18030')


def seven(n):
    return bytes(n >> k & 127 for k in (21, 14, 7, 0))


def id3(data, text):
    frames, rest, version = b'', data, 3
    if data[:3] == b'ID3':
        version = data[3]
        end = 10 + sum((x & 127) << k for x, k in zip(data[6:10], (21, 14, 7, 0)))
        if version not in (3, 4) or data[5] or end > len(data):
            return data                                         # an old or unusual tag
        rest, at = data[end:], 10
        while at + 10 <= end and data[at]:
            head = data[at:at + 10]
            size = sum(x << k for x, k in zip(head[4:8], (21, 14, 7, 0))) if version == 4 else struct.unpack('>I', head[4:8])[0]
            stop = at + 10 + size
            if not head[:4].isalnum() or (version == 4 and max(head[4:8]) > 127) or stop > end:
                return data
            if stop + 10 <= end and data[stop] and not data[stop:stop + 4].isalnum():
                return data
            if head[:4] != b'USLT':
                frames += data[at:stop]
            at = stop
    body = b'\x01und\xff\xfe\0\0\xff\xfe' + text.encode('utf-16-le')
    frames += b'USLT' + (seven(len(body)) if version == 4 else struct.pack('>I', len(body))) + b'\0\0' + body
    return b'ID3' + bytes((version, 0, 0)) + seven(len(frames)) + frames + rest


def boxes(data, at, end):
    while at < end:
        size, name = struct.unpack_from('>I4s', data, at)
        head = 8
        if size == 1:
            size, head = struct.unpack_from('>Q', data, at + 8)[0], 16
        elif not size:
            size = end - at
        if size < head or at + size > end:
            raise ValueError
        yield name, at, at + head, at + size
        at += size


def box(name, body):
    return struct.pack('>I', len(body) + 8) + name + body


def inside(data, path, new):
    """these boxes with `new` in the place of the one at the end of the path"""
    out, found, skip = b'', False, b''
    if path[0] == b'hdlr':                                      # what stands in "meta": sometimes four bytes first
        path = path[1:]
        if data[4:8] != b'hdlr':
            skip, data = data[:4], data[4:]
    for name, a, b, e in boxes(data, 0, len(data)):
        if name != path[0]:
            out += data[a:e]
        elif not found:
            found = True
            out += new if len(path) == 1 else box(name, inside(data[b:e], path[1:], new))
    if not found:
        if len(path) == 1:
            out += new
        else:
            start = b'\0\0\0\0' + box(b'hdlr', bytes(8) + b'mdirappl' + bytes(9)) if path[0] == b'meta' else b''
            out += box(path[0], inside(start, path[1:], new))
    return skip + out


def m4a(data, text):
    moov = [(a, b, e) for name, a, b, e in boxes(data, 0, len(data)) if name == b'moov']
    if len(moov) != 1:
        return data
    a, b, e = moov[0]
    new = box(b'\xa9lyr', box(b'data', struct.pack('>II', 1, 0) + text.encode('utf-8')))
    made = box(b'moov', inside(data[b:e], [b'udta', b'meta', b'hdlr', b'ilst', b'\xa9lyr'], new))
    if e == len(data):
        return data[:a] + made
    return data[:a + 4] + b'free' + data[a + 8:] + made         # the old place stays as empty room, so no address of the sound changes


def with_words(path, data):
    """data = the song at `path` on the PC"""
    try:
        with open(os.path.splitext(path)[0] + '.lrc', 'rb') as f:
            raw = f.read((1 << 20) + 1)
        text = decode(raw).strip('\0\ufeff \r\n')
        if not text or len(raw) > 1 << 20:
            return data
        if path.lower().endswith('.m4a'):
            return m4a(data, text)
        if path.lower().endswith(('.mp3', '.aac')):
            return id3(data, text)
    except (OSError, ValueError, struct.error, IndexError):     # no such file, or something is not as it should be
        pass
    return data
