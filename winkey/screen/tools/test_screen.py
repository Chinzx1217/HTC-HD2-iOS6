r"""test_screen.py   the finished out\leo-search.dylib on the PC: every old scene of voice\test\test_panel.py, then the screen choices and the flashlight step."""
import sys, struct, types
from pathlib import Path
sys.dont_write_bytecode = True
S = Path(__file__).resolve().parents[1]
W = S.parents[1]
p = W / 'winkey' / 'test' / 'test_lib2.py'
x = p.read_text(encoding='utf-8')
a = 'if n in (SHOT, TORCH, MUTE, TALK)'
assert x.count(a) == 2
x = x.replace(a, 'if n in (SHOT, TORCH, MUTE, TALK, LOCK)')       # wanted: Turn Screen Off also on the lit lock screen
m = types.ModuleType('test_lib2'); m.__file__ = str(p); sys.modules['test_lib2'] = m
exec(compile(x, str(p), 'exec'), m.__dict__)
sys.path.insert(0, str(W / 'voice' / 'test'))
import test_panel as v
t, old = v.t, m
t.DATA = (S / 'out' / 'leo-search.dylib').read_bytes()
DOWN, HELD, UP = m.DOWN, m.HELD, m.UP
SHOT, TORCH, LOCK, WAKE, BOTH = 1, 2, 4, 9, 10


class Mine:
    screen, step = 0, None

    def launch(self):
        assert len(self.observers) == 6, len(self.observers)                 # + keyvib (no such kernel here, off) + foldername, which finds no such class here and stays off
        for fn in self.observers * 2:
            self.call(fn)

    def find(self, a, kind):
        return 0 if self.name_of(a[0]) == 'SBIconController' and self.text(a[1]) in ('sharedInstance', 'dismissFolderKeyboard') else super().find(a, kind)

    def c__sysctlnametomib(self, a): return -1

    def c__notify_register_check(self, a):
        if self.text(a[0]) == 'org.htcleo.hd2settings.winscreen':
            assert self.ready
            self.mu.mem_write(a[1], struct.pack('<I', 78))
            return 0
        return super().c__notify_register_check(a)

    def c__notify_set_state(self, a):
        if a[0] == 78:
            assert a[1:3] == [1, 0]
            self.screen = 1
            return 0
        return super().c__notify_set_state(a)

    def c__CFDictionaryCreate(self, a):
        k, val = (struct.unpack('<%dI' % a[3], self.mu.mem_read(q, 4 * a[3])) for q in a[1:3])
        return self.make({self.cf(i): self.objects.get(j) for i, j in zip(k, val)})

    def c__IORegistryEntrySetCFProperties(self, a):
        self.step = self.objects[a[1]].get('step')
        return super().c__IORegistryEntrySetCFProperties(a)


class World(Mine, v.World): pass
class Phone(Mine, v.Phone): pass


def scenes():
    s = m.setup
    assert s().screen == 1 and World().screen == 0
    yield 'the page is told of the new choices only when the library hears the key'
    L = ['lock']
    for n, lit, dark in ((WAKE, [], L), (LOCK, L, []), (BOTH, L, L)):
        for locked in (False, True):
            assert s(n, locked=locked).press() == [lit, []] and s(None, n, locked=locked).press(True) == [[], lit, []]
        assert s(n, locked=True, dark=True).press() == [dark, []] and s(None, n, locked=True, dark=True).press(True) == [[], dark, []]
        assert s(n, dark=True).press() == [[], []]
    yield 'wake only in the dark, off only when lit, both: one call each, for a press and for a hold; dark but not locked: nothing'
    for first in (WAKE, LOCK, BOTH, SHOT):
        for second in (WAKE, LOCK, BOTH, SHOT):
            for start in (False, True):
                for long in (False, True):
                    w = s(first, second, locked=start, dark=start)
                    seen = []
                    for kind in (DOWN, HELD, UP) if long else (DOWN, UP):
                        w.key(kind)
                        if w.did == L:
                            w.dark = not w.dark; w.locked = True
                        seen += w.did; w.did = []
                    act = second if long else first
                    want = ['screenshot'] if act == SHOT and not start else L if act != SHOT and act != (LOCK if start else WAKE) else []
                    assert seen == want, (first, second, start, long, seen)
    yield 'every pair of choices, lit and dark, short and long: never two actions for one press'
    w = s(LOCK, SHOT, locked=True, dark=True); w.key(DOWN); w.dark = False; w.key(UP)
    assert w.did == []
    w = s(BOTH, SHOT); w.key(DOWN); w.dark = w.locked = True; w.key(UP)
    assert w.did == []
    yield 'the screen changes by itself while the key is down: nothing the other way round'
    for step, want in ((None, None), (0, None), (1, 1), (23, 23), (24, None), (-1, None), ('x', None)):
        w = s(TORCH, torch_prefs={k: q for k, q in (('level', 2), ('step', step)) if q is not None})
        assert w.press() == [['light 2'], []] and w.step == want
        assert w.press() == [['light 0'], []] and w.step is None
    yield 'flashlight: step 1 to 23 goes along when switching on, never when switching off'


t.World = m.World = v.World = World
m.Phone = v.Phone = Phone
n = sum(1 for _ in t.scenes())
print('ok  %d scenes of search-smooth' % n)
for part in (m.scenes, v.scenes, scenes):
    for line in part():
        print('ok  ' + line)
print('ALL OK')
