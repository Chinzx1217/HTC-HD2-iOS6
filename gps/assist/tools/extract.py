"""extract.py   copies Apple's locationd and wifid with their job files out of RUN55's ROOTFS.HFS (only read) to assist\\private.
private is Apple's property and never leaves this PC (not to GitHub, not to a release)."""
import ctypes
import hashlib
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
WORK = HERE.parents[1]
sys.path.insert(0, str(WORK / 'tools'))
import cachesym as cs  # noqa: E402

OUT = HERE / 'private'
OUT.mkdir(exist_ok=True)
vol = cs.vol
by = {r['cnid']: r for r in vol.records().values()}


def path(r):
    out = []
    while r and r['cnid'] != 2:
        out.append(r['name'])
        r = by.get(r['parent'])
    return '/' + '/'.join(reversed(out))


for r in by.values():
    if r['type'] != 2:
        continue
    p = path(r)
    low = p.lower()
    if ('locationd' in low or 'corelocation' in low or low.endswith(('/wifid', 'com.apple.wifid.plist', 'com.apple.wifi.plist')) or 'apple80211' in low
            or 'mobilewifi' in low) and '.lproj' not in low:
        d = vol.data_fork(r).read()
        q = OUT / p[1:].replace('/', '__')
        q.write_bytes(d)
        print(len(d), hashlib.sha256(d).hexdigest()[:16], p)
