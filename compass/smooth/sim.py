"""sim.py [--seeds N]   the whole way of the heading on the PC: made-up turning -> AKM8973 (1 uT steps, noise) -> our driver's timing
-> the heading filter of locationd 1491.92 -> the needle animation of Apple's Compass app -> picture. Prints delay, back swings, jerks.

Read out of the binaries (static, not guessed):
 locationd  CompassInterval default 0.025 s. rate = 1/interval. Input: mean of round(rate*0.125) samples. Heading, then MEDIAN of cos and of sin
            apart over round(rate*0.25) values, then step = round(0.75*(1.2-scale*(1+cos e))*e) with scale 0.5, so whole degrees and nothing below 3.4.
            All lengths count SAMPLES: at half the rate the same filter is twice as slow.
 Compass    each new heading: animation from the shown angle to the new one, 0.1 s straight while the direction stays the same,
            0.3 s slow-fast-slow when it starts or turns back. One heading that goes back a degree therefore looks like a stop."""
import bisect
import math
import random
import statistics as st
import sys

RAD = math.pi / 180


def wrap(a):
    return (a + 180) % 360 - 180


def r0(x):          # C round: half away from zero
    return math.copysign(math.floor(abs(x) + 0.5), x)


def driver(truth, end, period, slip, rnd, field=(40.0, -5.0), offset=(2, 14, -20), noise=0.8, stall=0.0):
    """(time iOS gets it, x, y, z) ; one measurement at t+6 ms, ready at t+17 ms; `slip` = tick rounding of the period"""
    t, out = 0.0, []
    while t < end:
        h = truth(t + 0.006) * RAD
        v = (-field[0] * math.sin(h), field[0] * math.cos(h), field[1])
        out.append((t + 0.017 + rnd.uniform(0, 0.002), *[round(v[i] + offset[i] + rnd.gauss(0, noise)) - offset[i] for i in range(3)]))
        t += period + rnd.uniform(0, slip)
        if stall and rnd.random() < stall:
            t += rnd.uniform(0.02, 0.06)
    return out


