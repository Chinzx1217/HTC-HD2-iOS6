"""check.py NEW-SCRATCH-DIR [pc]   before apply only: undo round trip, the old light test on the changed file, auto_test.cpp with leo_als 1, 2, 3 and,
without `pc`, the phone compile of the changed sources. Writes only into the scratch folder. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import shlex
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(os.path.dirname(HERE)), os.path.abspath(sys.argv[1])
os.makedirs(out + r'\pc')
sys.path.insert(0, HERE)
import apply  # noqa: E402

texts = apply.build()
back = dict(texts)
for path, a, b in reversed(apply.EDITS):
    eol = b'\r\n' if back[path].count(b'\r\n') * 2 > back[path].count(b'\n') else b'\n'
    a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
    assert back[path].count(b) == 1, (path, b[:60])
    back[path] = back[path].replace(b, a)
assert all(apply.data(p) == t for p, t in back.items())
print('undo round trip: OK', flush=True)
texts[apply.NEW] = apply.data(apply.NEW_SRC)
for p, t in texts.items():
    with open(os.path.join(out, os.path.basename(p)), 'wb') as f:
        f.write(t)


def put(name, text):
    with open(out + '\\pc\\' + name, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


mock = open(W + r'\accel\tools\host_test.cpp', encoding='utf-8').read().split('// ---- microP + BMA150 ----')[0]
for a, b in (('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoLightService;'),
             ('struct Packet { uint8_t b[60]; }', 'struct Packet { uint8_t b[72]; }'),
             ('CHECK(n == 60); Packet p; memcpy(p.b, d, 60);', 'CHECK(n == 72 || n == 56); Packet p; memset(p.b, 0, 72); memcpy(p.b, d, n);'),
             ('struct LeoTouchState { unsigned ready, last_contacts, releases; };', 'struct LeoTouchState { unsigned ready, last_contacts, releases, last_diagnostic; };'),
             ('LEO_TOUCH_BUS_ERROR = -4,', 'LEO_TOUCH_BUS_ERROR = -4, LEO_TOUCH_TIMEOUT = -3,')):
    assert mock.count(a) == 1, a
    mock = mock.replace(a, b)
put('mock.h', mock)

# the backlight class itself, without its registration in IOKit
part = texts[apply.B].decode('utf-8').split('extern "C" void ios6leo_register_backlight(')[0].split('*/', 1)[1]
part = re.sub(r'#include <[^>]*>\n', '', part).replace('OSBoolean', 'OSObject')
part = part.replace('public:\n    uint32_t autoSample', 'public:\n    bool autoSwitch(void) const {return autoLight.on!=0;}\n    LeoAutoLight autoCopy(void) const {return autoLight;}\n    uint32_t autoSample')
for a, b in (('unsigned64BitValue()', 'unsigned32BitValue()'), ('IOService::init(properties)', 'true'), ('IOService::free();', ''), ('OSSymbol *key = OSDynamicCast(OSSymbol, keys->getNextObject())', 'const char *key = keys->getNextObject()'), ('key->getCStringNoCopy()', 'key'),
             ('value->getMetaClass()->getClassName()', '"value"')):
    assert a in part, a
    part = part.replace(a, b)
put('backlight_part.h', '''#pragma once
#define kIOReturnBadArgument 2
#define kIOReturnIOError 3
#define kIOReturnNoMemory 4
#define kIOReturnNotReady 5
typedef void *task_t; struct IOUserClient; 
struct OSCollectionIterator { static OSCollectionIterator *withCollection(OSDictionary *) { static OSCollectionIterator i; return &i; } const char *getNextObject() { return 0; } void release() {} };
static void IOLockFree(IOLock *) {} static bool IOLockTryLock(IOLock *l) { if (l->n) return false; l->n = 1; return true; }
extern "C" { static void ios6leo_keylight_screen(int) {} static void ios6leo_show3_settle(void) {} static void ios6leo_sb_awake(void) {} static volatile uint32_t ios6leo_off_fast; static void ios6leo_ot_ask(unsigned) {} static void ios6leo_ot_done(uint32_t) {} }
''' + '\n'.join(x for x in part.replace('extern "C" int ios6leo_display_is_dark(void)', 'extern "C" int real_display_is_dark(void)').splitlines()
                if not re.match(r'extern "C" (void ios6leo_(keylight_screen|show3_settle|sb_awake|ot_ask|ot_done)|volatile uint32_t ios6leo_off_fast)', x)) + '\n')

BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
quiet = ['-Wall', '-Wno-misleading-indentation', '-Wno-unused-function', '-static', '-iquote', out + r'\pc', '-iquote', out, '-iquote', apply.A]
failed = 0
old = open(W + r'\light\next\light_test.cpp', encoding='utf-8').read().replace('#include "IOS6LeoLight.h"', 'extern "C" { volatile uint32_t ios6leo_auto_on; } extern "C" uint32_t ios6leo_auto_sample(int32_t, uint32_t) { return 1000; } extern "C" void ios6leo_auto_text(char *t, unsigned) { *t = 0; }\n#include "IOS6LeoLight.h"')
put('old_test.cpp', old)
for exe, src, runs in ((r'\old.exe', out + r'\pc\old_test.cpp', [[]]), (r'\auto.exe', HERE + r'\auto_test.cpp', [['2'], ['3']])):
    subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1'] + quiet + [src, '-o', out + exe], env=env, check=True)
    for r in runs:
        code = subprocess.run([out + exe] + r, env=env, timeout=300).returncode
        print(os.path.basename(exe), r, 'exit', code, flush=True)
        failed |= code

if sys.argv[2:] != ['pc']:
    source = open(W + r'\standby\check.py', encoding='utf-8').read()     # its compile commands, for these files
    part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
    names = ('IOS7LeoHIDTouch.cpp', 'IOS7LeoBacklight.cpp', 'IOS6LeoUSBSerial.cpp')
    part, n = re.subn(r"for name in \(.*?\):\n", lambda m: 'for name in %r:\n' % (names,), part, count=1, flags=re.S)
    assert n == 1
    X = W + r'\xnu-hd2\xnu'
    ns = dict(os=os, re=re, shlex=shlex, subprocess=subprocess, sys=sys, X=X, out=out, A=apply.A.rstrip('\\'),
              R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
    exec(part, ns)
    failed |= ns['failed']
sys.exit('FAILED' if failed else print('ALL OK'))