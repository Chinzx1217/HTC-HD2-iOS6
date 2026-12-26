#!/usr/bin/env python3
"""Put a rebuilt HD2WiFiSettings.bundle into ROOTFS.HFS on Windows, without
mounting HFS+ and without making a second 1.7 GB image.

Method: every file of the bundle already exists in the RUN55 image and owns
whole allocation blocks (8192 bytes each). As long as the new file is not
larger than what is allocated, replacing it only needs
  - the new bytes written over the old ones in the file's existing extents
    (the slack up to the end of the allocation is zeroed), and
  - the 8-byte logical size in the file's catalog record.
No B-tree node moves, no allocation bitmap or volume header change, so the
volume stays consistent. `plan` never writes to the image: it produces a
delta in the same JSON form as the author's RUN55 ROOTFS-DELTA.json
(offset / old / new runs) plus its inverse, and proves the result by reading
the patched files back through an in-memory overlay.

  rootfs_patch.py plan  ROOTFS.HFS NEW_BUNDLE_DIR OUT_DIR
  rootfs_patch.py apply DELTA.json TARGET_IMAGE     (in place; checks every old byte first)
  rootfs_patch.py apply DELTA.json DISK.img --sd ios6/ROOTFS.HFS
        the same, on ROOTFS.HFS inside the FAT32 partition of a raw disk image
        (emulator card); offsets go through the FAT cluster chain; refuses
        while a qemu-system process is running
  rootfs_patch.py verify TARGET BUNDLE_DIR [--sd ios6/ROOTFS.HFS]   read the bundle back, compare

plan also writes ROOTFS-SECTORS.bin (+ -INVERSE): the delta as whole 512-byte
sectors for a raw writer; format in sectors() below.

`apply` is for the copy on the microSD (or any copy); undo = apply the
INVERSE json. It refuses unless the target has the expected size and every
"old" run matches (or every "new" run already matches = already applied).

Not handled (by design, would need catalog B-tree inserts / block allocation):
new file names, and files that outgrow their allocation.
"""
import hashlib
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hfs  # noqa: E402

BUNDLE = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle'


class Overlay:
    """Read-only file view with pending writes laid over it."""

    def __init__(self, f, writes):
        self.f, self.writes, self.pos = f, sorted(writes), 0

    def seek(self, pos):
        self.pos = pos

    def read(self, n):
        self.f.seek(self.pos)
        data = bytearray(self.f.read(n))
        for off, new in self.writes:
            lo, hi = max(off, self.pos), min(off + len(new), self.pos + len(data))
            if lo < hi:
                data[lo - self.pos:hi - self.pos] = new[lo - off:hi - off]
        self.pos += len(data)
        return bytes(data)


def runs(offset, old, new):
    """Differing byte runs, like the author's delta generator."""
    out, p, n = [], 0, len(old)
    while p < n:
        if old[p] == new[p]:
            p += 1
            continue
        end = p + 1
        while end < n and old[end] != new[end]:
            end += 1
        out.append((offset + p, old[p:end], new[p:end]))
        p = end
    return out


