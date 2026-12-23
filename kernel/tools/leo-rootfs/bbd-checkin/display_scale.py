#!/usr/bin/env python3
"""HD2-only iOS 6.1.6 geometry fallback: gated backboardd scale 1.0 -> 1.5.

Stock BKDisplayStartWindowServer reads /chosen display-scale as uint32. This
changes only its absent-property fallback; the chosen integer override and the
existing check-in bridge remain intact. Preserve the input and install only in
the HD2 emulator rootfs, alongside matching screen-dimensions capability data.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess

INPUT_SHA256 = '26a1e5dacf052e1dc2854488b251d0b62d879481ca1cc0b19989f4a17ccc8a4f'
FILE_OFFSET = 0x63f0
VIRTUAL_ADDRESS = 0x73f0
ORIGINAL_INSTRUCTION = bytes.fromhex('87ef108f')
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('bbd_legacy_signature', HERE / 'patch.py')
legacy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(legacy)


def assemble_fallback():
    """Obtain the genuine Thumb NEON instruction from LLVM's assembler."""
    run = subprocess.run(
        ['xcrun', 'clang', '-cc1as', '-triple', 'thumbv7-apple-ios',
         '-target-cpu', 'cortex-a8', '-filetype', 'asm', '-show-encoding', '-'],
        input='.syntax unified\n.thumb\nvmov.f32 d8, #1.5\n',
        capture_output=True, text=True, check=True)
    match = re.search(r'encoding: \[([^\]]+)\]', run.stdout)
    if not match:
        raise ValueError('LLVM did not emit instruction encoding')
    instruction = bytes(int(part.strip(), 16) for part in match[1].split(','))
    if instruction != bytes.fromhex('87ef188f'):
        raise ValueError('unexpected LLVM encoding for Thumb vmov.f32 d8, #1.5')
    return instruction


def patch(original):
    if original[FILE_OFFSET:FILE_OFFSET + 4] != ORIGINAL_INSTRUCTION:
        raise ValueError('fallback instruction occupied or wrong version; refusing patch')
    if hashlib.sha256(original).hexdigest() != INPUT_SHA256:
        raise ValueError('wrong gated backboardd binary; refusing patch')
    legacy.verify_signature(original)
    out = bytearray(original)
    out[FILE_OFFSET:FILE_OFFSET + 4] = assemble_fallback()
    blobs, hashes, pages, limit = legacy.signature(out)
    cdpos = blobs[0][0]
    page = FILE_OFFSET // 4096
    hashpos = cdpos + hashes + page * 20
    out[hashpos:hashpos + 20] = hashlib.sha1(
        out[page * 4096:min((page + 1) * 4096, limit)]).digest()
    legacy.verify_signature(out)
    permitted = {FILE_OFFSET + 2} | set(range(hashpos, hashpos + 20))
    if any(i not in permitted for i, (a, b) in enumerate(zip(original, out)) if a != b):
        raise ValueError('geometry patch changed bytes outside instruction/page hash')
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original', type=Path, help='preserved run15 gated backboardd (exact SHA-256)')
    ap.add_argument('output', type=Path, help='new HD2-only artifact; must not already exist')
    args = ap.parse_args()
    if args.output.exists():
        ap.error('output already exists; preserve it first')
    original = args.original.read_bytes()
    result = patch(original)
    with args.output.open('xb') as f:
        f.write(result)
    args.output.chmod(0o755)
    blobs, hashes, pages, _ = legacy.signature(result)
    cd = blobs[0][1]
    print(json.dumps({
        'original_sha256': INPUT_SHA256,
        'patched_sha256': hashlib.sha256(result).hexdigest(),
        'length': len(result), 'scope': 'HD2 emulator geometry only',
        'fallback_virtual_address': hex(VIRTUAL_ADDRESS),
        'fallback_file_offset': hex(FILE_OFFSET),
        'old_instruction': ORIGINAL_INSTRUCTION.hex(),
        'new_instruction': result[FILE_OFFSET:FILE_OFFSET + 4].hex(),
        'fallback_scale': 1.5, 'refreshed_code_page': FILE_OFFSET // 4096,
        'signature': 'ad hoc v0x20100 SHA-1; all other slots/bridge bytes retained',
        'code_hashes_sha1': [cd[hashes + n * 20:hashes + (n + 1) * 20].hex()
                             for n in range(pages)],
    }, indent=2))


if __name__ == '__main__':
    main()
