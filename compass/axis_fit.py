"""axis_fit.py LOG [LOG ...]      which leo_cmap fits, from serial output of `accel` and `compass` typed in turn
axis_fit.py --selftest           the same maths on made-up phones
Only reads. Wants 12 or more pairs with the phone held in very different positions (flat, face down, on each edge, tilted).
How: the angle between the field and gravity is the same in every position, and so is the strength of the field; only the
right axis map and the right fixed error (hard iron) make both true. The accelerometer map is known good (seen on the phone).
A map and its exact opposite fit equally well; of the two the one that is a plain rotation of a right-handed chip is printed,
so check the printed heading once against a real compass."""
import itertools
import math
import random
import re
import sys

import numpy as np

MAPS = {}
for p in itertools.permutations(range(3)):
    for s in itertools.product((1, -1), repeat=3):
        m = np.zeros((3, 3))
        for i in range(3):
            m[i, p[i]] = s[i]
        if np.linalg.det(m) > 0:
            MAPS[''.join(str(p[i] + (1 if s[i] > 0 else 4)) for i in range(3))] = m


def heading(acc, mag):
    """where the top edge (y) points, tilt taken out; acc and mag in iOS axes, acc = gravity direction"""
    d = acc / np.linalg.norm(acc)
    east = np.cross(d, mag)
    north = np.cross(east / np.linalg.norm(east), d)
    return math.degrees(math.atan2(east[1] / np.linalg.norm(east), north[1])) % 360


def fit(pairs):
    """[(rms in uT, map, fixed error in chip axes, strength, dip)], best first"""
    acc = np.array([a / np.linalg.norm(a) for a, _ in pairs], float)
    raw = np.array([r for _, r in pairs], float)
    size, out = 90.0, []
    for name, m in MAPS.items():
        u, n = acc @ m, len(raw)                    # gravity in chip axes
        rows = np.vstack([np.hstack([u, np.ones((n, 1)), np.zeros((n, 1))]),
                          np.hstack([2 * raw / size, np.zeros((n, 1)), np.ones((n, 1))])])
        want = np.concatenate([(raw * u).sum(1), (raw * raw).sum(1) / size])
        x, _res, rank, _s = np.linalg.lstsq(rows, want, rcond=None)
        rms = math.sqrt(((rows @ x - want) ** 2).mean())
        strength = math.sqrt(max(0.0, x[4] * size + x[:3] @ x[:3]))
        dip = math.degrees(math.asin(max(-1, min(1, x[3] / strength)))) if strength else 0
        out.append((rms if rank == 5 else 999.0, name, x[:3], strength, dip))
    return sorted(out, key=lambda t: t[0])


def read(paths):
    pairs, acc, mag = [], None, None
    for path in paths:
        for line in open(path, encoding='latin1'):
            m = re.search(r'(accel|compass) raw x=(-?\d+) y=(-?\d+) z=(-?\d+) +ios x=(-?\d+) y=(-?\d+) z=(-?\d+).*?(\d+) ms ago', line)
            if not m or int(m[8]) > 700:
                continue
            if m[1] == 'accel':
                acc = np.array([int(x) for x in m.group(5, 6, 7)], float)
            else:
                mag = np.array([int(x) for x in m.group(2, 3, 4)], float)
            if acc is not None and mag is not None:
                if 200 < np.linalg.norm(acc) < 320 and abs(mag).max() < 110:      # held still, not at the end of the range
                    pairs.append((acc, mag))
                acc = mag = None
    return pairs


def selftest():
    rnd, right, worst, closest = random.Random(5), 0, 0.0, 99.0
    for name, m in MAPS.items():
        for dip in (-12, 30, 65):
            f = 45 * np.array([0, math.cos(math.radians(dip)), -math.sin(math.radians(dip))])         # east, north, up
            bias = np.array([rnd.uniform(-45, 45) for _ in range(3)])
            pairs, truth = [], []
            for _ in range(20):
                a, t, r = (rnd.uniform(0, 2 * math.pi) for _ in range(3))
                rz = np.array([[math.cos(a), math.sin(a), 0], [-math.sin(a), math.cos(a), 0], [0, 0, 1]])
                rx = np.array([[1, 0, 0], [0, math.cos(t), -math.sin(t)], [0, math.sin(t), math.cos(t)]])
                ry = np.array([[math.cos(r), 0, math.sin(r)], [0, 1, 0], [-math.sin(r), 0, math.cos(r)]])
                turn = ry @ rx @ rz                                                                    # world to phone
                g = np.round(256 * (turn @ [0, 0, -1]) + [rnd.gauss(0, 4) for _ in range(3)])
                chip = np.round(m.T @ (turn @ f) + bias + [rnd.gauss(0, 0.7) for _ in range(3)])
                pairs.append((g, chip))
                y = turn.T @ [0, 1, 0]
                truth.append((math.degrees(math.atan2(y[0], y[1])) % 360, math.hypot(y[0], y[1])))
            got = fit(pairs)
            right += got[0][1] == name
            closest = min(closest, got[1][0] / got[0][0])
            for (g, chip), (want, flat) in zip(pairs, truth):
                if flat > 0.5:
                    worst = max(worst, abs((heading(g, MAPS[got[0][1]] @ (chip - got[0][2])) - want + 180) % 360 - 180))
            assert abs(got[0][4] - dip) < 5
    print('%d of %d made-up phones: right map; second best fits at least %.1f times worse; largest heading error %.1f degrees'
          % (right, 3 * len(MAPS), closest, worst))
    return right == 3 * len(MAPS)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == '--selftest':
        sys.exit(0 if selftest() else 'FAILED')
    data = read(sys.argv[1:])
    if len(data) < 8:
        sys.exit('only %d usable pairs, 12 or more wanted' % len(data))
    result = fit(data)
    for rms, name, bias, strength, dip in result[:3]:
        print('leo_cmap=%s  misfit %.1f uT  field %.0f uT  dip %.0f  fixed error %s' % (name, rms, strength, dip, np.round(bias).astype(int)))
    print('CLEAR' if result[1][0] > 2 * result[0][0] and result[0][0] < 6 and 20 < result[0][3] < 70 else 'NOT CLEAR: more and more different positions wanted')
    for a, r in data:
        print('raw %s  top edge points to %3.0f' % (r.astype(int), heading(a, MAPS[result[0][1]] @ (r - result[0][2]))))