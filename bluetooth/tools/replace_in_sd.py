"""Plan an in-place content change of existing files of the rootfs inside a FAT32
disk image or SD drive (reads DISK only; apply with rootfs_patch.py apply ... --sd).

  replace_in_sd.py DISK OUT_DIR /path/in/rootfs=LOCALFILE ...
  replace_in_sd.py DISK OUT_DIR --plist /path/in/rootfs KEY=JSON|KEY=- ...   (edit top level keys, - deletes)
"""
import json
import plistlib
import sys
from pathlib import Path

WORK = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(WORK / 'wifi-panel' / 'tools'))
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

disk, out, args = sys.argv[1], Path(sys.argv[2]), sys.argv[3:]
f, size = rp.open_target(disk, 'ios6/ROOTFS.HFS', False)
vol = hfs.Volume(f)
jobs = []
if args[0] == '--plist':
    path = args[1]
    p = plistlib.loads(vol.read_file(path))
    for kv in args[2:]:
        k, v = kv.split('=', 1)
        if v == '-':
            p.pop(k, None)
        else:
            p[k] = json.loads(v)
    jobs.append((path, plistlib.dumps(p, fmt=plistlib.FMT_BINARY)))
else:
    for a in args:
        path, local = a.split('=', 1)
        jobs.append((path, Path(local).read_bytes()))
patches = []
for path, new in jobs:
    rec = vol.lookup(path)
    fork = vol.data_fork(rec)
    room = fork.blocks * vol.bs
    if len(new) > room:
        raise SystemExit('%s: %d bytes do not fit %d' % (path, len(new), room))
    padded, pos = new + bytes(room - len(new)), 0
    for a, n in fork.extents:
        if not n:
            continue
        vol.f.seek(a * vol.bs)
        patches += rp.runs(a * vol.bs, vol.f.read(n * vol.bs), padded[pos:pos + n * vol.bs])
        pos += n * vol.bs
    at = vol.catalog_image_offset(rec['catalog_pos'] + 88)
    vol.f.seek(at)
    patches += rp.runs(at, vol.f.read(8), len(new).to_bytes(8, 'big'))
    print(path, fork.size, '->', len(new), 'of', room)
patches.sort()
after = hfs.Volume(rp.Overlay(f, [(o, n) for o, _old, n in patches]))
for path, new in jobs:
    assert after.read_file(path) == new, path
out.mkdir(parents=True, exist_ok=True)
for name, inv in (('ROOTFS-DELTA.json', False), ('ROOTFS-INVERSE.json', True)):
    rows = [dict(offset=o, old=(b if inv else a).hex(), new=(a if inv else b).hex()) for o, a, b in patches]
    (out / name).write_text(json.dumps(dict(bytes=size, scope=' '.join(p for p, _ in jobs), patches=rows), indent=1) + '\n', newline='\n')
print(len(patches), 'runs, read-back through overlay OK')
