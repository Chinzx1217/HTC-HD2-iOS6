"""make_table.py   writes leo_wheel_table.h: a wheel of 12 round-ended spokes, 37 points wide as on an iPhone, for the 320x480 picture that the
panel shows at 480x800. x is stretched 1.5, y 1.6667 there, so the table is 0.9 as tall as wide: round on the glass.
Own drawing: spokes by geometry, no file of Apple's."""
import math
import os
W, H, N, S = 40, 36, 12, 8
IN, OUT, HALF = 9.0, 17.0, 1.5          # points from the middle: ends of a spoke's line, half its width. 2*(OUT+HALF) = 37


def spoke(x, y):
    """of a point (points of the glass) inside a spoke: its number clockwise from the top, else -1"""
    for k in range(N):
        a = 2 * math.pi * k / N
        dx, dy = math.sin(a), -math.cos(a)
        t = max(IN, min(OUT, x * dx + y * dy))
        if math.hypot(x - t * dx, y - t * dy) <= HALF:
            return k
    return -1


def main():
    rows = []
    for j in range(H):
        row = []
        for i in range(W):
            hit = [0] * N
            for b in range(S):
                for a in range(S):
                    k = spoke(i + (a + .5) / S - W / 2, (j + (b + .5) / S - H / 2) * (800 / 480) / (480 / 320))
                    if k >= 0:
                        hit[k] += 1
            best = max(range(N), key=lambda k: hit[k])
            assert sum(1 for v in hit if v) <= 1, 'two spokes in one pixel'
            row.append(best << 8 | round(hit[best] * 255 / (S * S)) if hit[best] else 0)
        rows.append('{' + ','.join(str(v) for v in row) + '}')
    text = '/* made by work/wheel/make_table.py: spoke number << 8 | how much of the pixel it covers */\n#define LEO_WHEEL_W %dU\n#define LEO_WHEEL_H %dU\n' \
           '#define LEO_WHEEL_SPOKES %dU\nstatic const unsigned short leo_wheel_table[LEO_WHEEL_H][LEO_WHEEL_W]={\n%s\n};\n' % (W, H, N, ',\n'.join(rows))
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'leo_wheel_table.h'), 'w', newline='\n') as f:
        f.write(text)


main()