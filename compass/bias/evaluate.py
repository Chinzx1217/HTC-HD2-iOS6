"""evaluate.py LOG [LOG ...]     axis map and fixed error of the compass out of the recorder's file
evaluate.py --commands [SEC]  prints the command list for the measurement (default 75 s); one line = one command
Only reads. The list is `accel read` and `compass read` in turn: both print the newest values AND keep their chip awake for 30 s more.

HOLDING THE PHONE  screen lit all the time (Auto-Lock: Never), no finger on it, 1 m away from the PC, speakers, iron and magnets, on the longest
cable. A new position about every 4 seconds, then really still: flat face up, face down, on each of the four edges, and between these tilted in
all directions, each time turned to another side of the room too. 12 different positions are the least.

Only pairs where the phone was still and which were read with the same DAC setting are used, so a range search in between does no harm.
The maths is axis_fit.py (one folder up): the field has the same strength and the same angle to gravity in every position."""
import collections
import os
import re
import sys

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import axis_fit as af  # noqa: E402

LINE = re.compile(r'(accel|compass) raw x=(-?\d+) y=(-?\d+) z=(-?\d+) +ios x=(-?\d+) y=(-?\d+) z=(-?\d+).*?(\d+) ms ago')
MAP = re.compile(r'\bmap=([1-6]{3})')
STATE = re.compile(r'\bdac=(-?\d+),(-?\d+),(-?\d+) direction=(-?\d+)')


def read(paths):
    """[(gravity before, gravity after, raw, dac)]"""
    out = []
    for path in paths:
        before = mag = dac = None
        searching = False
        for line in open(path, encoding='utf-8', errors='replace'):
            m = LINE.search(line)
            if m and m[1] == 'accel':
                now = np.array([int(x) for x in m.group(5, 6, 7)], float) if int(m[8]) <= 700 else None
                if now is not None and before is not None and mag is not None and dac is not None and not searching:
                    out.append((before, now, mag, dac))
                before, mag, dac, searching = now, None, None, False
            elif m:
                mag = np.array([int(x) for x in m.group(2, 3, 4)], float) if int(m[8]) <= 700 else None
                dac, searching = None, False
            elif mag is not None:
                searching |= '(searching)' in line
                s = STATE.search(line)
                if s and 'COMPASS' not in line:
                    dac = tuple(int(x) for x in s.group(1, 2, 3)) if s[4] == '1' else None
    return out


def usable(rows):
    good = []
    for a, b, raw, dac in rows:
        la, lb = np.linalg.norm(a), np.linalg.norm(b)
        if 225 < la < 290 and 225 < lb < 290 and a @ b / la / lb > 0.995 and abs(raw).max() < 110:      # still: under 6 degrees
            good.append((a / la + b / lb, raw, dac))
    if not good:
        return [], None
    dac = collections.Counter(g[2] for g in good).most_common(1)[0][0]
    return [(g[0], g[1]) for g in good if g[2] == dac], dac


def positions(pairs, degrees=20):
    """how many clearly different attitudes, and how evenly they cover the ball (0 = all in one plane, 0.33 = even)"""
    kept = []
    for a, r in pairs:
        u, w = a / np.linalg.norm(a), r
        if all(np.degrees(np.arccos(np.clip(u @ v, -1, 1))) > degrees or np.linalg.norm(w - x) > 14 for v, x in kept):
            kept.append((u, w))
    spread = np.linalg.eigvalsh(np.cov(np.array([r for _, r in pairs]).T)) if len(pairs) > 3 else np.zeros(3)
    return len(kept), float(spread[0] / max(spread.sum(), 1e-9))


def opposite(name):
    return ''.join(str(int(d) + 3 if d < '4' else int(d) - 3) for d in name)


def main(paths):
    rows = read(paths)
    pairs, dac = usable(rows)
    count, even = positions(pairs)
    print('%d readings, %d usable (still, in range, DAC %s), %d different positions, evenness %.2f' % (len(rows), len(pairs), dac, count, even))
    if len(pairs) < 10 or count < 8:
        print('NOT CLEAR: too few; hold more positions longer. No values printed')
        return 1
    fit = af.fit(pairs)
    # one reading in a jerk or beside iron spoils the fit: drop up to a fifth that fit worst, then once more
    m, bias = af.MAPS[fit[0][1]], fit[0][2]
    miss = [abs(np.linalg.norm(r - bias) - fit[0][3]) for _, r in pairs]
    limit = max(4.0, sorted(miss)[int(len(miss) * 0.8)])
    kept = [p for p, x in zip(pairs, miss) if x <= limit]
    if 10 <= len(kept) < len(pairs):
        pairs, fit = kept, af.fit(kept)
        print('%d readings that do not fit left out' % (len(miss) - len(kept)))
    for rms, name, bias, strength, dip in fit[:3]:
        print('  map %s  misfit %5.1f uT  field %3.0f uT  dip %3.0f  fixed error %s' % (name, rms, strength, dip, np.round(bias).astype(int)))
    used = MAP.findall(''.join(x for p in paths for x in open(p, encoding='utf-8', errors='replace') if 'direction=' in x))     # accel prints a map too
    used = used[-1] if used else '?'
    print('map in use during the measurement:', used)
    for f in fit[1:]:
        if f[1] in (used, opposite(used) if used != '?' else ''):
            print('  that map (or its opposite) misfit %.1f uT' % f[0])
    rms, name, bias, strength, _dip = fit[0]
    clear = fit[1][0] > 2 * rms and rms < 6 and 25 < strength < 60 and even > 0.05
    if not clear:
        print('NOT CLEAR: more different positions, further from iron. The values above are not to be used')
        return 1
    m = af.MAPS[name]
    text = '%d,%d,%d@%d,%d,%d' % (*np.round(bias).astype(int), *dac)
    print('CLEAR')
    print('  live test                  compass bias %s     (from B7 on also: compass map %s)' % (text, name))
    print('  boot arguments             leo_cbias=%s leo_cmap=%s' % (text, name))
    print('  CHECK ONCE against a real compass, phone flat: exactly the wrong way round (180 degrees) = leo_cmap=%s, same leo_cbias' % opposite(name))
    print('magnetic direction of the top edge, for that check:')
    for a, r in pairs:
        if a[2] / np.linalg.norm(a) < -0.94:
            print('  flat, raw %s: %3.0f degrees' % (r.astype(int), af.heading(a, m @ (r - bias))))
    return 0


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        sys.exit(__doc__)
    if sys.argv[1] == '--commands':
        # the recorder types one line and waits 0.7 s, in practice about 0.8 s a line
        print('\n'.join(['accel read', 'compass read'] * round(float(sys.argv[2] if len(sys.argv) > 2 else 75) / 1.6)))
        sys.exit()
    sys.exit(main(sys.argv[1:]))
