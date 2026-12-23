#!/usr/bin/env python3
"""Delta that puts the HD2 HAL plug-in into the NullHALPlugin.pdev slot.

  hal_slot.py [ROOTFS.HFS] [OUT_DIR]

Reads the image only. Uses work/wifi-panel/tools/rootfs_patch.py plan() with
the bundle path changed: the executable of
/Library/Audio/Plug-Ins/HAL/NullHALPlugin.pdev is replaced in place (same
extents; only its bytes and the 8-byte logical size change), Info.plist and
_CodeSignature stay as they are. Writes ROOTFS-DELTA.json and
ROOTFS-INVERSE.json (apply with the author's apply_delta_file.py, or
rootfs_patch.py apply for an SD card / sector delta).
Defaults: RUN55/BOOT/ios6/ROOTFS.HFS, work/audio-hal/out/null-slot.
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
HAL = HERE.parent
ROOT = HAL.parents[1]
SLOT = '/Library/Audio/Plug-Ins/HAL/NullHALPlugin.pdev'

sys.path.insert(0, str(ROOT / 'work' / 'wifi-panel' / 'tools'))
spec = importlib.util.spec_from_file_location('rootfs_patch', ROOT / 'work' / 'wifi-panel' / 'tools' / 'rootfs_patch.py')
rp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rp)

if __name__ == '__main__':
    image = sys.argv[1] if len(sys.argv) > 1 else ROOT / 'RUN55' / 'BOOT' / 'ios6' / 'ROOTFS.HFS'
    out = sys.argv[2] if len(sys.argv) > 2 else HAL / 'out' / 'null-slot'
    bundle = HAL / 'out' / 'null' / 'NullHALPlugin.pdev'
    if [p.name for p in bundle.iterdir()] != ['NullHALPlugin']:
        raise SystemExit('run build.py null first; the bundle folder must hold only the executable')
    rp.BUNDLE = SLOT
    rp.plan(image, bundle, out)
