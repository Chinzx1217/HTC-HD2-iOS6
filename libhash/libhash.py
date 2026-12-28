"""libhash.py [write | undo]            two empty places for a later leo-search.dylib in security/leo_photos_integrity.c (no word = look only)
libhash.py show IMAGE                 the two places of a finished mach_kernel or zImage
libhash.py fill IN OUT DYLIB          copy IN to OUT with DYLIB in the first empty place; checks the mark, reads back
libhash.py self                       proves the code hash calculation on the library 04D7F2FA, whose hashes the kernel has
The four libraries the kernel knows already stay. A place counts only with its `used` mark; an empty one matches nothing.
leo-back.dylib needs nothing: the kernel does not pin it, it only looks whether the file is there."""
import hashlib
import os
import struct
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(HERE)
SRC = W + r'\xnu-hd2\xnu\security\leo_photos_integrity.c'
KNOWN = W + r'\winkey\screen\out\leo-search.dylib'
MARK, FREE, USED = b'LEO-LIB-PLACE-1\0', 0x45455246, 0x44455355      # "FREE", "USED"
SIZE = 16 + 4 + 4 + 32 + 20
AFTER = '#include "leo_switches_identity.h"\n'
EDITS = [
    (AFTER, AFTER + '''/* Places for a later leo-search.dylib, filled in the finished image by work/libhash/libhash.py. volatile: read from memory, never turned
 * into instructions. `used` must say USED; anything else matches nothing. Read only, like the rest of this list. */
#define LEO_LIB_USED 0x44455355U
#define LEO_LIB_PLACES 2U
static const volatile struct {char mark[16];uint32_t used,bytes;unsigned char sha256[32],cdhash[20];} leo_lib_places[LEO_LIB_PLACES]={
 {"LEO-LIB-PLACE-1",0x45455246U,0,{0},{0}},{"LEO-LIB-PLACE-1",0x45455246U,0,{0},{0}}};
static int leo_lib_place(unsigned n,unsigned char sha256[32],unsigned char cdhash[20],off_t *bytes)
{
 unsigned k;
 if(n>=LEO_LIB_PLACES||leo_lib_places[n].used!=LEO_LIB_USED||leo_lib_places[n].bytes<4096U)return 0;
 for(k=0;k<32U;k++)sha256[k]=leo_lib_places[n].sha256[k];
 for(k=0;k<20U;k++)cdhash[k]=leo_lib_places[n].cdhash[k];
 *bytes=(off_t)leo_lib_places[n].bytes;return 1;
}
'''),
    (' return leo_equal(hash,leo_search4_cdhash,20)||', ' {unsigned char sha[32],cd[20];off_t bytes;for(i=0;i<LEO_LIB_PLACES;i++)if(leo_lib_place(i,sha,cd,&bytes)&&leo_equal(hash,cd,20))return 1;}\n'
     ' return leo_equal(hash,leo_search4_cdhash,20)||'),
    ('leo_search4_sha256,LEO_SEARCH4_BYTES,i);\n', 'leo_search4_sha256,LEO_SEARCH4_BYTES,i);\n'
     '  if(i==LEO_SEARCH){unsigned n;unsigned char sha[32],cd[20];off_t bytes;\n'
     '   for(n=0;n<LEO_LIB_PLACES&&(error==EACCES||error==EINVAL)&&!leo_revoked;n++)\n'
     '    if(leo_lib_place(n,sha,cd,&bytes))error=leo_hash_sealed(&leo_seals[i],context,buffer,sha,bytes,i);}\n'),
]


