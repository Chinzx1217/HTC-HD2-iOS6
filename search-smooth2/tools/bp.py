"""bp.py NAME BASE:SLIDE GUESTMS "serial command" [HOSTSECONDS]   exact times: breakpoints at the beginning and the return of the jobs in FUNCS, on
emulator 2 through its gdb port (opened with the monitor command gdbserver). The machine stands still at each one, its clock too. Clock: GPT, 30 us steps.
Prints a nested list and sums; out\\NAME.txt keeps it. Only SpringBoard's main thread counts, and the kernel's swaps (a new picture)."""
import collections
import os
import re
import socket
import struct
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(HERE, 'tools'), 'X:/qemu']
import hd2  # noqa: E402
import names  # noqa: E402

SB = '''-[SBIconController scrollViewDidScroll:]
-[SBIconController scrollViewWillBeginDragging:]
-[SBIconController scrollViewDidEndDragging:willDecelerate:]
-[SBIconController scrollViewWillBeginDecelerating:]
-[SBIconController scrollViewDidEndDecelerating:]
-[SBIconController updateCurrentIconListIndexAndVisibility:]
-[SBIconController adjustViewsForTransition]
-[SBIconController _scrollingDidFinish]
-[SBIconController setShouldRasterizeFirstIconList:]
-[SBIconListView showIconImagesFromColumn:toColumn:totalColumns:visibleIconsJitter:]
-[SBIconListView setRecyclesIconViewsWhenNotShowing:]
-[SBIconViewMap recycleViewForIcon:]
-[SBIconViewMap _iconViewForIcon:]
-[SBIconView prepareGhostlyImage]
-[SBSearchController updateResultsIfNecessary]
-[SBSearchController controllerWasActivated]
-[SBSearchController controllerWasDeactivated]
-[SBSearchView setShowsKeyboard:animated:shouldDeferResponderStatus:completionBlock:]
-[SBSearchView __becomeFirstResponder]
-[SBSearchView keyboardDidShow:]
-[SBIconListPageControl setCurrentPage:]'''.split('\n')
CACHE = ['IOMobileFramebuffer:_IOMobileFramebufferVsyncNotifyFunc', 'QuartzCore:__ZN2CA7Display16IOMFBDisplayLink8callbackEP21__IOMobileFramebufferyyyPv',
         'QuartzCore:__ZN2CA7Display11DisplayLink8dispatchEyy', 'QuartzCore:__ZN2CA7Display16IOMFBDisplayLink13update_pausedEv', 'UIKit:-[UIScrollView(Static) _smoothScrollDisplayLink:]',
         'UIKit:-[UIScrollView(Static) _smoothScrollWithUpdateTime:]', 'QuartzCore:__ZN2CA7Context18commit_transactionEPNS_11TransactionE', 'QuartzCore:__ZN2CA5Layer7displayEv',
         'UIKit:-[UITableView layoutSubviews]', 'UIKit:-[UIKeyboardImpl setDelegate:force:]', 'UIKit:-[UIPeripheralHost executeTransition:]',
         'UIKit:-[UIPeripheralHost(UIKitInternal) executeTransition:]', 'UIKit:-[UIApplication sendEvent:]', 'UIKit:-[UIKeyboardLayoutStar showKeyboardWithInputTraits:screenTraits:splitTraits:]',
         'QuartzCore:__ZN2CA6Render7Context16run_updateEv']


class Gdb:
    def __init__(self, port):
        self.s = socket.create_connection(('127.0.0.1', port), timeout=60)
        self.b = b''

    def send(self, t):
        self.s.sendall(b'$' + t.encode() + b'#%02x' % (sum(t.encode()) & 255))

    def recv(self, wait=60):
        self.s.settimeout(wait)
        while True:
            m = re.search(rb'\$([^#]*)#..', self.b)
            if m:
                self.b = self.b[m.end():]
                self.s.sendall(b'+')
                return m[1].decode('latin1')
            d = self.s.recv(65536)
            if not d:
                raise SystemExit('gdb closed')
            self.b += d

    def ask(self, t):
        self.send(t)
        return self.recv()

    def regs(self):
        return struct.unpack('<16I', bytes.fromhex(self.ask('g')[:128]))

    def mem(self, a, n):
        r = self.ask('m%x,%x' % (a, n))
        return b'' if r[:1] == 'E' else bytes.fromhex(r)


