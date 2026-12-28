"""Programs for 32-bit ARM: which processor, which iOS, encrypted or not, does the signature fit the pages; an ad-hoc signature for unsigned ones.

iOS runs a page of a program only if it has the SHA-1 that the program's own code directory names. A file whose pages do not have it was
changed after signing: it could not run, and it is refused. Nothing is decrypted here and no signature of anybody else is made."""
import hashlib
import struct

MAGIC, FAT, FAT64 = 0xFEEDFACE, 0xCAFEBABE, 0xCAFEBABF
NAMES = {(12, 6): 'armv6', (12, 9): 'armv7', (12, 11): 'armv7s', (12, 12): 'armv7k', (0x100000C, 0): 'arm64', (7, 3): 'i386', (0x1000007, 3): 'x86_64'}


class Refused(Exception):
    """word = name of the text to show"""

    def __init__(self, word, *more):
        super().__init__(word, *more)
        self.word, self.more = word, more


def is_program(data):
    if len(data) < 28:
        return False
    if data[:4] in (b'\xce\xfa\xed\xfe', b'\xcf\xfa\xed\xfe'):
        return True
    return struct.unpack_from('>I', data)[0] in (FAT, FAT64) and 0 < struct.unpack_from('>I', data, 4)[0] < 20      # a Java class begins alike


def thin(data):
    """the part for this phone: armv7, else armv6"""
    parts = {}
    if data[:4] == b'\xce\xfa\xed\xfe' or data[:4] == b'\xcf\xfa\xed\xfe':
        cpu, sub = struct.unpack_from('<II', data, 4)
        parts[cpu, sub & 0xFFFFFF] = data
    elif struct.unpack_from('>I', data)[0] == FAT:
        for i in range(struct.unpack_from('>I', data, 4)[0]):
            cpu, sub, at, size, _align = struct.unpack_from('>5I', data, 8 + 20 * i)
            if at + size > len(data):
                raise Refused('app_broken')
            parts[cpu, sub & 0xFFFFFF] = data[at:at + size]
    for want in ((12, 9), (12, 6)):
        if want in parts:
            return parts[want]
    raise Refused('app_arch', ', '.join(NAMES.get(k, '%d/%d' % k) for k in sorted(parts)) or '?')


def commands(data):
    if struct.unpack_from('<I', data)[0] != MAGIC:
        raise Refused('app_broken')
    count, size = struct.unpack_from('<II', data, 16)
    p, end, rows = 28, 28 + size, []
    if end > len(data) or count > 4096:
        raise Refused('app_broken')
    for _ in range(count):
        if p + 8 > end:
            raise Refused('app_broken')
        c, n = struct.unpack_from('<II', data, p)
        if n < 8 or p + n > end:
            raise Refused('app_broken')
        rows.append((c, p, n))
        p += n
    return rows


def directories(data, off, size):
    """every code directory of the signature"""
    out = []
    if off + size > len(data) or size < 12:
        raise Refused('app_changed')
    magic, _length, count = struct.unpack_from('>III', data, off)
    if magic != 0xFADE0CC0 or count > 32:
        raise Refused('app_changed')
    for i in range(count):
        slot, at = struct.unpack_from('>II', data, off + 12 + 8 * i)
        if slot == 0 or 0x1000 <= slot < 0x1010:
            n = struct.unpack_from('>I', data, off + at + 4)[0]
            if off + at + n > off + size:
                raise Refused('app_changed')
            out.append(data[off + at:off + at + n])
    return out