def plan(image, bundle_dir, out_dir):
    image, bundle_dir, out_dir = Path(image), Path(bundle_dir), Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    vol = hfs.Volume(image)
    journaled, clean = vol.journal()
    if not clean:
        raise SystemExit('journal is not empty: mount/unmount the image cleanly first')
    present = {r['name']: r for r in vol.listdir(BUNDLE) if r['type'] == 2}
    patches, files = [], {}
    for path in sorted(bundle_dir.iterdir()):
        new = path.read_bytes()
        rec = present.get(path.name)
        if rec is None:
            raise SystemExit('%s is not in the image bundle: adding files needs a catalog insert (not supported)' % path.name)
        fork = vol.data_fork(rec)
        allocated = fork.blocks * vol.bs
        if len(new) > allocated:
            raise SystemExit('%s: %d bytes do not fit the %d allocated' % (path.name, len(new), allocated))
        old = fork.read()
        if old == new:
            files[path.name] = dict(changed=False, bytes=len(new))
            continue
        padded, pos = new + bytes(allocated - len(new)), 0
        for a, n in fork.extents:
            vol.f.seek(a * vol.bs)
            patches += runs(a * vol.bs, vol.f.read(n * vol.bs), padded[pos:pos + n * vol.bs])
            pos += n * vol.bs
        size_at = vol.catalog_image_offset(rec['catalog_pos'] + 88)
        vol.f.seek(size_at)
        patches += runs(size_at, vol.f.read(8), len(new).to_bytes(8, 'big'))
        files[path.name] = dict(changed=True, old_bytes=len(old), new_bytes=len(new), allocated=allocated,
                                extents=fork.extents, size_field_offset=size_at,
                                new_sha256=hashlib.sha256(new).hexdigest())
    kept = sorted(set(present) - {p.name for p in bundle_dir.iterdir()})
    patches.sort()
    # proof: read everything back through an overlay, the image itself is untouched
    after = hfs.Volume(Overlay(open(image, 'rb'), [(o, n) for o, _old, n in patches]))
    for name, info in files.items():
        got = after.read_file(BUNDLE + '/' + name)
        assert got == (bundle_dir / name).read_bytes(), name
        a, b = present[name], after.lookup(BUNDLE + '/' + name)
        assert a['raw'][:88] == b['raw'][:88] and a['raw'][96:] == b['raw'][96:], 'only the logical size may change'
    for name in kept:
        assert after.read_file(BUNDLE + '/' + name) == vol.data_fork(present[name]).read(), name
    assert len(after.records()) == len(vol.records())
    size = image.stat().st_size
    meta = dict(bytes=size, scope='in-place replacement of existing files of ' + BUNDLE, files=files,
                files_left_as_is=kept, journaled=journaled, journal_clean=clean,
                delta_runs=len(patches), delta_bytes=sum(len(n) for _o, _old, n in patches),
                verified_by_overlay_readback=True, image_modified=False)
    fwd = dict(meta, patches=[dict(offset=o, old=old.hex(), new=new.hex()) for o, old, new in patches])
    inv = dict(bytes=size, scope='inverse', patches=[dict(offset=o, old=new.hex(), new=old.hex()) for o, old, new in patches])
    (out_dir / 'ROOTFS-DELTA.json').write_text(json.dumps(fwd, indent=1) + '\n', newline='\n')
    (out_dir / 'ROOTFS-INVERSE.json').write_text(json.dumps(inv, indent=1) + '\n', newline='\n')
    print(json.dumps(meta, indent=1))
    return meta


SECTOR_MAGIC = b'HD2SECT1'


