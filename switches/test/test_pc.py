"""test_pc.py   runs the finished out\\leo-switches.dylib (the ARM file itself) on the PC in the small processor of search-smooth\\tools\\test_pc.py,
with a made-up SpringBoard, UIKit and system around it: start, places of the pages, switches with slow and missing services, sliders, swipes, volume keys.
It proves our logic and calling conventions, not how the real SpringBoard and UIKit answer. Idle."""
import ctypes
import re
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE.parent / 'search-smooth' / 'tools'))
import test_pc as t  # noqa: E402  (its own name is __main__ here)
from unicorn import arm_const as r  # noqa: E402

t.DATA = D = (HERE / 'out' / 'leo-switches.dylib').read_bytes()
ROWS = re.findall(r"\{ '([-+])', \"(\w+)\", \"([\w:]+)\",\s*\"([^\"]+)\" \}", (HERE / 'src' / 'switches.m').read_text(encoding='utf-8'))
assert len(ROWS) == 32
VIEWS, APPEAR, DISAPPEAR, CANCEL, AIRPLAY, OFFSET, KEY, THERE = range(8)
WIFI, BT, GPS, LIGHT, VOLUME = range(5)
OURS = ('LeoTrayRow', 'LeoTrayPage')
SUPER = {'SBAppSwitcherSlider': 'UIControl', 'LeoTrayRow': 'UIView', 'LeoTrayPage': 'UIView', 'UIControl': 'UIView', 'UIButton': 'UIControl', 'UILabel': 'UIView',
         'UIImageView': 'UIView', 'UIActivityIndicatorView': 'UIView', 'MusicView': 'UIView'}
f2w = lambda *v: list(struct.unpack('<%dI' % len(v), struct.pack('<%df' % len(v), *v)))  # noqa: E731
w2f = lambda v: struct.unpack('<%df' % len(v), struct.pack('<%dI' % len(v), *v))  # noqa: E731

if 'fast' in sys.argv:
    ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)


class Thing:
    def __init__(self, cls):
        self.cls, self.p, self.subs, self.over, self.targets = cls, {}, [], None, []

    def kind(self, name):
        c = self.cls
        while c:
            if c == name:
                return True
            c = SUPER.get(c)
        return False


