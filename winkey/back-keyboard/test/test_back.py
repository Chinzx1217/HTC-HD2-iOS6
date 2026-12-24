"""test_back.py   runs the finished back-keyboard\\out\\leo-back.dylib (the ARM file itself) on the PC, in the small processor of
search-smooth\\tools\\test_pc.py, with a made-up app around it, next to the library of today (keyvib\\out): whenever no keyboard is
shown, both must send exactly the same messages. It proves the logic and the calling conventions, not how the real UIKit answers."""
import ctypes
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
W = HERE.parents[1]
sys.path.insert(0, str(W / 'search-smooth' / 'tools'))
import test_pc as t  # noqa: E402

NEW = (HERE / 'out' / 'leo-back.dylib').read_bytes()
OLD = (W / 'keyvib' / 'out' / 'leo-back.dylib').read_bytes()
BACK, MS = 0xE3FF81EB, 1000000
SUPER = {'UINavigationBar': 'UIView', 'UINavigationItemButtonView': 'UIView', 'UIWebBrowserView': 'UIView', 'UIWindow': 'UIView'}
ASK = {'activeInstance', 'sharedInstance', 'window', 'isOnScreen', 'delegateAsResponder', 'dismissKeyboard'}


class World(t.World):
    def __init__(self, data, **state):
        t.DATA = data
        self.s = dict(app=True, state=0, ignoring=False, keywindow=True, bar=True, covered=False, safari=False, history=True,
                      impl=True, inwindow=True, onscreen=True, responder=True, refuses=False, missing=())
        self.s.update(state)
        self.now, self.cls, self.obj, self.msgs, self.did = 5000 * MS, {}, {}, [], []
        self.observers, self.callback, self.arrays = [], None, {}
        super().__init__()

    def launch(self):
        assert len(self.observers) >= 2 and self.callback is None
        self.become = next(f for f, n in self.observers if n == 'UIApplicationDidBecomeActiveNotification')
        self.resign = next(f for f, n in self.observers if n == 'UIApplicationWillResignActiveNotification')
        self.call(self.become, 0, 0, 0, 0, 0)
        assert self.callback

    def cf(self, p): return self.text(t.u32(self.mu.mem_read(p + 8, 4), 0))
    def c__CFNotificationCenterAddObserver(self, a): self.observers.append((a[2], self.cf(a[3])))
    def c__sysctlnametomib(self, a): return -1                      # no key vibration in this kernel: that part stays off
    def c__IOServiceMatching(self, a): assert self.text(a[0]) == 'IOHIDEventService'; return 0x700  # noqa: E702
    def c__IOServiceGetMatchingService(self, a): return 0x800
    def c__IONotificationPortCreate(self, a): return 0x900
    def c__IONotificationPortGetRunLoopSource(self, a): return 0x901
    def c__CFRunLoopAddSource(self, a): pass
    def c__CFDictionaryCreate(self, a): return 0x701
    def c__CFDictionarySetValue(self, a): pass
    def c__CFRelease(self, a): pass
    def c__IOObjectRelease(self, a): assert a[0] == 0xa00; self.callback = None  # noqa: E702

    def c__IOServiceAddInterestNotification(self, a):
        self.callback = a[3]
        self.mu.mem_write(a[5], struct.pack('<I', 0xa00))
        return 0

    def c__mach_absolute_time(self, a):
        n = self.now * 3 // 125
        self.mu.reg_write(t.r.UC_ARM_REG_R1, n >> 32)
        return n

    def c__mach_timebase_info(self, a): self.mu.mem_write(a[0], struct.pack('<2I', 125, 3))

    def c____udivdi3(self, a):
        n = (a[0] | a[1] << 32) // (a[2] | a[3] << 32)
        self.mu.reg_write(t.r.UC_ARM_REG_R1, n >> 32)
        return n

    # ---- objects
    def klass(self, name):
        if name not in self.cls:
            self.cls[name] = self.word(0)
        return self.cls[name]

    def new(self, name):
        if name not in self.obj:
            self.obj[name] = self.word(0)
        return self.obj[name]

    KIND = {'window': 'UIWindow', 'bar': 'UINavigationBar', 'button': 'UINavigationItemButtonView', 'web': 'UIWebBrowserView', 'plain': 'UIView'}
    HAS = {'+UIKeyboardImpl': {'activeInstance'}, '+UIPeripheralHost': {'sharedInstance'}, 'impl': {'window', 'dismissKeyboard', 'delegateAsResponder'},
           'host': {'isOnScreen'}, 'bar': {'currentBackButton', '_shouldPopForTouchAtPoint:', '_popForTouchAtPoint:'},
           '+BrowserController': {'sharedBrowserController'}, 'browser': {'goBack', 'tabController'}, 'tabs': {'activeTabDocument'}, 'page': {'canGoBack'}}

    def who(self, p):
        for k, v in self.cls.items():
            if v == p:
                return '+' + k
        return next(k for k, v in self.obj.items() if v == p)

    def c__objc_getClass(self, a):
        n = self.text(a[0])
        return 0 if n in self.s['missing'] or (n == 'BrowserController' and not self.s['safari']) else self.klass(n)

    def c__object_getClass(self, a):
        w = self.who(a[0])
        return a[0] + 4 if w[0] == '+' else self.klass(self.KIND.get(w, 'x-' + w))

    def c__class_getSuperclass(self, a):
        n = SUPER.get(self.who(a[0])[1:])
        return self.klass(n) if n else 0

    def c__class_respondsToSelector(self, a):
        n = next((k for k, v in self.cls.items() if v == a[0]), None)
        if n is None:
            w = self.who(a[0] - 4)
        else:
            w = n[2:] if n[:2] == 'x-' else next(k for k, v in self.KIND.items() if v == n)
        m = self.text(a[1])
        return m in self.HAS.get(w, ()) and m not in self.s['missing']

    def c__CFArrayGetCount(self, a): return len(self.arrays[a[0]])
    def c__CFArrayGetValueAtIndex(self, a): return self.arrays[a[0]][a[1]]

    def note(self, w, m, *more):
        if not (m in ASK and w in ('+UIKeyboardImpl', '+UIPeripheralHost', 'impl', 'host')):
            self.msgs.append((w, m) + more)

    def c__objc_msgSend_stret(self, a):
        w, m, s = self.who(a[1]), self.text(a[2]), struct
        if m == 'bounds':
            self.note(w, m)
            out = s.pack('<4f', *{'button': (0, 0, 50, 30), 'window': (0, 0, 320, 480)}[w])
        else:
            assert m == 'convertPoint:fromView:'
            p = s.unpack('<2f', s.pack('<2I', a[3], a[4]))
            self.note(w, m, p, self.who(a[5]))
            out = s.pack('<2f', p[0] + 5, p[1] + (27 if w == 'window' else 7))
        self.mu.mem_write(a[0], out)

    def c__objc_msgSend(self, a):
        w, m, s = self.who(a[0]), self.text(a[1]), self.s
        self.note(w, m, *([a[2], a[3]] if 'Point' in m or m.startswith('hitTest') else []))
        assert m not in s['missing'], 'called a method that is not there'
        low = 0                                                     # a method returns its BOOL widened (Apple armv7 ABI)
        if (w, m) == ('+UIApplication', 'sharedApplication'): return self.new('app') if s['app'] else 0  # noqa: E701
        if (w, m) == ('app', 'applicationState'): return s['state']  # noqa: E701
        if (w, m) == ('app', 'isIgnoringInteractionEvents'): return low | s['ignoring']  # noqa: E701
        if (w, m) == ('app', 'keyWindow'): return self.new('window') if s['keywindow'] else 0  # noqa: E701
        if m == 'isHidden': return low  # noqa: E701
        if m == 'subviews':
            subs = [self.new('plain')] + ([self.new('bar')] if s['bar'] else []) if w == 'window' else []
            p = self.new('subs of ' + w)
            self.arrays[p] = subs
            return p
        if m == 'currentBackButton': return self.new('button')  # noqa: E701
        if m == 'hitTest:withEvent:': return self.new('plain' if s['covered'] else 'web' if s['safari'] and not s['bar'] else 'button')  # noqa: E701
        if m == 'isDescendantOfView:': return low | (w == 'button')  # noqa: E701
        if m == '_shouldPopForTouchAtPoint:': return low | 1  # noqa: E701
        if m == '_popForTouchAtPoint:': return self.did.append('BACK')  # noqa: E701
        if m == 'superview': return 0  # noqa: E701
        if m == 'sharedBrowserController': return self.new('browser')  # noqa: E701
        if m == 'tabController': return self.new('tabs')  # noqa: E701
        if m == 'activeTabDocument': return self.new('page')  # noqa: E701
        if m == 'canGoBack': return low | s['history']  # noqa: E701
        if m == 'goBack': return self.did.append('PAGE BACK')  # noqa: E701
        if (w, m) == ('+UIKeyboardImpl', 'activeInstance'): return self.new('impl') if s['impl'] else 0  # noqa: E701
        if (w, m) == ('+UIPeripheralHost', 'sharedInstance'): return self.new('host')  # noqa: E701
        if (w, m) == ('impl', 'window'): return self.new('plain') if s['inwindow'] else 0  # noqa: E701
        if (w, m) == ('host', 'isOnScreen'): return low | s['onscreen']  # noqa: E701
        if (w, m) == ('impl', 'delegateAsResponder'): return self.new('plain') if s['responder'] else 0  # noqa: E701
        if (w, m) == ('impl', 'dismissKeyboard'):
            s['onscreen'] = s['refuses']
            return self.did.append('CLOSE')
        raise AssertionError((w, m))

    def press(self, ms=1000, kind=BACK):
        """time passes, then the key: what was done, and every message that is not about the keyboard"""
        self.now += ms * MS
        self.did, self.msgs = [], []
        self.call(self.callback, 0, 0x800, kind, 0)
        return self.did, self.msgs


