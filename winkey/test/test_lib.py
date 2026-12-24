"""test_lib.py   runs the finished winkey\\out\\leo-search.dylib (the ARM file itself) on the PC, in the small processor of
search-smooth\\tools\\test_pc.py, with a made-up SpringBoard and kernel around it:
  1. all scenes of search-smooth with the new file: the search page behaves as before
  2. the Windows key: every choice, short and long, lock screen, dark screen, wrong or missing settings
It proves the logic and the calling conventions of our file, not how the real SpringBoard answers."""
import ctypes
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
W = HERE.parent
sys.path.insert(0, str(W / 'search-smooth' / 'tools'))
import test_pc as t  # noqa: E402

t.DATA = (HERE / 'out' / 'leo-search.dylib').read_bytes()
MINE = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\", \"([^\"]+)\"", (HERE / 'src' / 'winkey.c').read_text(encoding='utf-8'))
DOWN, HELD, UP = 0xE3FF81EC, 0xE3FF81ED, 0xE3FF81EE
NONE, SHOT, TORCH, MUTE, LOCK, MEMOS, CAMERA, APP = range(8)
NUM, STR, OTHER = 0x71, 0x72, 0x73                  # CFTypeIDs


class World(t.World):
    kernel = False
    lost = None                                     # index of a method of MINE that has other types
    prefs, torch_prefs = {}, {}

    def __init__(self, *a, **k):
        self.observers, self.did, self.objects, self.callback, self.ready = [], [], {}, None, False
        self.locked = self.dark = False
        self.torch, self.synced = 0, 0
        self.alive = 0                              # CF objects we were given and must give back
        super().__init__(*a, **k)

    def c__CFNotificationCenterAddObserver(self, a):
        assert self.cf(a[3]) == 'UIApplicationDidFinishLaunchingNotification'
        self.observers.append(a[2])
        self.observer = a[2]

    def launch(self):
        assert len(self.observers) == 2
        for fn in self.observers * 2:
            self.call(fn)

    def cf(self, p):
        """a CFSTR of the file"""
        return self.text(t.u32(self.mu.mem_read(p + 8, 4), 0))

    def make(self, value):
        p = self.word(0)
        self.objects[p] = value
        self.alive += 1
        return p

    # ---- the kernel
    def c__sysctlbyname(self, a):
        assert self.text(a[0]) == 'kern.leowinkey'
        if not self.kernel:
            return -1
        if a[1]:
            assert t.u32(self.mu.mem_read(a[2], 4), 0) == 32
            self.mu.mem_write(a[1], struct.pack('<8I', 1, 0, 0, 0, 0, 0, 0, 0))
            return 0
        assert a[4] == 12
        version, key, value = struct.unpack('<3I', self.mu.mem_read(a[3], 12))
        assert version == 1
        if key == 1:
            assert value == 1 and self.callback
            self.ready = True
        else:
            assert (key, value) == (2, 0)
            self.did.append('ringer')
        return 0

    def c__IOServiceMatching(self, a): assert self.text(a[0]) == 'IOHIDEventService'; return self.word(0)  # noqa: E702
    def c__IOServiceNameMatching(self, a): assert self.text(a[0]) == 'leo-torch'; return 0x7000  # noqa: E702
    def c__IOServiceGetMatchingService(self, a): return (0x801 if self.torch is not None else 0) if a[1] == 0x7000 else 0x800
    def c__IONotificationPortCreate(self, a): return 0x900
    def c__IONotificationPortGetRunLoopSource(self, a): assert a[0] == 0x900; return 0x901  # noqa: E702
    def c__CFRunLoopAddSource(self, a): assert a[:2] == [0xaaaa, 0x901]

    def c__IOServiceAddInterestNotification(self, a):
        assert a[:2] == [0x900, 0x800] and self.text(a[2]) == 'IOGeneralInterest'
        self.callback = a[3]

    def c__IORegistryEntryCreateCFProperty(self, a):
        assert a[0] == 0x801 and self.cf(a[1]) == 'level'
        return self.make(self.torch)

    def c__IORegistryEntrySetCFProperties(self, a):
        assert a[0] == 0x801
        self.torch = self.objects[a[1]]['level']
        self.did.append('light %d' % self.torch)

    def c__IOObjectRelease(self, a): assert a[0] == 0x801

    # ---- CoreFoundation
    def c__CFDictionaryCreate(self, a):
        k, v = (t.u32(self.mu.mem_read(p, 4), 0) for p in a[1:3])
        return self.make({self.cf(k): self.objects.get(v)})

    def c__CFDictionarySetValue(self, a): pass
    def c__CFNumberCreate(self, a): return self.make(struct.unpack('<i', self.mu.mem_read(a[2], 4))[0])
    def c__CFStringCreateWithCString(self, a): return self.make(self.text(a[1]))
    def c__CFGetTypeID(self, a): v = self.objects[a[0]]; return NUM if isinstance(v, int) else STR if isinstance(v, str) else OTHER  # noqa: E702
    def c__CFNumberGetTypeID(self, a): return NUM
    def c__CFStringGetTypeID(self, a): return STR

    def c__CFNumberGetValue(self, a):
        self.mu.mem_write(a[2], struct.pack('<i', self.objects[a[0]]))
        return 1

    def c__CFStringGetCString(self, a):
        s = self.objects[a[0]].encode() + b'\0'
        if len(s) > a[2]:
            return 0
        self.mu.mem_write(a[1], s)
        return 1

    def c__CFRelease(self, a):
        if a[0] in self.objects:
            self.alive -= 1
            del self.objects[a[0]]                  # used after this: KeyError

    def c__CFPreferencesAppSynchronize(self, a):
        self.synced += self.cf(a[0]) == 'org.htcleo.hd2settings'
        return 1

    def c__CFPreferencesCopyAppValue(self, a):
        assert self.synced
        d = {'org.htcleo.hd2settings': self.prefs, 'org.htcleo.flashlight': self.torch_prefs}[self.cf(a[1])]
        v = d.get(self.cf(a[0]))
        return 0 if v is None else self.make(v)

    # ---- the runtime and SpringBoard
    def c__objc_getClass(self, a):
        name = self.text(a[0])
        if self.how == 'class' and name == t.ROWS[self.broken][1]:
            return 0
        if not hasattr(self, 'k_' + name):
            setattr(self, 'k_' + name, self.word(0))
        return getattr(self, 'k_' + name)

    def name_of(self, cls):
        return next((k[2:] for k, v in self.__dict__.items() if k.startswith('k_') and v == cls), None)

    def find(self, a, kind):
        row = (kind, self.name_of(a[0]), self.text(a[1]))
        for i, r in enumerate(MINE):
            if r[:3] == row:
                return 0x2000 + i
        return super().find(a, kind)

    def c__method_getTypeEncoding(self, a):
        if a[0] >= 0x2000:
            return self.string(MINE[a[0] - 0x2000][3] + ('x' if a[0] - 0x2000 == self.lost else ''))
        return super().c__method_getTypeEncoding(a)

    def c__objc_msgSend(self, a):
        who, what = self.name_of(a[0]) or a[0], self.text(a[1])
        shared = {('SBScreenShotter', 'sharedInstance'): 0x501, ('SBAwayController', 'sharedAwayController'): 0x502,
                  ('SBUIController', 'sharedInstance'): 0x503, ('UIApplication', 'sharedApplication'): 0x504}
        if (who, what) in shared:
            return shared[who, what]
        if (who, what) == (0x502, 'isDimmed'):
            return 0xffffff00 | self.dark           # only the low byte counts
        if (who, what) == (0x502, 'isLocked'):
            return 0xffffff00 | self.locked
        if (who, what) == (0x501, 'saveScreenshot:'):
            assert a[2] & 255 == 1
            self.did.append('screenshot')
        elif (who, what) == (0x503, 'lockFromSource:'):
            assert a[2] == 0
            self.did.append('lock')
        elif (who, what) == (0x504, 'launchApplicationWithIdentifier:suspended:'):
            assert a[3] & 255 == 0
            self.did.append('open ' + self.objects[a[2]])
        else:
            raise AssertionError((who, what))
        return 0

    # ---- a finger
    def key(self, kind):
        self.call(self.callback, 0, 0x800, kind, 0)

    def press(self, long=False):
        """what happened when it went down, (after half a second,) and when it came up"""
        out = []
        for kind in (DOWN, HELD, UP) if long else (DOWN, UP):
            self.key(kind)
            out.append(self.did)
            self.did = []
        assert self.alive == 1, 'objects left: %d' % self.alive     # the matching dictionary's property list is released, the match itself is taken
        return out


