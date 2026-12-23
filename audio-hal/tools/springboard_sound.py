"""Give SpringBoard its seven AudioServices imports back (author's RUN37 patch undone,
the RUN43 battery guard stays).

  springboard_sound.py OUT_DIR [--write-kernel]
Reads RUN55 ROOTFS.HFS only. OUT_DIR/SpringBoard = the new executable (apply with
bt-rootfs/tools/replace_in_sd.py). --write-kernel adds it to the kernel's local
manifest as a second accepted SpringBoard (the RUN55 one stays accepted).
"""
import hashlib
import re
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
WORK = Path(__file__).resolve().parents[2]
ROOT = WORK.parent
AU = ROOT / 'source' / 'xnu-hd2' / 'tools' / 'leo-rootfs' / 'audio-unavailable'
sys.path[:0] = [str(WORK / 'wifi-panel' / 'tools'), str(AU)]
import hfs  # noqa: E402
import legacy_sign  # noqa: E402
import patch_springboard as ps  # noqa: E402

PATH = '/System/Library/CoreServices/SpringBoard.app/SpringBoard'
out = Path(sys.argv[1])
old = hfs.Volume(str(ROOT / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS')).read_file(PATH)
before = legacy_sign.verify_legacy(old)
new = bytearray(old)
shim = bytes.fromhex('240a0fe3ff0f4fe31eff2fe1')
assert new[ps.SHIM_OFFSET:ps.SHIM_OFFSET + 12] == shim
for name, at in ps.STUBS.items():
    want = 0xea000000 | (((ps.SHIM_OFFSET - at - 8) >> 2) & 0xffffff)
    assert struct.unpack_from('<I', new, at)[0] == want, name
    new[at:at + 4] = bytes.fromhex('f4fc9fe5')
new[ps.SHIM_OFFSET:ps.SHIM_OFFSET + 12] = bytes(12)
new = bytes(legacy_sign.rehash_existing(new))
after = legacy_sign.verify_legacy(new)
assert before['identifier'] == after['identifier'] and len(new) == len(old)
assert all(after['blobs'].get(k) == v for k, v in before['blobs'].items() if k)
sha, cd = hashlib.sha256(new).digest(), hashlib.sha1(after['blobs'][0]).digest()
out.mkdir(parents=True, exist_ok=True)
(out / 'SpringBoard').write_bytes(new)
print('SpringBoard', len(new), 'sha256', sha.hex(), 'cdhash', cd.hex(), 'changed bytes', sum(a != b for a, b in zip(old, new)))
if '--write-kernel' in sys.argv:
    c = lambda x: '{' + ','.join('0x%02x' % i for i in x) + '}'
    xnu = WORK / 'xnu-hd2' / 'xnu'
    man = xnu / 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoPhotoManifest.inc'
    t = man.read_bytes().decode()
    line = [x for x in t.splitlines() if x.startswith('{"com.apple.springboard"') and c(hashlib.sha256(old).digest())[:40] in x or
            x.startswith('{"com.apple.springboard"') and c(hashlib.sha1(before['blobs'][0]).digest()) in x][0]
    if c(cd) not in t:
        m = re.match(r'(\{"com.apple.springboard",)\{[^}]*\},\{[^}]*\}(,.*)$', line)
        added = m[1] + c(sha) + ',' + c(cd) + m[2]
        t = t.replace(line, line.rstrip(',') + ',\n' + added.rstrip(','))
        man.write_bytes(t.encode())
    integ = xnu / 'security/leo_photos_integrity.c'
    s = integ.read_bytes().decode()
    if 'leo_sb_sound_cd' not in s:
        def r(a, b):
            global s
            assert s.count(a) == 1, a
            s = s.replace(a, b)
        r('static volatile uint32_t leo_registered,', '/* Same SpringBoard with its AudioServices imports restored (springboard_sound.py). */\n'
          'static const unsigned char leo_sb_sound_cd[20]=%s;\nstatic volatile uint32_t leo_registered,' % c(cd))
        r('  if((error=leo_hash_sealed(&leo_seals[i],context,buffer,expected,exact,i)))goto done;\n',
          '  error=leo_hash_sealed(&leo_seals[i],context,buffer,expected,exact,i);\n'
          '  if(error==EACCES&&i==LEO_SPRINGBOARD&&!leo_revoked&&(leo_seals[i].pin=leo_photos_find_approved_image(leo_sb_sound_cd)))\n'
          '   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_seals[i].pin->image_sha256,exact,i);\n'
          '  if(error)goto done;\n')
        r('enum { LEO_MAIN_COUNT=5,', 'enum { LEO_SPRINGBOARD=4,LEO_MAIN_COUNT=5,')
        integ.write_bytes(s.encode())
    print('kernel manifest updated')
