"""sums.py FILE ...   table from the events glide.py kept: finger up, first step, steps, end, longest time without a new picture until the
first picture after the end of the glide."""
import re
import sys

for f in sys.argv[1:]:
    print(f)
    for part in open(f, encoding='utf-8').read().split('== ')[1:]:
        ev = [(float(m[1]), m[2], m[3]) for m in re.finditer(r'^ *([\d.]+) (\w+)(?: (\w{8}))?$', part, re.M)]
        ups = [t for t, k, _ in ev if k == 'UP']
        if not ups:
            print('  %-34s no finger-up' % part.split('\n')[0])
            continue
        up = ups[-1]
        end = next((t for t, k, _ in ev if k == 'END' and t > up), None)
        steps = [t for t, k, _ in ev if k == 'move' and up < t <= (end or 1e9)]
        pics = [t for t, k, _ in ev if k == 'PICTURE' and t > up]
        last = next((i for i, t in enumerate(pics) if t > (end or 1e9)), len(pics) - 1)
        seen = [up] + pics[:last + 1]
        ticks = [v for t, k, v in ev if k == 'tick' and up < t <= (end or 1e9)]
        took = sum(k == 'taken' and up < t <= (end or 1e9) for t, k, _ in ev)
        print('  %-34s steps %2d  first %s  end %s  longest gap %4.0f  ticks %d taken %d' % (
            part.split('\n')[0], len(steps), '%4.0f' % (steps[0] - up) if steps else 'none', '%4.0f' % (end - up) if end else 'none',
            max((b - a for a, b in zip(seen, seen[1:])), default=0), len(ticks), took))
