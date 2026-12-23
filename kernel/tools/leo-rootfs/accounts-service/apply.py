#!/usr/bin/env python3
"""Apply the exact reviewed Accounts rootfs delta to a NEW LOCAL image only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def apply(source, output, inverse=False):
    source, output = Path(source).resolve(strict=True), Path(output).resolve()
    if output.exists() or not output.parent.is_dir():
        raise ValueError('A new output file in an existing local directory is required')
    if output.is_relative_to('/Volumes') or output.is_relative_to('/dev'):
        raise ValueError('This tool cannot install to a mounted volume or device')
    name = 'ROOTFS-INVERSE.json' if inverse else 'ROOTFS-DELTA.json'
    delta = json.loads(Path(__file__).with_name(name).read_text())
    if source.stat().st_size != delta['bytes'] or sha(source) != delta['input_sha256']:
        raise ValueError('Input image does not match the exact reviewed delta')
    prepared = []
    end = 0
    with source.open('rb') as stream:
        for patch in delta['patches']:
            offset = patch['offset']
            old, new = bytes.fromhex(patch['old']), bytes.fromhex(patch['new'])
            if not old or len(old) != len(new) or offset < end or offset + len(old) > delta['bytes']:
                raise ValueError('Invalid or overlapping delta record')
            stream.seek(offset)
            if stream.read(len(old)) != old:
                raise ValueError('Unexpected original bytes at delta record')
            prepared.append((offset, new))
            end = offset + len(old)
    # Exclusive creation is the no-clobber boundary, even after a long input hash.
    with output.open('x+b') as stream:
        with source.open('rb') as original:
            shutil.copyfileobj(original, stream, length=4 << 20)
        for offset, new in prepared:
            stream.seek(offset)
            stream.write(new)
        stream.flush()
        os.fsync(stream.fileno())
    digest = sha(output)
    if digest != delta['output_sha256']:
        raise ValueError('Output SHA256 mismatch; preserve artifact for investigation')
    return {'output': str(output), 'sha256': digest, 'inverse': inverse,
            'input_unchanged': sha(source) == delta['input_sha256'],
            'physical_sd_written': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source')
    parser.add_argument('output')
    parser.add_argument('--inverse', action='store_true')
    args = parser.parse_args()
    print(json.dumps(apply(args.source, args.output, args.inverse), indent=2))


if __name__ == '__main__':
    main()