def pages_fit(data, cd):
    magic, _n, _version, _flags, hashes, _ident, _special, count, limit = struct.unpack_from('>9I', cd)
    size, kind, _platform, shift = struct.unpack_from('4B', cd, 36)
    make = {1: hashlib.sha1, 2: hashlib.sha256}.get(kind)
    if magic != 0xFADE0C02 or limit > len(data) or not make:
        return False
    page = 1 << shift if shift else max(limit, 1)
    if count != -(-limit // page) or hashes + size * count > len(cd):
        return False
    return all(make(data[i * page:min((i + 1) * page, limit)]).digest()[:size] == cd[hashes + i * size:hashes + (i + 1) * size] for i in range(count))


def ready(data, ident, newest=(6, 1, 6)):
    """(the program as it goes to the phone, what was done: 'kept' or 'signed'); Refused when it cannot run there"""
    data = thin(data)
    sign = None
    for c, p, n in commands(data):
        if c in (0x21, 0x2C) and struct.unpack_from('<I', data, p + 16)[0]:
            raise Refused('app_crypt')
        if c == 0x25:
            v = struct.unpack_from('<I', data, p + 8)[0]
            if (v >> 16, v >> 8 & 255, v & 255) > newest:
                raise Refused('app_ios', '%d.%d' % (v >> 16, v >> 8 & 255))
        if c in (0x32, 0x80000033, 0x80000034):
            raise Refused('app_ios', '13')
        if c == 0x1D:
            sign = p, *struct.unpack_from('<II', data, p + 8)
    if sign:
        found = directories(data, sign[1], sign[2])
        if not found or not all(pages_fit(data, cd) for cd in found):
            raise Refused('app_changed')
        if found[0][37] == 1 and found[0][39] == 12:
            return bytes(data), 'kept'          # as iOS 6 wants it: SHA-1, pages of 4 KB
        raise Refused('app_sign')               # signed by its maker in a newer way; it is not signed again here
    return adhoc(data, ident), 'signed'


def adhoc(data, ident):
    """for programs without any signature, the same one that this port gives its own programs"""
    out = bytearray(data)
    rows, end = commands(out), 28 + struct.unpack_from('<I', out, 20)[0]
    first = len(out)
    for c, p, _n in rows:
        if c == 1:
            for i in range(struct.unpack_from('<I', out, p + 48)[0]):
                at, kind = struct.unpack_from('<I', out, p + 56 + 68 * i + 40)[0], struct.unpack_from('<I', out, p + 56 + 68 * i + 56)[0]
                if at and kind & 255 not in (1, 12, 18):
                    first = min(first, at)
    if end + 16 > first or any(out[end:end + 16]):
        raise Refused('app_unsigned')
    cmd = end
    out[end:end + 16] = struct.pack('<4I', 0x1D, 16, 0, 0)
    struct.pack_into('<II', out, 16, len(rows) + 1, end - 28 + 16)
    out += bytes(-len(out) % 16)
    off, name = len(out), ident.encode('ascii', 'replace') + b'\0'
    count, at = -(-off // 4096), 44 + len(name)
    length = 28 + at + 20 * count + 8
    size = (length + 15) & ~15
    struct.pack_into('<II', out, cmd + 8, off, size)
    for c, p, _n in commands(out):
        if c == 1 and bytes(out[p + 8:p + 24]).rstrip(b'\0') == b'__LINKEDIT':
            start = struct.unpack_from('<I', out, p + 32)[0]
            struct.pack_into('<I', out, p + 36, off + size - start)
            struct.pack_into('<I', out, p + 28, (off + size - start + 4095) & ~4095)
            break
    else:
        raise Refused('app_unsigned')
    cd = struct.pack('>9I4BI', 0xFADE0C02, at + 20 * count, 0x20001, 2, at, 44, 0, count, off, 20, 1, 0, 12, 0) + name
    cd += b''.join(hashlib.sha1(out[i * 4096:min((i + 1) * 4096, off)]).digest() for i in range(count))
    blob = struct.pack('>7I', 0xFADE0CC0, length, 2, 0, 28, 0x10000, 28 + len(cd)) + cd + struct.pack('>II', 0xFADE0B01, 8)
    out += blob.ljust(size, b'\0')
    assert pages_fit(out, cd)
    return bytes(out)
