"""report.py NAME [bins MS | tree REGEX [DEPTH] | runs MS]   what the samples of prof.py say. Times are guest milliseconds (1 instruction = 1 ns, not phone time)."""
import bisect
import collections
import pickle
import re
import sys

sys.dont_write_bytecode = True
import names  # noqa: E402

spot, command, first, rows, serial = pickle.load(open(names.HERE + r'\out\%s.pkl' % sys.argv[1], 'rb'))
base, slide = (int(x, 16) for x in spot.split(':'))
N = names.Names(base, slide)
IDLE = r'idle|wfi|wait_for_interrupt'
DETAIL = 'k' in sys.argv
JOBS = [('keyboard on/off', r'setShowsKeyboard|__becomeFirstResponder|_showSearchKeyboard|UIPeripheralHost|UIKeyboard|leo-search look'),
        ('search table add/remove', r'controllerWasActivated|controllerWasDeactivated|addTableView|removeTableView'),
        ('search table contents', r'_updateTableContents|SBSearchController tableView|SBSearchView layout'),
        ('ghost images', r'prepareGhostlyImage'),
        ('icon views made', r'showIconImagesFromColumn'),
        ('icon list recycle', r'setRecyclesIconViews|recycleViewForIcon'),
        ('wallpaper, dimming', r'adjustViewsForTransition'),
        ('rasterise flag', r'setShouldRasterize'),
        ('scroll finished', r'_scrollingDidFinish'),
        ('page control', r'setCurrentPage'),
        ('did scroll, rest', r'SBIconController scrollViewDidScroll'),
        ('touch, gestures', r'UIGestureRecognizer|sendEvent|HandleEvent|HandleTouch'),
        ('draw layers', r'CALayer display|Layer7display|display_if_needed'),
        ('layout', r'layout_if_needed|layoutSublayers'),
        ('commit', r'Context18commit|Transaction6commit|commit_transaction'),
        ('scroll view tick', r'UIScrollView'), ('timer', r'RunLoopDoTimer'), ('dispatch', r'dispatch_')]
memo = {}
from sb_relink import kernel_symbols  # noqa: E402  (tools)
K = sorted((v & ~1, k) for k, v in kernel_symbols(names.HERE + r'\out\mach_kernel-B15a.sys').items())
KA = [k[0] for k in K]


def kern(a):
    i = bisect.bisect_right(KA, a & ~1) - 1
    return K[i][1] if i >= 0 else '?'




def name(a):
    if a not in memo:
        memo[a] = N(a)
    return memo[a]


def who(row):
    t, mode, sp, chain, r0 = row
    if mode[:3] != 'usr' or chain[0] >= 0x80000000:
        f = kern(chain[0])
        return ('idle', '') if re.search(IDLE, f) else ('kernel', f if DETAIL else '')
    s = [name(a) for a in chain]
    if any(x.startswith('SB:') for x in s):
        if 0x2f000000 < sp < 0x30000000 and any('UIApplicationMain' in x for x in s[-6:]):
            text = ' < '.join(s)
            return 'SB main', next((n for n, p in JOBS if re.search(p, text)), 'other')
        return 'SB other thread', ''
    if any('CA6Render' in x or 'CA3OGL' in x or 'CA4OGL' in x or 'hgl' in x for x in s):
        return 'render', ''
    return 'other', ''


out, prev = [], first
for r in rows:
    if r[0] == prev and out:
        continue
    out.append((r[0], (r[0] - prev) / 32.768, *who(r), r))
    prev = r[0]
mode = sys.argv[2] if len(sys.argv) > 2 else 'sum'
if mode == 'sum':
    c = collections.Counter()
    for t, d, w, j, _r in out:
        c[w + (': ' + j if j else '')] += d
    for k, v in c.most_common():
        print('%8.1f ms  %s' % (v, k)) if v > .3 else 0
elif mode == 'bins':
    ms = float(sys.argv[3])
    bins = collections.defaultdict(collections.Counter)
    for t, d, w, j, _r in out:
        bins[int((t - first) / 32.768 / ms)][w + (': ' + j if j else '')] += d
    for b in sorted(bins):
        print('%6d ms  ' % (b * ms) + ', '.join('%s %.0f' % x for x in bins[b].most_common(7) if x[1] >= ms / 40))
elif mode == 'tree':
    depth, c = int(sys.argv[4]) if len(sys.argv) > 4 else 3, collections.Counter()
    for t, d, w, j, r in out:
        if w == 'kernel':
            continue
        s = [name(a) for a in r[3]]
        at = next((i for i, x in enumerate(s) if re.search(sys.argv[3], x)), None)
        if at is not None:
            c[' < '.join(s[max(0, at - depth):at + 1])] += d
    for k, v in c.most_common(45):
        print('%7.1f  %s' % (v, k))
elif mode == 'raw':
    a, b = float(sys.argv[3]), float(sys.argv[4])
    for t, d, w, j, r in out:
        if a <= (t - first) / 32.768 < b and w != 'kernel':
            print('%7.1f %5.1f %s %s | %s' % ((t - first) / 32.768, d, w, j, ' < '.join(name(x) for x in r[3][:int(sys.argv[5])])))
