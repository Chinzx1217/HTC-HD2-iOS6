#!/usr/bin/env python3
"""Sampled seal digests for the leo_seal_fast=1 boot mode.

Reads the sealed files IN PLACE out of ROOTFS.HFS (never copies the image),
re-checks the FULL SHA-256 digests embedded in the kernel source against those
same bytes, and computes the sampled digests that
security/leo_photos_integrity.c:leo_hash_sealed() expects in fast mode.

  seal_sample.py                 check full digests, print the sampled table,
                                 compare it with security/leo_photos_seal_sample.inc
  seal_sample.py --write         also rewrite that .inc (then rebuild the kernel)
  seal_sample.py --no-full       skip the slow full-digest pass
  seal_sample.py --image PATH --xnu PATH

Sampled digest of a file of S bytes (only when S > 4 MiB, else full hash):
  M = S - 2 MiB                      (middle region, starts at 1 MiB)
  n = min(128, M >> 16)              (64 KiB chunks)
  pages = (M - 65536) >> 12
  off[i] = 1 MiB + (((pages * i) // (n - 1)) << 12)       i = 0 .. n-1
  SHA-256( "LEOSAMP1" || le64(S) || [0,1MiB) || chunk 0..n-1 || [S-1MiB,S) )
Everything depends on S alone.  Keep in step with LEO_SAMPLE_* in the C file.
"""
import hashlib, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'work', 'wifi-panel', 'tools'))
import hfs  # noqa: E402

MIN, EDGE, CHUNK, MAXN = 4 << 20, 1 << 20, 65536, 128
TAG = b'LEOSAMP1'
BYTES = r'\{((?:0x[0-9a-fA-F]{2},?){%d})\}'


def unhex(s):
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', s))