def hashes(path):
    d = open(path, 'rb').read()
    magic, _cpu, _sub, _type, ncmds, _size, _flags = struct.unpack_from('<7I', d)
    if magic != 0xFEEDFACE:
        sys.exit('STOP: not a thin 32 bit library: ' + path)
    at = 28
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<2I', d, at)
        if cmd == 0x1D:
            off, length = struct.unpack_from('<2I', d, at + 8)
            sig = d[off:off + length]
            kind, _len, count = struct.unpack_from('>3I', sig)
            assert kind == 0xFADE0CC0
            for i in range(count):
                slot, where = struct.unpack_from('>2I', sig, 12 + 8 * i)
                if slot == 0:
                    m, n = struct.unpack_from('>2I', sig, where)
                    assert m == 0xFADE0C02
                    return len(d), hashlib.sha256(d).digest(), hashlib.sha1(sig[where:where + n]).digest()
        at += size
    sys.exit('STOP: no signature in ' + path)


def places(image):
    out, at = [], image.find(MARK)
    while at >= 0:
        if image[at + 16:at + 20] in (struct.pack('<I', FREE), struct.pack('<I', USED)):
            out.append(at)
        at = image.find(MARK, at + 1)
    if len(out) != 2 or out[1] - out[0] != SIZE:
        sys.exit('STOP: %d places in the image, not two side by side: %s' % (len(out), out))
    return out


def show(image):
    for n, at in enumerate(places(image)):
        used, size = struct.unpack_from('<2I', image, at + 16)
        print('place %d at %#x: %s' % (n + 1, at, 'free' if used == FREE else '%d bytes, sha256 %s, code hash %s' % (size, image[at + 24:at + 56].hex(), image[at + 56:at + 76].hex())))


def self_test():
    size, sha, cd = hashes(KNOWN)
    text = open(W + r'\xnu-hd2\xnu\security\leo_search_identity.h').read().replace(' ', '')

    def listed(b):
        return ','.join('0x%02x' % x for x in b) in text
    ok = listed(sha) and listed(cd) and 'LEO_SEARCH4_BYTES%d' % size in text
    print('04D7F2FA: size, SHA-256 and code hash as in the kernel:', ok)
    if not ok:
        sys.exit(1)


def main(a):
    w = a[0] if a else ''
    if w in ('', 'write', 'undo'):
        raw = open(SRC, 'rb').read()
        t = raw.decode('latin1').replace('\r\n', '\n')
        for old, new in reversed(EDITS) if w == 'undo' else EDITS:
            x, y = (new, old) if w == 'undo' else (old, new)
            if t.count(x) != 1:
                sys.exit('NOTHING WRITTEN: found %d times: %.70r' % (t.count(x), x))
            t = t.replace(x, y)
        print('all %d places found' % len(EDITS))
        if w:
            open(SRC, 'wb').write((t.replace('\n', '\r\n') if b'\r\n' in raw else t).encode('latin1'))
            print('WRITTEN' if w == 'write' else 'UNDONE')
    elif w == 'show':
        show(open(a[1], 'rb').read())
    elif w == 'self':
        self_test()
    elif w == 'fill' and len(a) == 4:
        self_test()
        image = bytearray(open(a[1], 'rb').read())
        size, sha, cd = hashes(a[3])
        free = [at for at in places(image) if struct.unpack_from('<I', image, at + 16)[0] == FREE]
        if not free or any(image[free[0] + 20:free[0] + 76]):
            sys.exit('STOP: no empty place')
        want = MARK + struct.pack('<2I', USED, size) + sha + cd
        image[free[0]:free[0] + SIZE] = want
        with open(a[2], 'wb') as f:
            f.write(image)
        back, before = open(a[2], 'rb').read(), open(a[1], 'rb').read()
        same = len(back) == len(before) and back[:free[0]] == before[:free[0]] and back[free[0] + SIZE:] == before[free[0] + SIZE:]
        if back[free[0]:free[0] + SIZE] != want or not same:
            sys.exit('STOP: read back is wrong')
        show(back)
        print('written, read back, nothing else changed; SHA-256', hashlib.sha256(back).hexdigest().upper())
    else:
        sys.exit(__doc__)


main(sys.argv[1:])
