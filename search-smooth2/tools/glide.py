"""glide.py NAME BASE:SLIDE GUESTMS "touch swipe ..." ...   for every swipe: when the finger lifts, how many vsync messages the page's display link
got and took, the first value of each, the longest time without a new picture, and when the glide ended. Guest clock. Environment: SLOT=1 (default 2), KERNEL=mach_kernel.sys of the running kernel,
PIC=ios6leo_show3_kick with Faster Picture on."""
import os
import re
import socket
import sys
import time

sys.dont_write_bytecode = True
import bp  # noqa: E402
import hd2  # noqa: E402
import names  # noqa: E402

SLOT = int(os.environ.get('SLOT', 2))
name, spot, guest = sys.argv[1:4]
base, slide = (int(x, 16) for x in spot.split(':'))
N = names.Names(base, slide)
own = {v: k for k, v in N.s}
at = {}
for f, k in (('scrollViewDidEndDragging:willDecelerate:', 'UP'), ('scrollViewDidEndDecelerating:', 'END'), ('scrollViewWillBeginDragging:', 'BEGIN'),
             ('scrollViewDidScroll:', 'move')):
    at[own['-[SBIconController %s]' % f] - N.t + base & ~1] = k
PIC = next(a for a, k in names.kernel() if k.strip('_') == os.environ.get('PIC', 'ios7leo_display_present_with_source_release'))
print('picture function %x' % PIC, flush=True)
CB, DI = 0x32d16fb0 + slide, 0x32d16ff8 + slide
at.update({CB: 'tick', DI: 'taken', PIC: 'PICTURE'})
q = hd2.Qmp(4450 + SLOT)
q.cmd('stop')
g = bp.Gdb(4460 + SLOT)
g.ask('?')
probe = own['-[SBIconController adjustViewsForTransition]'] - N.t
good = open(names.W + r'\search-smooth\ref\SpringBoard.bin', 'rb').read()[probe:probe + 16]


def clock():
    return int(re.search(r'ac100000: \S+ 0x(\w+)', q.hmp('xp /2wx 0xac100000'))[1], 16) / 32.768


for a in at:
    assert g.ask('Z0,%x,2' % a) == 'OK', hex(a)
log = open(bp.HERE + r'\out\%s.txt' % name, 'w', encoding='utf-8')


def say(*a):
    print(*a, flush=True)
    print(*a, file=log)


try:
    for command in sys.argv[4:]:
        s = socket.create_connection(('127.0.0.1', 5560 + SLOT), timeout=5)
        s.sendall(command.encode() + b'\r')
        t0, ev, stop = clock(), [], time.time() + 120
        while time.time() < stop:
            g.send('c')
            try:
                g.s.settimeout(40)
                g.recv(40)
            except socket.timeout:
                g.s.sendall(b'\x03')
                g.recv(10)
                break
            t, r = clock(), g.regs()
            pc = r[15] & ~1
            k = at.get(pc)
            if k and (k == 'PICTURE' or g.mem(base + probe, 16) == good):
                ev.append((t - t0, k, r[1]))
            if k:
                g.ask('z0,%x,2' % pc)
                g.ask('s')
                g.ask('Z0,%x,2' % pc)
            if t - t0 > float(guest):
                break
        s.close()
        say('==', command)
        for t, k, v in ev:
            log.write('%8.1f %s%s\n' % (t, k, ' %08x' % v if k == 'tick' else ''))
        log.flush()
        ups = [t for t, k, _ in ev if k == 'UP']
        if not ups:
            say('   no finger-up seen;', len(ev), 'events')
            continue
        up = ups[-1]
        after = [e for e in ev if e[0] > up]
        ends = [t for t, k, _ in after if k == 'END']
        till = ends[0] if ends else 1e9
        moves = [t for t, k, _ in after if k == 'move' and t <= till]
        pics = [up] + [t for t, k, _ in after if k == 'PICTURE' and t <= till + 40]
        ticks = [(t, v) for t, k, v in after if k == 'tick' and t <= till]
        taken = [t for t, k, _ in after if k == 'taken' and t <= till]
        lost = [v for t, v in ticks if not taken or t < taken[0] - 5]
        say('   up %.0f  first step after %s  steps %d  pictures %d  longest gap %.0f  glide ended after %s' % (
            up, '%.0f' % (moves[0] - up) if moves else 'NEVER', len(moves), len(pics) - 1,
            max([b - a for a, b in zip(pics, pics[1:])] or [0]), '%.0f' % (till - up) if ends else 'NOT in the time'))
        say('   ticks %d taken %d; before the first taken one: %d, bit 31 set in %d; first value taken %s' % (
            len(ticks), len(taken), len(lost), sum(v >> 31 for v in lost), next(('%08x' % v for t, v in ticks if taken and t > taken[0] - 5), '-')))
finally:
    for a in at:
        try:
            g.ask('z0,%x,2' % a)
        except (OSError, SystemExit):
            break
    try:
        g.send('D')
        g.recv(5)
    except (OSError, SystemExit):
        pass
    q.cmd('cont')
