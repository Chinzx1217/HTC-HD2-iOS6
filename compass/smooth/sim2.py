"""sim2.py LOCATIOND [--seeds N] [--trace]   the first seconds after the Compass app opens, and the first turns, on the PC.
Real: Apple's own calibration (akm.py runs the routine out of locationd 1491.92), its heading filter, its rules (read out of the binary):
  * not calibrated -> no heading for 60 values, then only "not calibrated" (figure eight); a new range search is asked from the driver
  * every 20 values while not calibrated: look into compass.db; an entry fits if strength (7 uT) and dip (7 deg) fit; refused if the entries
    of the last minutes scatter by more than 36 uT
Made up: the field (40 uT level, 6 up), the hand, noise 0.8 uT, the phone's own field = what the log of 28 Dec shows at range 0 (x 105),
the real size of a range step (16.4, 17, 18 uT from the same log; the driver counts 16)."""
import math, os, random, statistics as st, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sim
from akm import AKM
RAD = math.pi / 180
STEP = (16.4, 17.0, 18.0)
OWN = (118.0, 10.0, -8.0)            # chip values at range 0, without the earth's field


def hand(kind, rnd):
    """heading(t), pitch(t), roll(t) in degrees"""
    a, p, q, f = rnd.uniform(0, 360), rnd.uniform(10, 35), rnd.uniform(-6, 6), rnd.uniform(0, 6)
    def swing(t):                                   # turns: 1 s still, then 90 degrees in 1.2 s, 0.8 s still, ... four times, then back
        u, k = max(0, t - 1), 0
        n, r = divmod(u, 2.0)
        r = min(r / 1.2, 1)
        r = r * r * (3 - 2 * r)
        done = lambda m: 90 * (m if m <= 6 else 12 - m)
        n = min(n, 11)
        return done(n) + (done(n + 1) - done(n)) * r
    h = (lambda t: a) if kind == 'still' else (lambda t: a + swing(t))
    return h, (lambda t: p + 4 * math.sin(1.1 * t + f)), (lambda t: q + 3 * math.sin(.8 * t + 2 * f))


def field(h, p, q, H=40.0, V=6.0):
    """earth field and up direction in the phone's axes (x right, y top, z out of the glass)"""
    out = []
    for x, y, z in ((-H * math.sin(h * RAD), H * math.cos(h * RAD), V), (0, 0, 1)):
        y, z = y * math.cos(p * RAD) + z * math.sin(p * RAD), -y * math.sin(p * RAD) + z * math.cos(p * RAD)
        x, z = x * math.cos(q * RAD) - z * math.sin(q * RAD), x * math.sin(q * RAD) + z * math.cos(q * RAD)
        out.append((x, y, z))
    return out


def heading(m, u):
    d = sum(a * b for a, b in zip(m, u))
    n = [a - d * b for a, b in zip(m, u)]
    y = [(0, 1, 0)[i] - u[1] * u[i] for i in range(3)]
    e = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])
    return math.degrees(math.atan2(sum(a * b for a, b in zip(y, e)), sum(a * b for a, b in zip(y, n)))) % 360


class Driver:
    """IOS6LeoCompass.h: range, search, what it adds back"""
    def __init__(s, home=None, dac=(0, 0, 0)):
        s.home, s.dac = home, list(home or dac)
        s.base, s.step, s.after = list(home) if home else None, 0, 0
    def reset(s):
        if s.home:
            s.dac, s.step = list(s.home), 0
            return 1                                # one value lost
        if not s.step:
            s.dac, s.step, s.axes = [0, 0, 0], 64, 7
        return 1
    def value(s, t, m, rnd):
        raw = [max(-128, min(127, round(m[i] + OWN[i] + STEP[i] * s.dac[i] + rnd.gauss(0, .8)))) for i in range(3)]
        ends = sum(1 << i for i in range(3) if abs(raw[i]) >= 110)
        if not s.step:
            if ends and t >= s.after:
                s.axes, s.step = ends, 64
                for i in range(3):
                    if ends >> i & 1:
                        s.dac[i] = 0
                return None
            if not ends and s.base is None:
                s.base = list(s.dac)
        elif s.step == 256:
            s.step, s.after = 0, t + 1
            if s.base is None:
                s.base = list(s.dac)
        else:
            for i in range(3):
                if s.axes >> i & 1:
                    s.dac[i] += -s.step if raw[i] > 0 else s.step
            s.step = s.step // 2 if s.step > 1 else 256
            return None
        b = s.base or s.dac
        return [raw[i] - (s.dac[i] - b[i]) * 16 for i in range(3)]