class World(t.World):
    lost, lost_how = None, None
    lang = 'en'

    def __init__(self):
        self.objs, self.cls, self.work, self.watch, self.nc, self.log = {}, {}, [], [], {}, []
        self.t, self.k_timer = 1000., None
        self.airplane, self.playing, self.shown = False, False, None
        self.wifi, self.bt, self.bt_there, self.gps, self.light = 4, 1, True, 0, .5
        self.vol = {'Audio/Video': .25, 'Ringtone': .75}
        self.names_, self.files, self.later = [], set(), []
        self.off, self.held, self.hidden, self.anim, self.set_takes = 0, 0, set(), 0, 0.
        super().__init__()

    # ---- the file: words that are data, and its classes
    def symbol(self, name):
        if name not in self.names:
            if name.startswith('_OBJC_CLASS_$_') or name.startswith('_OBJC_METACLASS_$_'):
                self.names[name] = self.klass(name.split('$_')[1]) if 'META' not in name else self.word(0)
            elif name == '_CGAffineTransformIdentity':
                self.names[name] = self.block(f2w(1, 0, 0, 1, 0, 0))
            elif name in ('_CGRectZero', '__objc_empty_cache', '__dispatch_main_q', '_kCFTypeDictionaryKeyCallBacks', '_kCFTypeDictionaryValueCallBacks', '_OBJC_EHTYPE_id',
                          '_kCFAllocatorDefault', '_UIAccessibilityLayoutChangedNotification'):
                self.names[name] = self.block([0] * 6)
            elif name in ('_UIScreenBrightnessDidChangeNotification', '_AVSystemController_EffectiveVolumeDidChangeNotification'):
                self.names[name] = self.word(self.str(name[1:]))
        return super().symbol(name)

    def block(self, words):
        self.heap += 16
        p = self.heap
        self.mu.mem_write(p, struct.pack('<%dI' % len(words), *words))
        self.heap += 4 * len(words)
        return p

    def string(self, s):
        p = super().string(s)
        self.heap += 256                            # the next thing must not lie on a longer string
        return p

    def new(self, cls):
        p = self.block([0] * 60)
        self.objs[p] = Thing(cls)
        self.mu.mem_write(p, struct.pack('<I', self.klass(cls)))
        return p

    def klass(self, name):
        if name not in self.cls:
            self.cls[name] = self.word(0)
        return self.cls[name]

    def str(self, s):
        p = self.block([0] * 4)
        self.objs[p] = s
        return p

    def s(self, p):
        """an NSString: made here, or a constant of the file"""
        if p in self.objs:
            return self.objs[p]
        _isa, flags, data, n = struct.unpack('<4I', self.mu.mem_read(p, 16))
        return bytes(self.mu.mem_read(data, n * 2)).decode('utf-16-le') if flags & 0x10 else bytes(self.mu.mem_read(data, n)).decode()

    def load(self):
        super().load()
        u = lambda a: t.u32(self.mu.mem_read(a, 4), 0)  # noqa: E731
        self.methods = {}
        o = 28
        for _ in range(t.u32(D, 16)):
            c, size = struct.unpack_from('<2I', D, o)
            if c == 1:
                for k in range(t.u32(D, o + 48)):
                    q = o + 56 + 68 * k
                    if D[q:q + 16].rstrip(b'\0') == b'__objc_classlist':
                        a, n = struct.unpack_from('<2I', D, q + 32)
                        for i in range(n // 4):
                            k_ = u(t.SLIDE + a + 4 * i)
                            ro = u(k_ + 16) & ~3
                            name, ml = self.text(u(ro + 16)), u(ro + 20)
                            self.cls[name] = k_
                            for j in range(u(ml + 4)):
                                q2 = ml + 8 + 12 * j
                                self.methods[name, self.text(u(q2))] = u(q2 + 8)
            o += size
        assert {c for c, _m in self.methods} == set(OURS)

    def trap(self, m, at, _size, _u):
        i = (at - t.TRAP) // 4
        if i >= len(self.traps):
            return
        a = [m.reg_read(r.UC_ARM_REG_R0 + k) for k in range(4)] + list(struct.unpack('<12I', m.mem_read(m.reg_read(r.UC_ARM_REG_SP), 48)))
        what = self.traps[i]
        v = getattr(self, 'c_' + what if what[0] == '_' else 'm_' + what)(a)
        if isinstance(v, tuple):                    # go on in one of our own methods, with these first words
            for k, x in enumerate(v[1:]):
                m.reg_write(r.UC_ARM_REG_R0 + k, x & 0xffffffff)
            m.reg_write(r.UC_ARM_REG_PC, v[0])
        else:
            m.reg_write(r.UC_ARM_REG_R0, (v or 0) & 0xffffffff)

    def call(self, fn, *a):
        """the stack arguments of t.World.call fit; more room for our deeper calls"""
        super().call(fn, *a)
        return self.mu.reg_read(r.UC_ARM_REG_R0)

    # ---- small library calls
    def c___Unwind_SjLj_Register(self, a): pass
    def c___Unwind_SjLj_Unregister(self, a): pass
    def c__CFAbsoluteTimeGetCurrent(self, a):
        lo, hi = struct.unpack('<2I', struct.pack('<d', self.t))
        self.mu.reg_write(r.UC_ARM_REG_R1, hi)
        return lo
    def c__CGAffineTransformMakeTranslation(self, a): self.mu.mem_write(a[0], struct.pack('<6I', *f2w(1, 0, 0, 1), a[1], a[2]))  # noqa: E301
    def c__CGAffineTransformScale(self, a): self.mu.mem_write(a[0], struct.pack('<6I', *a[1:7]))
    def c__CGRectGetMidX(self, a): x, _y, w, _h = w2f(a[:4]); return f2w(x + w / 2)[0]  # noqa: E702
    def c__CGRectGetMidY(self, a): _x, y, _w, h = w2f(a[:4]); return f2w(y + h / 2)[0]  # noqa: E702
    def c__CFRunLoopTimerCreate(self, a):
        assert self.k_timer is None
        words = a[1:12]
        self.k_fn = next(x for x in words if t.SLIDE <= x < t.SLIDE + 0x20000)
        self.k_info = t.u32(self.mu.mem_read(words[words.index(self.k_fn) + 1], 8), 4)
        self.k_timer = 'made'
        return 0x7177
    def c__CFRunLoopAddTimer(self, a): self.k_timer = 'runs'  # noqa: E301
    def c__CFRunLoopTimerInvalidate(self, a): self.k_timer = None
    def c__UIAccessibilityPostNotification(self, a): pass
    def c__CFRelease(self, a):
        if a[0] == 0xb0b0:
            self.held -= 1
            assert self.held == 0
            self.log.append('RELEASE')
    def c__UIGraphicsBeginImageContextWithOptions(self, a): self.drawing = w2f(a[:2])  # noqa: E301
    def c__UIGraphicsGetCurrentContext(self, a): return 0xc1c1
    def __getattr__(self, name):                    # what is painted is looked at in test\pages.py
        if name.startswith(('c__CGContext', 'c__CGColor', 'c__CGGradient')):
            return lambda a: 0xe1e1
        raise AttributeError(name)
    def c__UIGraphicsGetImageFromCurrentImageContext(self, a): p = self.new('UIImage'); self.objs[p].p['size'] = self.drawing; return p  # noqa: E702
    def c__UIGraphicsEndImageContext(self, a): pass

    # ---- the system
    def c__dispatch_queue_create(self, a): return self.string(self.text(a[0]))
    def c__dispatch_async_f(self, a): self.work.append((self.text(a[0]) if a[0] != self.names['__dispatch_main_q'] else 'main', a[1], a[2]))
    def c__notify_register_check(self, a): assert self.text(a[0]) == 'org.htcleo.wifi.off'; self.mu.mem_write(a[1], struct.pack('<I', 9)); return 0  # noqa: E702
    def c__notify_get_state(self, a): assert a[0] == 9; self.mu.mem_write(a[1], struct.pack('<Q', self.off)); return 0  # noqa: E702
    def c__notify_set_state(self, a): assert a[0] == 9; self.off = a[1] | a[2] << 32 if False else self.wide(a); return 0  # noqa: E702
    def wide(self, a): return a[1]                  # iOS passes 64 bits in the next two registers, not in an even pair
    def c__notify_post(self, a): self.log.append('POST')
    def c__IOServiceMatching(self, a): assert self.text(a[0]) == 'IOS6LeoWiFiController'; return 0x71  # noqa: E702
    def c__IOServiceGetMatchingService(self, a): assert a[1] == 0x71; return 0x72 if self.wifi is not None else 0  # noqa: E702
    def c__IORegistryEntryCreateCFProperty(self, a): assert a[0] == 0x72 and self.s(a[1]) == 'HD2WiFiStatus'; return 0x73  # noqa: E702
    def c__CFGetTypeID(self, a): return {0x73: 1, 0x74: 2}[a[0]]
    def c__CFDictionaryGetTypeID(self, a): return 1
    def c__CFNumberGetTypeID(self, a): return 2
    def c__CFDictionaryGetValue(self, a): assert self.s(a[1]) == 'State'; return 0x74  # noqa: E702
    def c__CFNumberGetValue(self, a): self.mu.mem_write(a[2], struct.pack('<i', self.wifi)); return 1  # noqa: E702
    def c__CFDictionaryCreate(self, a):
        k, v = (self.s(t.u32(self.mu.mem_read(p, 4), 0)) for p in a[1:3])
        assert k == 'HD2WiFiCommand'
        self.command = v
        return 0x75
    def c__IORegistryEntrySetCFProperties(self, a): self.log.append(self.command); return int(self.command == 'reconnect' and self.wifi == 0)  # noqa: E301,E702
    def c__BKSDisplayBrightnessGetCurrent(self, a): return f2w(self.light)[0]
    def c__BKSDisplayBrightnessTransactionCreate(self, a): self.held += 1; assert self.held == 1; self.log.append('HOLD'); return 0xb0b0  # noqa: E702

    # ---- runtime
    def c__objc_getClass(self, a):
        n = self.text(a[0])
        return 0 if self.lost is not None and self.lost_how == 'class' and ROWS[self.lost][1] == n else self.klass(n)

    def find(self, a, kind):
        sel = self.text(a[1])
        for i, row in enumerate(ROWS):
            if row[0] == kind and row[2] == sel and (a[0] == 0x5555 or a[0] == self.klass(row[1])):
                if a[0] == 0x5555:
                    return 0x1000 + i if i == self.lost and self.lost_how == 'inherited' else 0
                return 0 if i == self.lost and self.lost_how == 'gone' else 0x1000 + i
        return 0

    def c__method_getTypeEncoding(self, a):
        i = a[0] - 0x1000
        return self.string(ROWS[i][3] + ('x' if i == self.lost and self.lost_how == 'types' else ''))

    def c__method_getImplementation(self, a):
        assert a[0] - 0x1000 < 8
        return self.trap_for('apple%d' % (a[0] - 0x1000))

    def c__method_setImplementation(self, a): self.replaced[a[0] - 0x1000] = a[1]

    def c__objc_msgSendSuper2(self, a):
        me, cls = struct.unpack('<2I', self.mu.mem_read(a[0], 8))
        sel = self.text(a[1])
        name = next(n for n, p in self.cls.items() if p == cls)
        assert name in OURS
        if sel == 'initWithFrame:':
            self.objs[me].p['bounds'] = (0, 0) + w2f(a[4:6])
            return me
        if sel == 'hitTest:withEvent:':
            return me if 0 <= w2f(a[2:3])[0] < 320 else 0
        assert sel in ('didMoveToWindow', 'touchesBegan:withEvent:', 'touchesMoved:withEvent:', 'dealloc'), sel
        return me

    def c__objc_msgSend_stret(self, a):
        sel = self.text(a[2])
        if sel == 'drawInRect:withFont:lineBreakMode:alignment:':
            return self.names_.append(self.s(a[1]))
        o = self.objs[a[1]]
        v = {'bounds': lambda: o.p.get('bounds', (0, 0, 0, 0)), 'center': lambda: o.p.get('center', (0, 0)),
             'locationInView:': lambda: (o.p['x'] - self.left(a[3]), 40.), 'convertPoint:toView:': lambda: self.convert(a), 'size': lambda: o.p['size'],
             'trackRectForBounds:': lambda: (0, 7, w2f(a[3:7])[2], 9), 'thumbRectForBounds:trackRect:value:': lambda: self.thumb(w2f(a[7:11]), w2f(a[11:12])[0])}.get(sel)
        if v is None:
            return self.methods[o.cls, sel], a[0], a[1], a[2], a[3]
        v = v()
        self.mu.mem_write(a[0], struct.pack('<%df' % len(v), *v))

    def thumb(self, track, value): return track[0] + value * (track[2] - 23), 0, 23, 23

    # the pictures: which files are asked for, what is painted
    def c__CGImageGetWidth(self, a): return 59
    def c__CGImageGetHeight(self, a): return 60
    def c__CGBitmapContextCreate(self, a):
        assert a[1:4] == [59, 60, 8]
        self.pixels = self.block([0x7f7f7fff] * (64 * 60))
        return 0xc0c0
    def c__CGBitmapContextGetData(self, a): return self.pixels  # noqa: E301
    def c__CGBitmapContextGetBytesPerRow(self, a): return 256
    def c__CGContextDrawImage(self, a): assert w2f(a[1:5]) == (0, 0, 59, 60)
    def c__CGBitmapContextCreateImage(self, a): return 0xd0d0
    def c__CGImageRelease(self, a): pass
    def c__CGContextRelease(self, a): pass
    def c__CGColorSpaceRelease(self, a): pass
    def c__CGColorSpaceCreateDeviceRGB(self, a): return 0xe0e0
    def c__CGRectContainsPoint(self, a): x, y, w, h, px, py = w2f(a[:6]); return x <= px < x + w and y <= py < y + h  # noqa: E702
    def c__CGRectInset(self, a): x, y, w, h, dx, dy = w2f(a[1:7]); self.mu.mem_write(a[0], struct.pack('<4f', x + dx, y + dy, w - 2 * dx, h - 2 * dy))  # noqa: E702

    def left(self, view):
        """where this view begins, across the page"""
        o, x = self.objs[view], 0
        while o:
            c, b = o.p.get('center'), o.p.get('bounds')
            x += c[0] - b[2] / 2 if c and b else 0
            o = self.objs.get(o.over)
        return x

    def convert(self, a):
        x, y = w2f(a[3:5])
        return x + self.left(a[1]) - self.left(a[5]), y

    def c__objc_msgSend(self, a):
        me, sel = a[0], self.text(a[1])
        if not me:
            return 0
        cls = next((n for n, p in self.cls.items() if p == me), None)
        if cls:
            return self.to_class(cls, sel, a)
        if me not in self.objs and t.SLIDE <= me < t.SLIDE + 0x20000:
            self.objs[me] = self.s(me)              # a constant string of the file
        o = self.objs[me]
        if isinstance(o, str):
            return {'hasPrefix:': lambda: o.startswith(self.s(a[2])), 'isEqualToString:': lambda: a[2] and o == self.s(a[2]), 'copy': lambda: me, 'release': lambda: 0,
                    'retain': lambda: me, 'drawInRect:withFont:lineBreakMode:alignment:': lambda: self.names_.append(o) or 0, 'isKindOfClass:': lambda: a[2] == self.klass('NSString')}[sel]()
        if isinstance(o, list):
            return {'count': lambda: len(o), 'objectAtIndex:': lambda: o[a[2]], 'isKindOfClass:': lambda: a[2] == self.klass('NSArray'),
                    'arrayByAddingObject:': lambda: self.arr(o + [a[2]]), 'arrayByAddingObjectsFromArray:': lambda: self.arr(o + self.objs[a[2]]), 'anyObject': lambda: o[0]}[sel]()
        if (o.cls, sel) in self.methods:
            return (self.methods[o.cls, sel], *a[:4])
        return self.to_thing(o, sel, a)

    def arr(self, v):
        p = self.word(0)
        self.objs[p] = v
        return p

    def to_class(self, cls, sel, a):
        if sel in ('alloc', 'buttonWithType:'):
            return self.new(cls)
        one = {'sharedBrightnessController', 'sharedVolumeControl', 'sharedInstance', 'sharedTelephonyManager', 'sharedAVSystemController', 'defaultCenter'}
        if sel in one:
            if not hasattr(self, 'o_' + cls):
                setattr(self, 'o_' + cls, self.new(cls))
            return getattr(self, 'o_' + cls)
        if sel == 'class':
            return a[0]
        if sel == 'preferredLanguages':
            return self.arr([self.str(self.lang)])
        if sel == 'locationServicesEnabled':
            assert self.on == 'org.htcleo.switches'
            return 0xffffff00 | self.gps
        if sel == 'setLocationServicesEnabled:':
            assert self.on == 'org.htcleo.switches'
            self.gps = a[2] & 255
            return self.log.append('GPS %d' % self.gps)
        if sel == 'arrayWithObject:':
            return self.arr([a[2]])
        if sel == 'imageNamed:':
            self.files.add(self.s(a[2]))
            p = self.new('UIImage')
            self.objs[p].p['size'] = {'brightness': (81., 81.), 'speaker': (81., 76.), 'SwitcherVolumeIcon': (17., 19.)}.get(self.s(a[2]), (59., 60.))
            return p
        if sel == 'imageWithCGImage:':
            return self.new('UIImage')
        if sel == 'numberWithInt:':
            p = self.new('NSNumber')
            self.objs[p].p['intValue'] = a[2]
            return p
        if sel == 'URLWithString:':
            return a[2]
        if sel == 'sharedApplication':
            return self.new('SpringBoard')
        if cls == 'UIView':
            self.anim += {'beginAnimations:context:': 1, 'commitAnimations': -1}.get(sel, 0)
            return assert_in(sel, ('beginAnimations:context:', 'commitAnimations', 'setAnimationDuration:', 'setAnimationBeginsFromCurrentState:'))
        assert cls in ('UIColor', 'UIFont'), (cls, sel)
        return self.new(cls)

    def to_thing(self, o, sel, a):
        me = a[0]
        if o.cls == 'BluetoothManager':
            if sel == 'available': return 0xffffff00 | self.bt_there                    # noqa: E701
            if sel == 'retain': return me                                               # noqa: E701
            assert self.on == 'org.htcleo.switches.bluetooth', 'would stop the tray'
            if sel == 'powerState': return self.bt                                      # noqa: E701
            assert sel == 'setEnabled:'
            return self.log.append('BT %d' % (a[2] & 255))
        if sel == 'dismissSwitcherAnimated:':
            return self.log.append('TRAY AWAY')
        if sel == 'applicationOpenURL:publicURLsOnly:':
            return self.log.append('OPEN %s %d' % (self.s(a[2]), a[3] & 255))
        if o.cls in ('UIImage', 'UIColor', 'NSNumber') and sel in ('CGImage', 'CGColor', 'drawInRect:', 'intValue', 'set'):
            return o.p.get(sel, 0xf0f0)
        if o.cls == 'UILongPressGestureRecognizer' and sel == 'initWithTarget:action:':
            o.p['target'] = a[2], self.text(a[3])
            return me
        if o.cls == 'SBMediaController':
            if sel == 'isPlaying': return 0xffffff00 | self.playing                     # noqa: E701
            assert sel == 'setSuppressHUD:'
            return (self.hidden.add if a[2] & 255 else self.hidden.discard)('Audio/Video')
        if o.cls == 'VolumeControl':
            return {'addAlwaysHiddenCategory:': self.hidden.add, 'removeAlwaysHiddenCategory:': self.hidden.discard}[sel](self.s(a[2]))
        if o.cls == 'SBTelephonyManager':
            assert sel == 'isInAirplaneMode'
            return self.airplane
        if o.cls == 'SBBrightnessController':
            assert sel == 'setBrightnessLevel:' and self.held
            self.light = w2f(a[2:3])[0]
            return self.log.append('LIGHT %.3f' % self.light)
        if o.cls == 'AVSystemController':
            if sel == 'getVolume:forCategory:':
                self.mu.mem_write(a[2], struct.pack('<f', self.vol[self.s(a[3])]))
                return 1
            if sel == 'setVolumeTo:forCategory:':
                self.vol[self.s(a[3])] = w2f(a[2:3])[0]
                self.t += self.set_takes
                self.log.append('VOLUME %s %.3f' % (self.s(a[3]), self.vol[self.s(a[3])]))
                return 1
            assert sel == 'getActiveCategoryVolume:andName:fallbackCategory:' and self.s(a[4]) == 'Ringtone'
            self.mu.mem_write(a[2], struct.pack('<f', self.vol['Ringtone']))
            self.mu.mem_write(a[3], struct.pack('<I', self.str('Ringtone')))
            return 1
        if o.cls == 'NSNotificationCenter':
            if sel == 'addObserver:selector:name:object:':
                return self.nc.setdefault(a[2], []).append((self.text(a[3]), self.s(a[4])))
            assert sel == 'removeObserver:'
            return self.nc.pop(a[2], None) and 0
        if o.cls == 'NSAutoreleasePool' or sel in ('retain', 'release', 'autorelease', 'init', 'setNeedsLayout', 'resizableImageWithCapInsets:'):
            return me
        if o.cls == 'SBNowPlayingBar':
            return 0
        # views
        if sel == 'initWithImage:':
            o.p['image'] = a[2]
        if o.cls == 'SBAppSwitcherSlider' and sel == 'initWithFrame:':
            o.p['bounds'] = (0, 0, 0, 23.)
        if sel in ('initWithFrame:', 'initWithImage:', 'initWithActivityIndicatorStyle:'):
            return me
        if sel == 'layoutIfNeeded':
            return self.methods[o.cls, 'layoutSubviews'], me, a[1]
        if sel == 'addGestureRecognizer:':
            o.p['long'] = a[2]
            self.objs[a[2]].p['view'] = me
            return 0
        if sel == 'performSelector:withObject:afterDelay:':
            assert struct.unpack('<d', struct.pack('<2I', *a[4:6]))[0] >= .3
            return self.later.append((self.methods[o.cls, self.text(a[2])], me, 0, a[3]))
        if sel == 'setValue:animated:':
            o.p['value'] = a[2]
            return 0
        if sel == 'addSubview:':
            self.objs[a[2]].over = me
            return o.subs.append(a[2])
        if sel == 'removeFromSuperview':
            self.objs[o.over].subs.remove(me)
            o.over = None
            return 0
        if sel == 'window':
            return o.p.get('window') or (self.objs[o.over].p.get('window') if o.over else 0) or 0
        if sel == 'isKindOfClass:':
            return any(o.kind(n) for n, p in self.cls.items() if p == a[2])
        if sel == 'isDescendantOfView:':
            while me and me != a[2]:
                me = self.objs[me].over
            return bool(me)
        if sel == 'addTarget:action:forControlEvents:':
            return o.targets.append((a[2], a[3], a[4]))
        if sel == 'sendActionsForControlEvents:':
            for who, act, ev in o.targets:
                if ev & a[2]:
                    return self.methods[self.objs[who].cls, self.text(act)], who, act, me
            return 0
        if sel == 'performSelectorOnMainThread:withObject:waitUntilDone:':
            assert not a[4] & 255
            self.work.append(('main', me, self.methods[o.cls, self.text(a[2])]))
            return 0
        if sel in ('startAnimating', 'stopAnimating'):
            o.p['spins'] = sel == 'startAnimating'
            return 0
        if sel in ('frame', 'bounds'):
            raise AssertionError('needs stret')
        if sel == 'setFrame:':
            x, y, w, h = w2f(a[2:6])
            o.p.update(bounds=(0, 0, w, h), center=(x + w / 2, y + h / 2))
            return 0
        if sel in ('setBounds:', 'setCenter:', 'setTransform:'):
            o.p[sel[3:-1].lower()] = w2f(a[2:2 + {'setBounds:': 4, 'setCenter:': 2, 'setTransform:': 6}[sel]])
            return 0
        if sel == 'setImage:forState:':
            o.p['image'] = a[2]
            return 0
        if sel.startswith('set') and sel.count(':') == 1:
            o.p[sel[3].lower() + sel[4:-1]] = a[2]
            return 0
        get = {'isTracking': 'tracking', 'isEnabled': 'enabled', 'isHidden': 'hidden'}.get(sel, sel)
        default = {'enabled': 1, 'userInteractionEnabled': 1, 'alpha': f2w(1)[0], 'tag': 0, 'tracking': 0, 'hidden': 0, 'value': 0, 'image': 0, 'state': 1, 'view': 0}
        return o.p.get(get, default[get])

    # ---- Apple's methods that ours stand in front of
    def m_apple0(self, a): return self.arr(list(self.theirs))
    def m_apple1(self, a): self.log.append('APPEAR %d' % struct.unpack('<i', struct.pack('<I', a[2]))[0])
    def m_apple2(self, a): self.log.append('GONE %d' % struct.unpack('<i', struct.pack('<I', a[2]))[0])
    def m_apple3(self, a): return 0xffffff01
    def m_apple4(self, a): return 0xffffff00 | self.far
    def m_apple5(self, a): self.mu.mem_write(a[0], struct.pack('<2f', 0, 0)); self.log.append('APPLE OFFSET'); return a[0]  # noqa: E702
    def m_apple6(self, a): self.log.append('KEY'); return self.replaced[THERE], self.ctl, a[1]  # noqa: E702  (Apple asks in the middle of it)
    def m_apple7(self, a): self.log.append('MUSIC'); return 0xffffff01  # noqa: E702  (Apple's own answer: the music is there)

    # ---- hands
    on = None

    def launch(self):
        self.theirs = [self.new('MusicView'), self.new('MusicView')]
        self.bar, self.ctl, self.win = self.new('SBNowPlayingBar'), self.new('SBNowPlayingBar'), self.new('UIWindow')
        super().launch()

    def pump(self, only=None):
        while True:
            i = next((i for i, w in enumerate(self.work) if only is None or w[0] in only), None)
            if i is None:
                return
            q, arg, fn = self.work.pop(i)
            self.on = q
            self.call(fn, arg)
            self.on = None

    def own(self, obj, sel, *a): return self.call(self.methods[self.objs[obj].cls, sel], obj, self.string(sel), *a)

    def open(self):
        v = self.objs[self.call(self.replaced[VIEWS], self.bar, 1)]
        if len(v) == 4:
            self.page, self.row2 = v[0], v[3]
            for p in (v[0], v[3]):
                o = self.objs[p]
                o.p.update(window=self.win, bounds=(0, 0, 320., 96.), center=(160., 48.))
                self.own(p, 'layoutSubviews')
                self.own(p, 'didMoveToWindow')
        return v

    def button(self, i): return next(p for p, o in self.objs.items() if isinstance(o, Thing) and o.cls == 'UIButton' and o.p.get('tag') == i)
    def tap(self, i): self.own(self.page, 'leoTap:', self.button(i))
    def value(self, i): p = self.objs[self.button(i)].p; return self.s(p['accessibilityValue']) if p['enabled'] else 'gone ' + self.s(p['accessibilityValue'])  # noqa: E702
    def spins(self): return next(o for o in self.objs.values() if isinstance(o, Thing) and o.cls == 'UIActivityIndicatorView').p['spins']
    def appear(self, i): self.call(self.replaced[APPEAR], self.bar, 1, i)
    def gone(self, i): self.call(self.replaced[DISAPPEAR], self.bar, 1, i)
    def second(self, dt=1.):
        self.t += dt
        if self.k_timer:
            self.call(self.k_fn, 0x7177, self.k_info)
        self.pump()
    def done(self): out, self.log = self.log, []; return out  # noqa: E301,E702

    def slider(self, row): return next(p for p in self.objs[row].subs if self.objs[p].cls == 'SBAppSwitcherSlider')
    def at(self, s): return w2f([self.objs[s].p.get('value', 0)])[0]

    def long(self, i, state=1):
        g = self.objs[self.button(i)].p['long']
        self.objs[g].p['state'] = state
        who, act = self.objs[g].p['target']
        self.own(who, act, g)

    def send(self, s, bit):
        for who, act, ev in self.objs[s].targets:
            if ev & bit:
                self.own(who, self.text(act))

    def finger(self, x):
        p = self.new('UITouch')
        self.objs[p].p['x'] = x
        return p

    def drag(self, s, *xs, end=True):
        """finger down at xs[0], over the others, up; the slider itself is Apple's"""
        o = self.objs[s]
        room, o.p['tracking'] = o.p['bounds'][2] - 23, 1
        grab = xs[0] - self.knob(s)
        for x in xs[1:]:
            self.t += 1 / 60
            o.p['value'] = f2w(min(1, max(0, (x - grab - self.left(s) - 11.5) / room)))[0]
            self.send(s, 0x1000)
        if end:
            o.p['tracking'] = 0
            self.send(s, 0x40)

    def knob(self, s): return self.left(s) + 11.5 + self.at(s) * (self.objs[s].p['bounds'][2] - 23)


def assert_in(x, y):
    assert x in y, x
    return 0


def scenes():
    w = World()
    assert w.said == b'leo-switches: on\n' and set(w.replaced) == set(range(8)), w.said
    for i, row in enumerate(ROWS):
        for how in ('class', 'gone', 'types') + (('inherited',) if i < 8 else ()):
            o = type('Other', (World,), dict(lost=i, lost_how=how))()
            assert not o.replaced and o.said.startswith(b'leo-switches: off'), (row, how)
    yield 'any of the %d methods missing, with other types or inherited: nothing is replaced' % len(ROWS)

    v = w.open()
    assert v[1:3] == w.theirs and [w.objs[p].cls for p in (v[0], v[3])] == ['LeoTrayPage', 'LeoTrayRow'] and w.open() == v
    w.pump()
    for i in range(4):
        w.appear(i)
        w.gone(i)
        w.pump()
    assert w.done() == ['APPEAR 0', 'GONE 0', 'APPEAR 1', 'GONE 1'] and w.k_timer is None and not w.nc and not w.hidden and not w.work
    w.theirs.append(w.new('MusicView'))
    assert w.open() == w.theirs
    w.appear(0)
    assert w.done() == ['APPEAR 0'] and w.k_timer is None
    w.theirs.pop()
    assert len(w.open()) == 4
    assert w.files == {'RotationUnlockButton', 'brightness', 'speaker'} and w.names_[:5] == ['Wi-Fi', 'Bluetooth', 'GPS', 'Brightness', 'Volume']
    px = [t.u32(w.mu.mem_read(w.pixels + 256 * 20 + 4 * x, 4), 0) for x in range(59)]
    assert len(set(px[9:52])) == 2 and set(px[52:59]) == {0x7f7f7fff}
    r2 = w.objs[w.row2]
    assert [w.objs[p].p.get('center') for p in r2.subs] == [(150 + 9.5, 62 + 10.), (160., 36 + 11.5)] or print([w.objs[p].p for p in r2.subs])
    yield "buttons, Apple's two pages, then the brightness, with Apple's own numbers for them; a tray with other pages stays Apple's; nothing runs afterwards"

    w.far, buf = True, w.block([0] * 2)
    for i, far in ((0, False), (1, False), (2, True), (3, False)):
        w.appear(i)
        assert bool(w.call(w.replaced[AIRPLAY], w.bar, 1) & 255) == far
        w.gone(i)
    def offset(x):                                                                                  # noqa: E301,E306
        w.call(w.replaced[OFFSET], buf, w.bar, 1, *f2w(x), *f2w(0, 320, 96), 1, *f2w(533, 96), 3)
        return struct.unpack('<2f', w.mu.mem_read(buf, 8))
    assert [offset(320. * i) for i in range(4)] == [(533. * i, 0) for i in range(4)] and offset(1280.) == (0, 0) and offset(-9.) == (0, 0)
    w.pump()
    assert [x for x in w.done() if x[0:5] == 'APPLE'] == ['APPLE OFFSET'] * 2
    yield "AirPlay page is only Apple's last one; turning the phone keeps the page"

    # ---- switches
    w.appear(0)
    w.pump()
    assert (w.value(WIFI), w.value(BT), w.value(GPS), w.spins()) == ('On', 'Off', 'Off', False) and w.k_timer == 'runs', (w.value(WIFI), w.value(BT), w.value(GPS), w.spins(), w.k_timer)
    for i, page in ((WIFI, 'WIFI'), (BT, 'Bluetooth'), (GPS, 'Privacy&path=LOCATION')):
        w.long(i)
        w.long(i, 2)
        w.long(i)                                                                                   # once is enough
        assert w.done() == ['TRAY AWAY'] and len(w.later) == 1
        fn, *arg = w.later.pop()
        w.call(fn, *arg)
        assert w.done() == ['OPEN prefs:root=%s 0' % page] and not w.work, page
    assert not any('long' in w.objs[w.button(i)].p for i in (LIGHT, VOLUME))
    yield 'a long press on Wi-Fi, Bluetooth, GPS: the tray goes away, then Settings opens at that page; nothing is switched'

    w.tap(GPS)
    assert w.value(GPS) == 'On' and w.gps == 0                                                      # shown at once, done behind it
    w.pump()
    assert w.gps == 1 and w.value(GPS) == 'On' and w.done() == ['GPS 1']
    w.gps = 0                                                                                       # Settings switched it off
    w.second()
    assert w.value(GPS) == 'Off'
    yield 'GPS: at once, through locationd; a change made elsewhere shows within a second'

    w.tap(BT)
    assert w.value(BT) == 'Turning on' and w.spins()
    for _ in range(6):
        w.second()
        assert w.value(BT) == 'Turning on'
        w.tap(BT)                                                                                   # impatient: nothing more is sent
    w.bt = 2
    w.second()
    assert w.value(BT) == 'On' and not w.spins() and w.done() == ['BT 1']
    w.tap(BT)
    assert w.value(BT) == 'Off'
    w.pump()
    w.bt = 1
    w.second()
    assert w.value(BT) == 'Off' and w.done() == ['BT 0']
    w.tap(BT)
    for _ in range(27):
        w.second()
    assert w.value(BT) == 'Off' and not w.spins()                                                   # the chip never came
    w.bt_there = False
    w.second()
    assert w.value(BT) == 'gone Off' or w.value(BT) == 'gone Unavailable'
    w.done()
    w.tap(BT)
    assert not w.done()
    w.bt_there = True
    w.second()
    w.tap(BT)
    n = len(w.work)
    for _ in range(9):                                                                              # its server answers nothing for a while
        w.t += 1
        w.call(w.k_fn, 0x7177, w.k_info)
        w.pump(('main', 'org.htcleo.switches'))
    assert len(w.work) <= n and w.value(BT) == 'Turning on'
    w.tap(GPS)
    w.pump(('main', 'org.htcleo.switches'))
    assert w.gps == 1
    w.bt = 2
    w.pump()
    assert w.value(BT) == 'On' and w.done() == ['GPS 1', 'BT 1']
    yield 'Bluetooth: "turning on" until it is on, gives up after 25 s; a server that hangs stops neither the tray nor the other switches'

    w.tap(WIFI)
    w.pump()
    assert w.off == 1 and w.value(WIFI) == 'Off' and w.done() == ['POST', 'disconnect']
    w.second()
    assert w.value(WIFI) == 'Off'                                                                   # still connected for a moment
    w.wifi = 2
    for _ in range(8):
        w.second()
    assert w.value(WIFI) == 'Off' and w.off == 1
    w.off = 0                                                                                       # the page in Settings switched it on
    w.second()
    assert w.value(WIFI) == 'On'
    w.tap(WIFI)
    w.wifi = 2
    w.second()
    w.second(8)
    w.wifi = 3                                                                                      # a network joined by hand
    w.second()
    assert w.value(WIFI) == 'On' and w.off == 0
    w.done()
    w.wifi, w.airplane = 2, True
    w.second()
    assert w.value(WIFI) == 'Off'
    w.tap(WIFI)
    w.pump()
    assert w.done() == ['POST', 'reconnect'] and w.value(WIFI) == 'On' and w.off == 2
    w.second(20)
    assert w.value(WIFI) == 'On'                                                                    # switched on by hand, no network yet
    w.wifi = 4
    w.second(20)
    assert w.value(WIFI) == 'On'
    w.airplane, w.wifi = False, 0
    w.second()
    assert w.off == 0
    w.done()
    assert w.value(WIFI) == 'On'                                                                   # the radio sleeps, nobody switched it off
    w.off = 1
    w.second()
    assert w.value(WIFI) == 'Off'
    w.tap(WIFI)
    w.pump()
    assert w.done() == ['POST', 'reconnect', 'scan'] and w.value(WIFI) == 'On' and w.off == 0
    yield 'Wi-Fi: the commands of the page in Settings, one common "off"; airplane mode shows it off, a network joined by hand shows it on'

    # ---- the sliders
    w.wifi = 4
    w.second(20)
    w.done()
    w.light = .5
    assert w.call(w.replaced[CANCEL], w.bar, 1, w.button(LIGHT)) & 255 == 1                         # a swipe may begin on a button
    w.tap(LIGHT)
    assert w.anim == 0
    row = w.objs[w.page].subs[-1]
    s = w.slider(row)
    assert w.objs[row].cls == 'LeoTrayRow' and w2f([w.objs[row].p['alpha']])[0] == 1 and abs(w.at(s) - .5) < 1e-6 and w.done() == []
    assert w.call(w.replaced[CANCEL], w.bar, 1, row) & 255 == 0 and w.call(w.replaced[CANCEL], w.bar, 1, w.theirs[0]) & 255 == 1
    k = w.knob(s)
    hit = lambda x: w.own(row, 'hitTest:withEvent:', *f2w(x, 12), 0)                                # noqa: E731
    assert hit(k) == hit(k + 25) == hit(k - 25) == s and hit(k + 40) == hit(k - 40) == row and hit(400.) == 0, (k, s, row, [hit(x) for x in (k, k + 25, k - 25, k + 40, k - 40, 400.)])
    w.drag(s, k + 5, *[k + 5 + i for i in range(1, 60)])                                            # no jump when it is taken beside its middle
    log, lights = w.done(), []
    assert log[0] == 'HOLD' and log[-1] == 'RELEASE' and w.held == 0
    lights = [float(x.split()[1]) for x in log[1:-1]]
    steps = [b - a for a, b in zip([.5] + lights, lights)]
    assert len(lights) == 59 and max(steps) - min(steps) < .002 and abs(w.knob(s) - k - 59) < .01, (len(lights), steps[:3])
    w.drag(s, w.knob(s), 9999.)
    assert w.light == 1 and abs(w.at(s) - 1) < 1e-6
    w.drag(s, w.knob(s), -9999.)
    assert w.light == 0 and w.done()[-2:] == ['LIGHT 0.000', 'RELEASE']
    w.light = .8                                                                                    # automatic brightness, or Settings
    who, act = next((p, x[0]) for p, l_ in w.nc.items() for x in l_ if x[1] == 'UIScreenBrightnessDidChangeNotification' and p == row)
    w.own(who, act)
    assert abs(w.at(s) - .8) < 1e-6
    w.drag(s, w.knob(s), w.knob(s) - 30, end=False)
    v, w.light = w.at(s), .1
    w.own(who, act)
    assert w.at(s) == v                                                                             # not under the finger
    w.objs[s].p['tracking'] = 0
    yield 'brightness: a step for every movement of the finger, all the same size, both ends reached, one transaction as Apple does it; follows others when let go'

    def swipe(*xs):
        w.own(w.page, 'touchesBegan:withEvent:', w.arr([w.finger(xs[0])]), 0)
        for x in xs[1:]:
            w.own(w.page, 'touchesMoved:withEvent:', w.arr([w.finger(x)]), 0)
    swipe(20., 40.)
    assert w2f([w.objs[row].p['alpha']])[0] == 1
    swipe(20., 60.)
    assert w2f([w.objs[row].p['alpha']])[0] == 0 and w.held == 0 and row not in w.nc and w.anim == 0
    assert w.call(w.replaced[CANCEL], w.bar, 1, w.button(LIGHT)) & 255 == 1
    w.tap(VOLUME)
    row = w.objs[w.page].subs[-1]
    s = w.slider(row)
    assert abs(w.at(s) - .75) < 1e-6 and w.hidden == {'Audio/Video', 'Ringtone'}
    swipe(200., 160.)
    assert w2f([w.objs[row].p['alpha']])[0] == 0 and not w.hidden
    yield 'a swipe beside the knob, to either side, brings the buttons back; a small movement does not'

    w.playing = True
    w.tap(VOLUME)
    row = w.objs[w.page].subs[-1]
    s = w.slider(row)
    assert abs(w.at(s) - .25) < 1e-6
    w.done()
    k = w.knob(s)
    w.drag(s, k, *[k + i for i in range(1, 61)])
    log = w.done()
    assert 28 <= len(log) <= 34 and all(x.startswith('VOLUME Audio/Video') for x in log) and abs(w.vol['Audio/Video'] - w.at(s)) < 1e-6, len(log)
    w.set_takes = .1                                                                                # a busy sound server
    w.drag(s, w.knob(s), *[w.knob(s) - i for i in range(1, 61)])
    slow = w.done()
    assert 3 <= len(slow) <= 8 and abs(w.vol['Audio/Video'] - w.at(s)) < 1e-6, len(slow)
    w.set_takes = 0
    w.vol['Audio/Video'] = .6                                                                       # the keys on the phone
    who, act = next((p, x[0]) for p, l_ in w.nc.items() for x in l_ if 'EffectiveVolume' in x[1])
    w.own(who, act)
    w.pump(('main',))
    assert abs(w.at(s) - .6) < 1e-6
    w.done()
    w.call(w.replaced[KEY], w.bar, 1, 0)
    assert w.done() == ['KEY'] and w.call(w.replaced[THERE], w.ctl, 1) & 255 == 1                   # the Home key still gets Apple's answer
    w.gone(0)
    w.appear(3)
    w.done()
    w.call(w.replaced[KEY], w.bar, 1, 0)
    assert w.done() == ['KEY']
    w.gone(3)
    w.appear(1)
    w.done()
    w.call(w.replaced[KEY], w.bar, 1, 0)
    assert w.done() == ['KEY', 'MUSIC']
    assert not w.hidden and w.k_timer is None
    yield "volume: the music's while it plays, else the one the keys change; never more often than the sound server can take; the last place counts"

    w.gone(1)
    w.appear(3)
    w.objs[w.page].p['window'] = w.objs[w.row2].p['window'] = 0
    w.own(w.page, 'didMoveToWindow')
    w.own(w.row2, 'didMoveToWindow')
    assert not w.nc and w.k_timer is None
    w.objs[w.page].p['window'] = w.win
    w.appear(0)
    w.objs[w.page].p['window'] = 0
    w.second()
    assert w.k_timer is None and not w.nc
    yield 'the tray closed in any way: no timer, nobody listens'

    for lang, on, name in (('en', 'On', 'Volume'), ('de', 'On', 'Volume'), ('zh-Hans', '打开', '音量'), ('zh-Hant', '開啟', '音量'), ('ja', 'オン', '音量')):
        w = type('L', (World,), dict(lang=lang))()
        w.open()
        w.pump()
        assert w.value(WIFI) == on and w.s(w.objs[w.button(VOLUME)].p['accessibilityLabel']) == name
    w = type('L', (World,), {})()
    w.wifi = None
    w.open()
    w.pump()
    assert w.value(WIFI) == 'gone Unavailable'
    yield 'English, Simplified and Traditional Chinese, Japanese; without the Wi-Fi driver its button is grey'


if __name__ == '__main__':
    for line in scenes():
        print('ok  ' + line, flush=True)
    print('ALL OK')
