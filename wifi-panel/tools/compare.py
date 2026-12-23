#!/usr/bin/env python3
"""Compare Windows-built bundles with the binary the author shipped in RUN55.

  compare.py            (after: build.py author --flat ; build.py author)
The shipped binary is ref/HD2WiFiSettings.shipped, read out of ROOTFS.HFS with
  hfs.py ROOTFS.HFS cat /System/Library/PreferenceBundles/HD2WiFiSettings.bundle/HD2WiFiSettings ref/HD2WiFiSettings.shipped
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build  # noqa: E402

P = build.PANEL
ship = (P / 'ref' / 'HD2WiFiSettings.shipped').read_bytes()
build.legacy.verify_legacy(ship)
rows = [('shipped (author, Xcode/macOS)', build.summary(ship))]
for n in ('author-flat', 'author', 'panel'):
    f = P / 'out' / n / 'HD2WiFiSettings.bundle' / 'HD2WiFiSettings'
    if f.exists():
        data = f.read_bytes()
        build.legacy.verify_legacy(data)
        rows.append(('windows ' + n, build.summary(data)))
a = rows[0][1]
for k, v in rows:
    print('==', k)
    print('  bytes', v['bytes'], ' sha256', v['sha256'][:16])
    print('  load commands:', ' '.join(v['load_commands']))
    print('  dylibs:', ', '.join(d.rsplit('/', 1)[1] for d in v['dylibs']))
    print('  __text', v['sections'].get('__text'), ' sections:', ' '.join(sorted(v['sections'])))
    print('  imports %d; vs shipped: extra %s missing %s' % (len(v['imports']), sorted(set(v['imports']) - set(a['imports']))[:12],
                                                             sorted(set(a['imports']) - set(v['imports']))[:12]))
    print('  methods same as shipped:', v['methods'] == a['methods'], ' selectors same:', v['selectors'] == a['selectors'])
    print('  legacy SHA1 ad-hoc signature: verified')