def main():
    name, spot, guest, command = sys.argv[1:5]
    limit = float(sys.argv[5]) if len(sys.argv) > 5 else 80
    base, slide = (int(x, 16) for x in spot.split(':'))
    N = names.Names(base, slide)
    at, kern = {}, {}
    few = os.environ.get('FEW')
    if few:
        SB[:] = [x for x in SB if re.search(few, x)]
        CACHE[:] = [x for x in CACHE if re.search(few, x)]
    for a, n in names.kernel():
        if os.environ.get('KERN') and re.search(os.environ['KERN'], n):
            kern[a] = 'K ' + n[:70]
    own = {v: k for k, v in N.s}
    for f in SB:
        if f in own:
            at[own[f] - N.t + base & ~1] = 'SB ' + f
        else:
            print('not there:', f)
    want = set(CACHE)
    for a, n in N.c:
        if n in want:
            at[a + slide] = n
    print('missing in the cache:', want - set(at.values()))
    swap = [k for k in names.kernel() if re.search(r'swapEnd|swap_end|SwapEnd', k[1])]
    q = hd2.Qmp(4452)
    if 'gdb' not in q.hmp('info chardev').lower():
        print(q.hmp('gdbserver tcp:127.0.0.1:4462').strip())
    q.cmd('stop')
    g = Gdb(4462)
    g.ask('?')
    if os.environ.get('SWAP'):
        at[int(os.environ['SWAP'], 16) & ~1] = 'PICTURE'
    else:
        print('kernel swap functions:', swap)
    at.update(kern)
    mark = N.s and open(names.W + r'\search-smooth\ref\SpringBoard.bin', 'rb').read()
    probe = own['-[SBIconController adjustViewsForTransition]'] - N.t
    good = mark[probe:probe + 16]

    def tick():
        return int(re.search(r'ac100000: \S+ 0x(\w+)', q.hmp('xp /2wx 0xac100000'))[1], 16)
    for a in at:
        assert g.ask('Z0,%x,2' % a) == 'OK', hex(a)
    s = socket.create_connection(('127.0.0.1', 5562), timeout=5)
    s.sendall(command.encode() + b'\r')
    first, back, out, end = tick(), collections.defaultdict(list), [], time.time() + limit
    t = first
    try:
        while time.time() < end and (t - first) / 32.768 < float(guest):
            g.send('c')
            try:
                r = g.recv(15)
            except socket.timeout:
                break
            t, reg = tick(), g.regs()
            pc, sp, lr = reg[15] & ~1, reg[13], reg[14] & ~1
            if at.get(pc) == 'PICTURE':
                out.append((t, 'P', 'PICTURE', 0))
            elif pc in kern:
                out.append((t, 'K', kern[pc] + ' %x %x' % (reg[1], reg[2]), 0))
            elif 0x2f000000 < sp < 0x30000000 and g.mem(base + probe, 16) == good:
                if pc in back and back[pc] and back[pc][-1][1] <= sp:
                    f, _sp = back[pc].pop()
                    out.append((t, '<', f, sp))
                    if not back[pc] and pc not in at:
                        g.ask('z0,%x,2' % pc)
                if pc in at:
                    out.append((t, '>', at[pc], sp))
                    if not back[lr] and lr not in at:
                        g.ask('Z0,%x,2' % lr)
                    back[lr].append((at[pc], sp))
            # step over the breakpoint: take it out, one instruction, put it back
            on = pc in at or back.get(pc)
            if on:
                g.ask('z0,%x,2' % pc)
                g.ask('s')
                g.ask('Z0,%x,2' % pc)
    finally:
        g.sock = None
        for a in list(at) + [a for a in back if back[a]]:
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
        s.close()
    show(name, first, out)


def show(name, first, out):
    depth, open_, total, count, lines, last = 0, [], collections.Counter(), collections.Counter(), [], None
    ms = lambda t: (t - first) / 32.768  # noqa: E731
    for t, kind, f, _sp in out:
        if kind == 'P':
            lines.append('%8.1f  PICTURE %s' % (ms(t), '' if last is None else 'after %.0f' % (ms(t) - last)))
            last = ms(t)
        elif kind == 'K':
            lines.append('%8.1f      %s' % (ms(t), f))
        elif kind == '>':
            lines.append('%8.1f %s%s' % (ms(t), '  ' * len(open_), f))
            open_.append((f, t, len(lines) - 1))
        else:
            while open_:
                f0, t0, i = open_.pop()
                if f0 == f:
                    d = (t - t0) / 32.768
                    lines[i] += '   %.2f ms' % d
                    if not any(x[0] == f for x in open_):
                        total[f] += d
                    count[f] += 1
                    break
    with open(HERE + r'\out\%s.txt' % name, 'w', encoding='utf-8') as o:
        o.write('\n'.join(lines))
        o.write('\n\n')
        for f, v in total.most_common():
            o.write('%8.1f ms %4d times  %s\n' % (v, count[f], f))
    print(open(HERE + r'\out\%s.txt' % name, encoding='utf-8').read().split('\n\n')[-1])
    print('%d events' % len(out))


if __name__ == '__main__':
    main()
