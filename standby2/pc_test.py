"""pc_test.py SCRATCH-DIR (after check.py): standby's PC test against the changed IOS6LeoStandby.h, with the new calls added.
Virtual clock and model hardware: it proves the decisions, not the phone's clock hardware."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
W, out = os.path.dirname(os.path.dirname(os.path.abspath(__file__))), os.path.abspath(sys.argv[1])
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'


def read(p):
    return open(p, encoding='utf-8', errors='replace').read()


def write(name, text):
    open(os.path.join(out, name), 'w', encoding='utf-8').write(text)


mock = read(W + r'\accel\tools\host_test.cpp').split('// ---- microP + BMA150 ----')[0]
mock = mock.replace('class IOS6LeoAccelService;', 'class IOS6LeoAccelService; class IOS6LeoLightService;')
mock = mock.replace('struct Packet { uint8_t b[60]; }', 'struct Packet { uint8_t b[72]; }')
mock = mock.replace('CHECK(n == 60); Packet p; memcpy(p.b, d, 60);', 'CHECK(n == 72 || n == 56); Packet p; memset(p.b, 0, 72); memcpy(p.b, d, n);')
write('mock.h', mock)
write('idle.inc', re.search(r'volatile uint32_t ios6leo_sb_active.*?(?=\nvoid ios6leo_sb_idle_stats)', read(W + r'\xnu-hd2\xnu\osfmk\arm\etimer.c'), re.S).group())
write('IOS7LeoIOStats.h', '#pragma once\nstruct ios7leo_io_stats{uint64_t sd_requests,sd_busy_ns;};static void ios7leo_sd_io_snapshot(ios7leo_io_stats *s){s->sd_requests=T/1000000;s->sd_busy_ns=T/2;}\n')
t = read(W + r'\standby\standby_test.cpp')
t = t.replace('#include "IOS6LeoStandby.h"', '#ifndef FALSE\n#define FALSE 0\n#endif\nstatic int masked; extern "C" boolean_t ml_set_interrupts_enabled(boolean_t on){int old=!masked;masked=!on;return old;}\n#include "IOS6LeoStandby.h"', 1)
t = t.replace(' // one night with the measuring cycle', '''
 // back before the light: from any thread, no tick needed, and not down again for 10 s
 say("set 32"); dark = false; live(1); dark = true; live(15); CHECK(slowNow && leoSbSlow); ios6leo_sb_awake(); CHECK(!slowNow && !leoSbSlow && !masked);
 live(8); CHECK(!slowNow); live(5); CHECK(slowNow); clockResult = -1; ios6leo_sb_awake(); CHECK(leoSbClockBad && leoSbSlow && !masked);
 clockCalls = 0; ios6leo_sb_awake(); CHECK(!clockCalls); clockResult = 1; live(2); CHECK(!slowNow && !leoSbSlow); live(60); CHECK(!slowNow); leoSbClockBad = false;
 dark = false; say("set 0"); live(1); clockCalls = 0; ios6leo_sb_awake(); CHECK(!clockCalls); puts("clock back at the first key look OK");
 // times
 ios6leo_ot_key(0, T, T); ios6leo_ot_done(0); CHECK(!leoOt.base); say("times"); ios6leo_sb_tick();
 uint64_t k = T; T += 20000000; ios6leo_ot_key(0, k, T); { uint64_t a = T; T += 3000000; uint64_t b = T; T += 1000000; ios6leo_ot_light(0, a, b, 0); }
 dark = true; CHECK(leo_ot_ms(leoOt.settled) == 20 && leo_ot_ms(leoOt.wrote) == 24 && leoOt.waitUs == 3000 && leoOt.busUs == 1000);
 T += 80000000; ios6leo_ot_ask(0); ios6leo_ot_ask(1); ios6leo_ot_touch(); CHECK(leoOt.source == 1); ios6leo_ot_done(0); CHECK(!leoOt.open && leoOtPrinted == 0);
 ios6leo_ot_key(0, T, T); CHECK(!leoOt.open); ios6leo_ot_key(1, T, T); CHECK(leoOt.open); ios6leo_ot_done(1); CHECK(leoOtPrinted == 1); dark = false;
 T += 9000000000ULL; ios6leo_ot_touch(); CHECK(leoOt.source == 2); T += 9000000000ULL; ios6leo_ot_done(0); CHECK(leoOt.source == 0 && leoOtPrinted == 0);
 say("times off"); CHECK(!leoOtOn); puts("times OK");

 // one night with the measuring cycle''', 1)
write('standby2_test.cpp', t)
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
exe = os.path.join(out, 'standby2_test.exe')
subprocess.run([GXX, '-std=c++17', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + out, '-iquote', A,
                os.path.join(out, 'standby2_test.cpp'), '-o', exe], env=env, check=True)
sys.exit(subprocess.run([exe], env=env).returncode)