class Phone(World):
    kernel = True


def setup(short=None, long=None, short_app=None, long_app=None, **more):
    w = Phone()
    assert w.ready
    w.alive = 1
    w.prefs = {k: v for k, v in dict(WinShort=short, WinLong=long, WinShortApp=short_app, WinLongApp=long_app).items() if v is not None}
    for k, v in more.items():
        setattr(w, k, v)
    return w


def scenes():
    w = World()
    assert w.callback is None and not w.ready and w.did == []
    yield 'a kernel without the key: nothing is asked for, nothing listens'
    for i in range(len(MINE)):
        class Other(Phone):
            lost = i
        w = Other()
        assert w.callback is None and not w.ready
    yield 'any of the %d methods with other types: off, the page hides its row' % len(MINE)

    w = setup()
    assert w.press() == [[], []] and w.press(True) == [[], [], []] and w.did == []
    yield 'nothing chosen (as today): nothing happens, short or long'
    did = {SHOT: 'screenshot', TORCH: 'light 1', MUTE: 'ringer', LOCK: 'lock', MEMOS: 'open com.apple.VoiceMemos', CAMERA: 'open com.apple.camera', APP: 'open x.y'}
    for n, what in did.items():
        assert setup(n, short_app='x.y').press() == [[what], []], n
        assert setup(n, short_app='x.y').press(True) == [[what], [], []], n
        assert setup(None, n, long_app='x.y').press() == [[], []], n
        assert setup(None, n, long_app='x.y').press(True) == [[], [what], []], n
        assert setup(SHOT, n, long_app='x.y').press() == [[], ['screenshot']], n
        assert setup(SHOT, n, long_app='x.y').press(True) == [[], [what], []], n
    yield 'each of the 7 choices, for a press and for press and hold; never both for one press'

    for n in did:
        w = setup(n, short_app='x.y', locked=True)
        assert w.press() == [[did[n]] if n in (SHOT, TORCH, MUTE) else [], []], n
        w = setup(n, short_app='x.y', locked=True, dark=True)
        assert w.press() == [[did[n]] if n in (TORCH, MUTE) else [], []], n
        w = setup(None, n, long_app='x.y', locked=True)
        assert w.press(True) == [[], [did[n]] if n in (SHOT, TORCH, MUTE) else [], []], n
    yield 'lock screen: screenshot, flashlight and mute only; dark screen: flashlight and mute only; no app ever opens'

    w = setup(TORCH, torch_prefs={'level': 3})
    assert w.press() == [['light 3'], []] and w.press() == [['light 0'], []] and w.press() == [['light 3'], []]
    assert setup(TORCH, torch_prefs={'level': 9}).press() == [['light 1'], []]
    assert setup(TORCH, torch_prefs={'level': 'x'}).press() == [['light 1'], []]
    assert setup(TORCH, torch=None).press() == [[], []]
    yield 'flashlight: on with the brightness of its app, off again; no such service: nothing'

    for bad in (8, -1, 0x7fffffff, 'text', {}):
        assert setup(bad).press() == [[], []], bad
    for app in (None, '', 5, 'x' * 200):
        assert setup(APP, short_app=app).press() == [[], []], app
    assert setup(APP, short_app='x' * 127).press() == [['open ' + 'x' * 127], []]
    yield 'settings that make no sense, an app that is not chosen or has too long a name: nothing'

    w = setup(SHOT, LOCK)
    w.key(UP)
    assert w.did == []
    w.key(HELD)
    w.key(UP)
    assert w.did == []
    w.key(DOWN)
    w.prefs = {'WinShort': MUTE}
    w.key(UP)
    assert w.did == ['screenshot']
    w.did = []
    assert w.press() == [['ringer'], []]
    w.call(w.callback, 0, 0x800, 0xE3FF81EB, 0)         # the back key's message comes here as well
    w.call(w.callback, 0, 0x800, 0xE0000010, 0)
    assert w.did == []
    yield 'half presses, other messages, a choice changed while the key is down: never something wrong'


if __name__ == '__main__':
    t.World = World
    n = sum(1 for _ in t.scenes())
    print('ok  %d scenes of search-smooth: the search page as before' % n)
    for line in scenes():
        print('ok  ' + line)
    print('ALL OK')