def ranges(size):
    """[(offset, length)] hashed in fast mode, or None = full hash."""
    if size <= MIN:
        return None
    mid = size - 2 * EDGE
    n = min(MAXN, mid >> 16)
    pages = (mid - CHUNK) >> 12
    if n < 2 or pages >= 1 << 25:
        return None
    out = [(0, EDGE)]
    out += [(EDGE + (((pages * i) // (n - 1)) << 12), CHUNK) for i in range(n)]
    out.append((size - EDGE, EDGE))
    return out


def sampled(fork):
    r = ranges(fork.size)
    if r is None:
        return None, 0
    h = hashlib.sha256(TAG + struct.pack('<Q', fork.size))
    for off, n in r:
        h.update(fork.read(off, n))
    return h.digest(), sum(n for _, n in r)


def full(fork):
    h, pos = hashlib.sha256(), 0
    while pos < fork.size:
        n = min(1 << 20, fork.size - pos)
        h.update(fork.read(pos, n))
        pos += n
    return h.digest()


def source_seals(xnu):
    """[(path, full_sha256, exact_size or None, code_limit or None)] in leo_seals[] order."""
    sec = os.path.join(xnu, 'security')
    c = open(os.path.join(sec, 'leo_photos_integrity.c'), encoding='utf-8').read()
    for name, want in (('MIN', MIN), ('EDGE', EDGE), ('CHUNK', CHUNK), ('MAXN', MAXN)):
        m = re.search(r'LEO_SAMPLE_%s=(\d+)' % name, c)
        if m and int(m.group(1)) != want:
            sys.exit('LEO_SAMPLE_%s in the C source is %s, tool has %d' % (name, m.group(1), want))
    block = re.search(r'leo_seals\[LEO_SEAL_COUNT\]=\{(.*?)\n\};', c, re.S).group(1)
    paths = re.findall(r'\{"(/[^"]+)"', block)
    paths += re.findall(r'\{"(/[^"]+)"', open(os.path.join(sec, 'leo_photos_sb_seals.inc'), encoding='utf-8').read())
    main_cd = [unhex(x) for x in re.findall(BYTES % 20, re.search(r'leo_main_cd\[.*?\]=\{(.*?)\};', c, re.S).group(1))]
    man = open(os.path.join(xnu, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform',
                            'IOS6LeoPhotoManifest.inc'), encoding='utf-8').read()
    pins = {}
    for sha, cd, _ent, _el, limit in re.findall(
            r'\{"[^"]+",' + BYTES % 32 + ',' + BYTES % 20 + ',' + BYTES % 20 + r',(\d+),(\d+),', man):
        pins[unhex(cd)] = (unhex(sha), int(limit))
    with open(os.path.join(sec, 'leo_photos_cache_identity.inc'), encoding='utf-8') as f:
        head = f.read(4096)
    one = lambda name, text: unhex(re.search(name + r'\[32\]=' + BYTES % 32, text).group(1))
    exact = dict((k, int(v)) for k, v in re.findall(r'i==LEO_(\w+)\)\{expected=\w+;exact=(\d+);', c))
    hdr = open(os.path.join(xnu, 'bsd', 'sys', 'leo_photos_cache_identity.h'), encoding='utf-8').read()
    exact['CACHE'] = int(re.search(r'LEO_PHOTOS_CACHE_FILE_BYTES (\d+)', hdr).group(1))
    out = [(None, pins[cd][0], None, pins[cd][1]) for cd in main_cd]
    out.append((None, one('leo_photos_dyld_file_sha256', head), exact['DYLD'], None))
    out.append((None, one('leo_photos_cache_file_sha256', head), exact['CACHE'], None))
    out.append((None, one('leo_photos_sandboxd_file_sha256', c), exact['SANDBOXD'], None))
    out.append((None, one('leo_photos_axloader_file_sha256', c), exact['AXLOADER'], None))
    dep = open(os.path.join(sec, 'leo_photos_sb_dependencies.inc'), encoding='utf-8').read()
    for sha, _cd, size in re.findall(r'\{' + BYTES % 32 + ',' + BYTES % 20 + r',(\d+)\}', dep):
        out.append((None, unhex(sha), int(size), None))
    if len(out) != len(paths):
        sys.exit('seal table mismatch: %d digests, %d paths' % (len(out), len(paths)))
    return [(p,) + o[1:] for p, o in zip(paths, out)]


def table(rows):
    t = ['/* Generated by work/tools/seal_sample.py --write from ROOTFS.HFS; do not edit.',
         ' * Sampled SHA-256 for leo_seal_fast=1; index = position in leo_seals[]. */',
         'enum { LEO_SAMPLE_COUNT=%d };' % len(rows),
         'static const struct leo_seal_sample leo_seal_samples[LEO_SAMPLE_COUNT]={']
    for index, size, digest, path in rows:
        t.append('/* %s */' % path)
        t.append('{%d,%dULL,{%s}},' % (index, size, ','.join('0x%02x' % b for b in digest)))
    t.append('};')
    return '\n'.join(t) + '\n'


def main(argv):
    opt = lambda k, d: argv[argv.index(k) + 1] if k in argv else d
    image = opt('--image', os.path.join(ROOT, 'RUN55', 'BOOT', 'ios6', 'ROOTFS.HFS'))
    xnu = opt('--xnu', os.path.join(ROOT, 'work', 'xnu-hd2', 'xnu'))
    inc = os.path.join(xnu, 'security', 'leo_photos_seal_sample.inc')
    vol = hfs.Volume(image)                    # opened 'rb', read in place
    print('image %s (%d bytes)' % (image, os.path.getsize(image)))
    bad, rows, total, fast = 0, [], 0, 0
    for index, (path, want, exact, limit) in enumerate(source_seals(xnu)):
        fork = vol.data_fork(vol.lookup(path))
        size_ok = (exact is None or fork.size == exact) and \
                  (limit is None or limit <= fork.size <= limit + 65536)
        if '--no-full' in argv:
            state = 'full:skipped'
        else:
            ok = full(fork) == want
            state = 'full:OK' if ok else 'full:MISMATCH'
            bad += not ok
        bad += not size_ok
        digest, cost = sampled(fork)
        total += fork.size
        fast += cost if digest else fork.size
        print('%2d %10d %-13s %-8s %s %s' % (index, fork.size, state, 'size:OK' if size_ok else 'size:BAD',
              'sampled %d bytes' % cost if digest else 'small: full hash', path))
        if digest:
            rows.append((index, fork.size, digest, path))
    print('bytes read at boot: full mode %d (%.1f MiB), fast mode %d (%.1f MiB)' %
          (total, total / 1048576.0, fast, fast / 1048576.0))
    text = table(rows)
    print(text, end='')
    old = open(inc, encoding='utf-8', newline='').read() if os.path.exists(inc) else None
    if bad:
        sys.exit('FAILED: %d full digest / size mismatches; table not written' % bad)
    if '--write' in argv and old != text:
        open(inc, 'w', encoding='utf-8', newline='').write(text)
        print('wrote', inc)
    else:
        print('%s: %s' % (inc, 'up to date' if old == text else 'DIFFERS (run with --write)'))
        if old != text:
            sys.exit(2)


if __name__ == '__main__':
    main(sys.argv[1:])
