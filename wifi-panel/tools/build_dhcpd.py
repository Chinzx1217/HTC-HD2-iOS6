"""Build /usr/local/libexec/leo-wifi-dhcp on Windows, with the status bar icon.

  build_dhcpd.py OUT_DIR      -> OUT_DIR/leo-wifi-dhcp
Signed like the author's (ad-hoc SHA-1, no CMS) plus one entitlement, which
SpringBoard's status bar server asks for.
"""
import hashlib
import plistlib
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build as wb  # noqa: E402

wb.LIBS += ['/usr/lib/libsqlite3.dylib', '/usr/lib/libz.1.dylib']
SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'
IDENT = b'org.htcleo.wifi-dhcp\0'
ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}
LIMIT = 7 * 8192                                      # allocated to the file in the image


def sign(data):
    legacy = wb.legacy
    assert struct.unpack_from('<4I', data) == (0xfeedface, 12, 9, 2)
    out = legacy.add_command(data, struct.pack('<4I', 0x1d, 16, 0, 0))
    off = (len(out) + 15) & ~15
    out += bytes(off - len(out))
    xml = plistlib.dumps(ENTITLEMENTS)
    ent = struct.pack('>II', 0xfade7171, 8 + len(xml)) + xml
    req = struct.pack('>III', 0xfade0c01, 12, 0)      # empty requirement set, slot 2
    pages, special = (off + 4095) // 4096, 5
    ho = 48 + len(IDENT) + 20 * special
    cd = bytearray(struct.pack('>9I4BII', 0xfade0c02, ho + 20 * pages, 0x20100, 2, ho, 48, special, pages, off, 20, 1, 0, 12, 0, 0)
                   + IDENT + bytes(20 * (special + pages)))
    cd[ho - 5 * 20:ho - 4 * 20] = hashlib.sha1(ent).digest()
    cd[ho - 2 * 20:ho - 1 * 20] = hashlib.sha1(req).digest()
    cms = struct.pack('>II', 0xfade0b01, 8)
    parts = [(0, cd), (2, req), (5, ent), (65536, cms)]
    pos = 12 + 8 * len(parts)
    length = pos + sum(len(b) for _s, b in parts)
    size = (length + 15) & ~15
    for c, p, _n in legacy.commands(out):
        if c == 0x1d:
            struct.pack_into('<II', out, p + 8, off, size)
        if c == 1 and bytes(out[p + 8:p + 24]).rstrip(b'\0') == b'__LINKEDIT':
            fileoff = struct.unpack_from('<I', out, p + 32)[0]
            struct.pack_into('<I', out, p + 36, off + size - fileoff)
            struct.pack_into('<I', out, p + 28, (off + size - fileoff + 4095) & ~4095)
    for i in range(pages):
        cd[ho + 20 * i:ho + 20 * (i + 1)] = hashlib.sha1(out[i * 4096:min((i + 1) * 4096, off)]).digest()
    index, body = b'', b''
    for slot, blob in parts:
        index += struct.pack('>II', slot, pos + len(body))
        body += bytes(blob)
    out += struct.pack('>III', 0xfade0cc0, length, len(parts)) + index + body + bytes(size - length)
    info = legacy.verify_legacy(out)
    assert info['special'] == 5 and set(info['blobs']) == {0, 2, 5, 65536}
    return bytes(out), hashlib.sha1(info['blobs'][0]).hexdigest()


def main():
    out = Path(sys.argv[1])
    stubs = out / 'stubs'
    stubs.mkdir(parents=True, exist_ok=True)
    log, objects = [], []
    for name in ('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c'):
        obj = out / (name + '.o')
        wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-nostdinc', '-marm', '-std=c11', '-ffreestanding',
                '-fno-builtin', '-fPIE', '-fstack-protector-strong', '-Oz', '-Wall', '-Wextra', '-Werror',
                '-I', SRC, '-c', SRC / name, '-o', obj], log)
        objects.append(obj)
    exports, _ = wb.load_index()
    wanted = wb.undefined(objects, log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per_lib = {}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    per_lib.setdefault(wb.LIBS[0], set()).update(('dyld_stub_binder',))
    libs = [wb.make_stub(stubs, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
    unsigned = out / 'leo-wifi-dhcp.unsigned'
    wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-e', '_leo_dhcp_start', '-headerpad', '0x200',
            '-o', unsigned] + objects + libs, log)
    data, cdhash = sign(unsigned.read_bytes())
    assert struct.unpack_from('<I', data, 24)[0] & 0x200000, 'PIE required'
    assert len(data) <= LIMIT, len(data)
    for sym, ordinal in wb.parse(data)['imports']:
        assert wb.parse(data)['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)
    (out / 'leo-wifi-dhcp').write_bytes(data)
    print('%d bytes, %d imports, cdhash %s' % (len(data), len(wanted), cdhash))


main()