def locationd(samples, interval=0.025, infilter=0, size=0, scale=0.5):
    rate = 1 / interval
    n_in, n_out = infilter or int(r0(rate * 0.125)), size or int(r0(rate * 0.25))
    q, cq, sq, shown, out = [], [], [], None, []
    for t, x, y, _z in samples:
        q = (q + [(x, y)])[-n_in:]
        mx, my = (sum(p[i] for p in q) / len(q) for i in (0, 1))
        h = math.atan2(-mx, my)
        cq, sq = (cq + [math.cos(h)])[-n_out:], (sq + [math.sin(h)])[-n_out:]
        now = math.degrees(math.atan2(sorted(sq)[len(sq) // 2], sorted(cq)[len(cq) // 2])) % 360
        if shown is None:
            shown = now
        else:
            e = abs(wrap(now - shown))
            step = r0((1.2 - scale * (1 + math.cos(e * RAD))) * 0.75 * e)
            shown = (shown + math.copysign(step, wrap(now - shown))) % 360
        out.append((t, shown))
    return out


def app(heads, end, fps=60, limit=1.0, busy=(0.010, 0.045), rnd=None, plan=0.0, gap=0.0):
    """angle on the screen, one value a picture; continuous (not wrapped).
    busy: time from Apple's reading of the shown angle until the new animation is given away (label text, layout, one weak processor that also
    draws the screen). The old animation runs on meanwhile, the new one starts from the angle that was read: the needle jumps BACK.
    plan > 0: needle.inc instead: a soft pull with this speed, its begin time is the moment of the reading, so nothing jumps.
    gap: needle.inc takes a new heading at most this often"""
    rnd = rnd or random.Random(1)
    acts, a, pos, last, way, free, i = [], None, None, None, 0, 0.0, 0      # acts: (from when on it is on the screen, animation)
    keep = -1.0
    while i < len(heads):
        t = max(heads[i][0] + 0.004, free, keep + gap)
        while i + 1 < len(heads) and heads[i + 1][0] + 0.004 <= t and gap:  # needle.inc: only the newest counts
            i += 1
        h = heads[i][1]
        i += 1
        if last is not None and abs(wrap(h - last)) < limit:
            continue
        given = t + rnd.uniform(*busy)
        free = given
        if pos is None:
            pos = last = h
            acts.append((0.0, ('at', h)))
            a = acts[-1][1]
            continue
        cur, speed = value(a, t)
        to = cur + wrap(h - cur)
        keep = t
        last = h
        if plan:
            a = ('pull', t, cur, to, speed, plan)
        else:
            d = (to > cur) - (to < cur)
            live = way if a[0] == 'at' or t < a[1] + a[4] else 0
            if not d:
                continue
            a = ('move', given, cur, to, 0.1 if live else 0.3, d == live)
            way = d
        acts.append((given, a))
    frames, k = [], 0
    for n in range(int(end * fps)):
        now = n / fps
        while k + 1 < len(acts) and acts[k + 1][0] <= now:
            k += 1
        frames.append(value(acts[k][1], now)[0] if acts else 0.0)
    return frames

def value(a, t):
    """angle and speed"""
    if a[0] == 'at':
        return a[1], 0.0
    if a[0] == 'pull':                                                      # critically damped, no overshoot from rest
        _n, t0, x0, to, v0, w = a
        s = max(0.0, t - t0)
        if s > 8 / w:
            return to, 0.0
        c1, c2 = x0 - to, v0 + w * (x0 - to)
        e = math.exp(-w * s)
        return to + (c1 + c2 * s) * e, (c2 - w * (c1 + c2 * s)) * e
    _n, t0, x0, to, length, straight = a
    f = min(1.0, max(0.0, (t - t0) / length))
    if not straight:
        f = f * f * (3 - 2 * f)
    return x0 + (to - x0) * f, 0.0

def turns():
    def ramp(speed, start=30.0):
        return lambda t: start + speed * min(max(t - 1, 0), 6)

    def hand(t):        # by hand: starts and stops softly, 90 degrees in 1.2 s, rests 1 s
        k, f = divmod(max(t - 1, 0), 2.2)
        f = min(f / 1.2, 1)
        return 30 + 90 * (k + f * f * (3 - 2 * f))
    return {'slow, 10 deg/s': ramp(10), 'middle, 45 deg/s': ramp(45), 'fast, 120 deg/s': ramp(120), 'by hand, 90 deg steps': hand}


def judge(truth, frames, fps, end):
    first = next(f for f in frames if f is not None)
    s = [first if f is None else f for f in frames]
    base = 0.0
    n0 = int(1.2 * fps)
    while s[n0] + base - truth(n0 / fps) > 180:
        base -= 360
    while s[n0] + base - truth(n0 / fps) < -180:
        base += 360
    s = [x + base for x in s]
    lo, hi = int(1.5 * fps), int((end - 1.0) * fps)
    best = min(range(0, int(1.5 * fps)), key=lambda d: sum(abs(s[k] - truth((k - d) / fps)) for k in range(lo + d if lo > d else d, hi)))
    back, top, size = 0, s[lo], 0.0
    swinging = False
    for x in s[lo:hi]:
        if x > top:
            top, swinging = x, False
        elif top - x > 0.5:
            size = max(size, top - x)
            back += not swinging
            swinging = True
    v = [(s[k + 1] - s[k]) * fps for k in range(lo, hi)]
    want = [(truth((k + 1 - best) / fps) - truth((k - best) / fps)) * fps for k in range(lo, hi)]
    rough = st.pstdev([p - q for p, q in zip(v, want)])
    top_speed = max(max(want), 1)
    still = sum(1 for p, q in zip(v, want) if q > 0.5 * top_speed and p < 0.2 * q) / max(1, sum(1 for q in want if q > 0.5 * top_speed))
    return best * 1000 / fps, back, size, rough / top_speed * 100, still * 100


def rest(kw_d, kw_l, seeds):
    """phone still: how often the number changes in a minute, and how far off it stays after a turn"""
    n, off = 0, []
    for s in range(seeds):
        rnd = random.Random(900 + s)
        a = rnd.uniform(0, 360)
        h = locationd(driver(lambda t: a if t > 2 else a - 60 * (2 - t) / 2, 12, rnd=rnd, **kw_d), **kw_l)
        tail = [x for t, x in h if t > 4]
        n += sum(1 for p, q in zip(tail, tail[1:]) if abs(wrap(p - q)) >= 1)
        off.append(abs(wrap(st.median(tail) - a)) if max(abs(wrap(x - tail[0])) for x in tail) < 90 else 90)
    return n / seeds / 8 * 60, st.mean(off), max(off)


NEW = dict(infilter=5, size=7, scale=0.4)
CASES = [
    ('today', dict(period=0.050, slip=0.002), {}, {}),
    ('kernel only (25 ms, as iOS asks)', dict(period=0.025, slip=0.0), {}, {}),
    ('kernel + needle', dict(period=0.025, slip=0.0), {}, dict(plan=18.0, gap=0.04)),
    ('kernel + needle + filter values', dict(period=0.025, slip=0.0), NEW, dict(plan=18.0, gap=0.04)),
    ('an iPhone 3GS (quick app)', dict(period=0.025, slip=0.0), {}, dict(busy=(0.002, 0.004))),
]


def main():
    seeds = int(sys.argv[sys.argv.index('--seeds') + 1]) if '--seeds' in sys.argv else 12
    cases = CASES
    if '--tune' in sys.argv:
        cases = CASES + [('25 ms, pull %.0f gap %.3f' % (w, g), dict(period=0.025, slip=0.0), NEW, dict(plan=w, gap=g))
                         for w in (16.0, 20.0, 25.0, 30.0) for g in (0.0, 0.03, 0.045)]
    for fps in ((60, 30) if '--tune' not in sys.argv else (60,)):
        print('picture rate %d' % fps)
        for name, d, l, p in cases:
            print(' ' + name)
            for turn, truth in turns().items():
                r = []
                for s in range(seeds):
                    rnd = random.Random(s)
                    shift = rnd.uniform(0, 360)
                    f = lambda t: truth(t) + shift      # noqa: B023,E731
                    r.append(judge(f, app(locationd(driver(f, 8, rnd=rnd, stall=0.01, **d), **l), 8, fps, rnd=rnd, **p), fps, 8))
                m = [st.mean(c) for c in zip(*r)]
                print('   %-22s delay %4.0f ms   back swings %4.1f, largest %5.1f deg   uneven %3.0f %%   standing still %3.0f %%'
                      % (turn, m[0], m[1], max(x[2] for x in r), m[3], m[4]))
            print('   %-22s number changes %.0f a minute, stops %.1f deg off (worst %.1f)' % ('phone at rest', *rest(d, l, seeds * 2)))


if __name__ == '__main__':
    main()