def sectors(image, delta_path, out_path, inverse=False):
    """Delta as whole 512-byte sectors of ROOTFS.HFS, for a raw writer (USB tool).

    File layout, little endian:
      header 32 bytes: magic 'HD2SECT1', u32 sector size (512), u32 record count,
                       u64 ROOTFS.HFS size in bytes, 8 bytes zero
      record 528 bytes: u64 absolute byte offset in ROOTFS.HFS (multiple of 512),
                        u32 CRC32 of the sector before, u32 CRC32 of the sector after,
                        512 bytes = the complete sector after the change
      records are sorted by offset; the last 32 bytes are the SHA-256 of everything before.
    """
    import struct
    import zlib
    delta = json.loads(Path(delta_path).read_text())
    writes = [(p['offset'], bytes.fromhex(p['old']), bytes.fromhex(p['new'])) for p in delta['patches']]
    touched = sorted({s for off, old, _n in writes for s in range(off // 512, (off + len(old) - 1) // 512 + 1)})
    with open(image, 'rb') as f:
        for off, old, _new in writes:
            f.seek(off)
            assert f.read(len(old)) == old, 'image is not the one the delta was made for'
        after = Overlay(f, [(o, n) for o, _old, n in writes])
        body = bytearray(SECTOR_MAGIC + struct.pack('<IIQQ', 512, len(touched), delta['bytes'], 0))
        for sec in touched:
            f.seek(sec * 512)
            before = f.read(512)
            after.seek(sec * 512)
            now = after.read(512)
            if inverse:
                before, now = now, before
            body += struct.pack('<QII', sec * 512, zlib.crc32(before), zlib.crc32(now)) + now
    body += hashlib.sha256(body).digest()
    Path(out_path).write_bytes(body)
    print('%s: %d sectors, %d bytes' % (out_path, len(touched), len(body)))
    return len(touched), len(body)


def qemu_running():
    import subprocess
    out = subprocess.run(['tasklist', '/FO', 'CSV', '/NH'], capture_output=True, text=True, creationflags=0x08000000).stdout
    return 'qemu-system' in out.lower()


STORAGE = 'HD2DATA.BIN'
STORAGE_STOP = ("""STOP: ios6\\HD2DATA.BIN (permanent storage) is on this card, so ROOTFS.HFS must not be written any more:
the phone would drop the storage, or mix old and new parts of the file system. Nothing was written by this step.
Songs: music\\card_songs.py. Cydia: cydia\\tools\\card_cydia.py. Both write into the storage (persist.open_view).
Or take the storage off first: cydia\\tools\\persist.py remove. That deletes everything the phone kept in it.""")


def storage_there(target, inner=None):
    """True when TARGET (or INNER in a disk image) is a ROOTFS.HFS with the permanent storage HD2DATA.BIN beside it."""
    folder, name = os.path.split((inner or os.path.abspath(target)).replace('\\', '/'))
    if name.upper() != 'ROOTFS.HFS':
        return False
    try:
        if inner:
            import fatfile
            fatfile.FatFile(target, folder + '/' + STORAGE).close()
        else:
            os.stat(folder + '/' + STORAGE)             # not os.path.exists: a read error must not count as "no"
    except FileNotFoundError:
        return False
    return True


def open_target(target, inner, writable):
    """ROOTFS.HFS as a seekable object: a plain file, or INNER inside a FAT32 disk image.
    Refuses to open it for writing while the permanent storage is on the card."""
    if writable and storage_there(target, inner):
        raise SystemExit(STORAGE_STOP)
    if inner:
        import fatfile
        f = fatfile.FatFile(target, inner, writable)
        return f, f.size
    f = open(target, 'r+b' if writable else 'rb')
    if writable and os.environ.get('HD2_UNDO'):         # keep the old bytes, see tools\undo.py
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
        import undo
        f = undo.Journaled(f, os.environ['HD2_UNDO'])
    return f, Path(target).stat().st_size


def apply(delta_path, target, inner=None):
    delta = json.loads(Path(delta_path).read_text())
    if inner and qemu_running():
        raise SystemExit('a qemu-system process is running: not touching its SD image')
    f, size = open_target(target, inner, True)
    if size != delta['bytes']:
        raise SystemExit('target size does not match the delta')
    todo = [(p['offset'], bytes.fromhex(p['old']), bytes.fromhex(p['new'])) for p in delta['patches']]
    end = 0
    for off, old, new in todo:
        if not old or len(old) != len(new) or off < end or off + len(old) > delta['bytes']:
            raise SystemExit('invalid or overlapping delta record')
        end = off + len(old)
    try:
        state = set()
        for off, old, new in todo:                      # check everything before the first write
            f.seek(off)
            have = f.read(len(old))
            state.add('old' if have == old else 'new' if have == new else 'other')
        if state == {'new'}:
            print('already applied')
            return 'already'
        if state != {'old'}:
            raise SystemExit('target does not match the image this delta was made for; nothing written')
        for off, _old, new in todo:
            f.seek(off)
            f.write(new)
        f.flush()
        os.fsync(f.fileno())
        for off, _old, new in todo:
            f.seek(off)
            assert f.read(len(new)) == new
    finally:
        f.close()
    print('applied %d runs' % len(todo))
    return 'applied'


def verify(target, inner, bundle_dir):
    """Read the bundle back out of the (patched) image and compare with a folder."""
    f, _size = open_target(target, inner, False)
    vol = hfs.Volume(f)
    ok = True
    for path in sorted(Path(bundle_dir).iterdir()):
        got = vol.read_file(BUNDLE + '/' + path.name)
        same = got == path.read_bytes()
        ok &= same
        print('%-18s %6d bytes sha256 %s  %s' % (path.name, len(got), hashlib.sha256(got).hexdigest()[:16], 'OK' if same else 'DIFFERENT'))
    print('files+dirs in volume:', len(vol.records()))
    f.close()
    if not ok:
        raise SystemExit('bundle in the image differs from ' + str(bundle_dir))


if __name__ == '__main__':
    a = sys.argv[1:]
    inner = None
    if '--sd' in a:                                     # --sd ios6/ROOTFS.HFS : target is a FAT32 disk image
        i = a.index('--sd')
        inner = a[i + 1]
        del a[i:i + 2]
    if len(a) == 4 and a[0] == 'plan':
        plan(a[1], a[2], a[3])
        for name, inv in (('ROOTFS-SECTORS.bin', False), ('ROOTFS-SECTORS-INVERSE.bin', True)):
            sectors(a[1], Path(a[3]) / 'ROOTFS-DELTA.json', Path(a[3]) / name, inv)
    elif len(a) == 3 and a[0] == 'apply':
        apply(a[1], a[2], inner)
    elif len(a) == 3 and a[0] == 'verify':
        verify(a[1], inner, a[2])
    else:
        raise SystemExit(__doc__)