PLACES = (dict(), dict(bar=False), dict(covered=True), dict(bar=False, safari=True), dict(bar=False, safari=True, history=False), dict(keywindow=False))
GO = [['BACK'], [], [], ['PAGE BACK'], [], []]


def scenes():
    for p in PLACES:
        did, msgs = World(NEW, **p).press()
        assert did == ['CLOSE'] and all(m[0] in ('app', '+UIApplication') for m in msgs), (p, did, msgs)
    yield 'keyboard shown, in %d kinds of places (back button, none, covered, Safari with and without a page before): closed, nothing else' % len(PLACES)
    w = World(NEW)
    assert w.press()[0] == ['CLOSE'] and w.press(200)[0] == [] and w.press(250)[0] == ['BACK'] and w.press(395)[0] == [] and w.press(10)[0] == ['BACK']
    yield 'a bounce within 0.4 s does nothing; the next real press goes back'
    w = World(NEW, refuses=True)
    assert w.press()[0] == ['CLOSE'] and w.press()[0] == ['CLOSE']
    yield 'a field that refuses to end: the press never goes back behind the keyboard'
    n = 0
    no = [dict(onscreen=False), dict(inwindow=False), dict(impl=False), dict(responder=False)]
    no += [dict(missing=(m,)) for m in sorted(ASK) + ['UIKeyboardImpl', 'UIPeripheralHost']]
    for k in no:
        for p, want in zip(PLACES, GO):
            a, b = World(NEW, **{**p, **k}), World(OLD, **{**p, **k})
            for i, ms in enumerate((1000, 200, 250, 1000)):
                x, y = a.press(ms), b.press(ms)
                assert x == y, (k, p, x, y)
                assert i or x[0] == want, (k, p, x)
            n += 1
    yield 'no keyboard, or any class or method missing (%d cases): message for message the same as the library of today' % n
    for k in (dict(state=1), dict(state=2), dict(ignoring=True), dict(app=False)):
        x = World(NEW, **k).press()
        assert x == World(OLD, **k).press() and x[0] == []
    w = World(NEW)
    for kind in (0xE3FF81EC, 0xE3FF81ED, 0xE3FF81EE, 0xE0000010):
        assert w.press(kind=kind) == ([], [])
    w.call(w.resign, 0, 0, 0, 0, 0)
    assert w.callback is None
    w.call(w.become, 0, 0, 0, 0, 0)
    assert w.press()[0] == ['CLOSE']
    yield 'app not in front, screen busy, other messages: nothing; listens again after coming back'


if __name__ == '__main__':
    for line in scenes():
        print('ok  ' + line, flush=True)
    print('ALL OK')