def session(lib, drv, move, end, rnd, db=(), kept=None):
    """-> [(time, heading, level)], entries for compass.db; kept: locationd has run on and knows (bias, level)"""
    cal = AKM(lib)
    if kept:
        cal.set(*kept)
    n, q, cq, sq, shown, out, was, skip, asked = 0, [], [], [], None, [], True, 0, set()
    h, p, r = move
    found, t = [], 0.0
    while t < end:
        t += .025
        m, u = field(h(t - .006), p(t - .006), r(t - .006))
        v = drv.value(t, m, rnd)
        if skip:
            skip -= 1
            continue
        if v is None:
            continue
        n += 1
        q = (q + [v])[-5:]
        mean = [sum(a[i] for a in q) / len(q) for i in range(3)]
        cal.add(*v)
        bias, level = cal.bias()
        if not level and not n % 20:
            spread = max((st.pstdev([e[i] for e in db]) for i in range(3)), default=0) if len(db) > 1 else 0
            best = None
            for e in db if spread <= 36 else ():
                c = [mean[i] - e[i] for i in range(3)]
                size = math.dist(c, (0, 0, 0))
                dip = math.degrees(math.asin(max(-1, min(1, sum(a * b for a, b in zip(c, u)) / size))))
                miss = max(abs(size - math.hypot(40, 6)), abs(dip - math.degrees(math.atan2(6, 40))))
                if miss < 7 and (best is None or miss < best[0]):
                    best = miss, e
            if best:
                cal.set(best[1], 3)
                bias, level = cal.bias()
                cq, sq, shown = [], [], None
        if level and (bias, level) not in asked:
            asked.add((bias, level))
            found.append((t, bias, level))
        now = heading([mean[i] - bias[i] for i in range(3)], u) * RAD
        cq, sq = (cq + [math.cos(now)])[-7:], (sq + [math.sin(now)])[-7:]
        a = math.degrees(math.atan2(sorted(sq)[len(sq) // 2], sorted(cq)[len(cq) // 2])) % 360
        if shown is None:
            shown = a
        else:
            e = abs(sim.wrap(a - shown))
            shown = (shown + math.copysign(sim.r0((1.2 - .4 * (1 + math.cos(e * RAD))) * .75 * e), sim.wrap(a - shown))) % 360
        if was and not level:
            skip = drv.reset()
        was = level > 0
        if level or n > 60:
            out.append((t + .011, shown, level))
    return out, found


def screen(out, new, rnd, end):
    """what the disc shows, 60 a second, None = the notice or nothing. new: needle.inc waits 0.3 s and then stands at the heading"""
    heads, first, first_at, level0 = [], None, None, 0
    for t, a, level in out:
        if level and not level0:
            first = t
        level0 = level
        if not level:
            continue
        if not new or t >= first + .3:
            first_at = first_at or t
            heads.append((t, a))
    if not heads:
        return None, None
    if not new:
        heads.insert(0, (0.0, 0.0))                    # Apple's app turns there from north
    f = sim.app(heads, end, rnd=rnd, plan=18.0, gap=.04)
    return f, first_at


def judge(f, first_at, h, lag=.35):
    """first heading wrong by / seconds with more than 12 degrees wrong / largest way against the turn, from the first heading on"""
    n0 = int(first_at * 60) + 3
    err = [sim.wrap(f[n] - h(n / 60 - lag)) for n in range(n0, len(f))]
    back, k = 0.0, n0
    for n in range(n0, len(f)):                        # the hand turns one way for 13 s, then the other
        way = 1 if n / 60 < 13.2 else -1
        if n == int(13.9 * 60):
            k = n
        if (f[n] - f[k]) * way > 0:
            k = n
        if not 13.0 < n / 60 < 13.9:
            back = max(back, (f[k] - f[n]) * way)
    return first_at, abs(err[0]), sum(abs(e) > 12 for e in err) / 60, back, abs(err[-1])


def main():
    lib = sys.argv[1]
    seeds = int(sys.argv[sys.argv.index('--seeds') + 1]) if '--seeds' in sys.argv else 8
    home, rows = (-7, -1, -1), {}
    for s in range(seeds):
        for fixed in (False, True):
            rnd = random.Random(s)
            old = []                                    # what earlier starts of the phone left in compass.db
            for _k in range(2):
                _o, f = session(lib, Driver(home if fixed else None), hand('turning', rnd), 14, rnd)
                old += [f[-1][1]] if f else []
            for kind in ('turning', 'still'):
                move = hand(kind, rnd)
                o, _f = session(lib, Driver(home if fixed else None), move, 24, rnd, old)
                for new in (False, True):
                    r, at = screen(o, new, random.Random(s), 24)
                    rows.setdefault((kind, fixed, new), []).append(judge(r, at, move[0]) if r else None)
    for (kind, fixed, new), r in sorted(rows.items()):
        got = [x for x in r if x]
        print('%-8s range %-6s library %-4s heading in %d of %d' % (kind, 'fixed' if fixed else 'today', 'new' if new else 'old', len(got), len(r)))
        if got:
            m, w = [st.median(c) for c in zip(*got)], [max(c) for c in zip(*got)]
            print('    first heading after %.1f s (worst %.1f), wrong by %.0f deg (%.0f); more than 12 deg wrong for %.2f s (%.2f); longest way back %.0f deg (%.0f); at the end %.0f (%.0f)'
                  % tuple(x for q in zip(m, w) for x in q))


if __name__ == '__main__':
    main()
