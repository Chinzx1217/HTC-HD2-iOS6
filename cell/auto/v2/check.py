r"""check.py SCRATCH-DIR [all]   the automatic start and the search for networks (scenes.inc) on the kernel files with apply.py of this folder, against the
made-up modem of cell\modem\cell_test.cpp. all = also the older tests of cell\safe2\check.py (path, calls, cell). Scene names = only these. The kernel tree is only read."""
import ctypes
import os
import re
import shlex
import subprocess
import sys
sys.dont_write_bytecode = True
ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
ctypes.windll.kernel32.SetErrorMode(0x8003)
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import apply as v2  # noqa: E402
out = os.path.abspath(sys.argv[1])
SAFE = os.path.normpath(os.path.join(HERE, '..', '..', 'safe2'))
harness = open(SAFE + r'\check.py', encoding='utf-8').read()
os.makedirs(out + r'\libkern\crypto', exist_ok=True)
open(out + r'\libkern\crypto\md5.h', 'w').close()
new = {}
for p in v2.FILES:
    raw = open(p, 'rb').read()
    done = b'cell_nets_why' in raw if p.endswith('.h') and 'nets' not in p else b'LEO_NETS_WHY' in raw
    if p.endswith('IOS6LeoCall.h'):
        done = b'static bool call_waits' in raw
    was = v2.change(True, p, raw) if done else raw
    now = v2.change(False, p, was)
    assert v2.change(True, p, now) == was
    new[p] = now
    open(os.path.join(out, os.path.basename(p)), 'wb').write(now)
print('undo round trip: OK', flush=True)


def cut(a, b):
    return harness[harness.index(a):harness.index(b)]


failed = 0
ns = dict(os=os, re=re, subprocess=subprocess, sys=sys, out=out, A=v2.A, HERE=SAFE, CELL=os.path.dirname(SAFE), W=os.path.dirname(os.path.dirname(SAFE)), failed=0)
exec(cut('BIN =', 'ARG ='), ns)
exec(cut('def build(', 't = swap(open(CALLS +'), ns)
swap, build, run = ns['swap'], ns['build'], ns['run']
exec(cut('t = swap(open(CELL', "open(out + r'\\cell_calls.cpp'"), ns)
base = ns['t']
t = swap(base,
         ('if (!strcmp(n, "leo_modem2")) { *v = 1;', 'if (!strcmp(n, "leo_modem2")) { *v = 2;'),
         ('if (name == "path") return path_scene();', '{ int r = auto_scene(name); if (r) { puts(console.c_str()); for (auto &a : all) puts(a.c_str()); } puts(bad ? "FAILED" : "PASSED"); return r; }'),
         ('static void IOSleep(unsigned ms) { nothing_held(); pass(ms * 1000000ULL); }', 'static void IOSleep(unsigned ms) { nothing_held(); pass(ms * 1000000ULL); script(); }'),
         ('static void peer()\n{\n', 'static uint32_t smsm();\nstatic void peer()\n{\n    if (crashAt && clockNs >= crashAt) p(smsm() + 4, g(smsm() + 4) | 0x40);\n'),
         ('    bool on = cfun == 1; double age', '''    if (c == set_["crash"]) { crashAt = clockNs + 300000000ULL; if (c == "AT+CFUN=1") cfun = 1; return; }
    if (c == "AT+COPS=?") {
        if (set_["long"] == "yes") { waiting = true; slowly.push_back({clockNs + 40000000000ULL, "\\r\\n+COPS: (2,\\"Test Net\\",\\"Test\\",\\"00101\\",0),,(0,1,2,3,4),(0,1,2)\\r\\n\\r\\nOK\\r\\n"}); return; }
        S0 r = set_["nets"]; if (r.empty()) r = "+COPS: (2,\\"Test Net\\",\\"Test\\",\\"00101\\",0)"; line(r); if (r.find("ERROR") == S0::npos) line("OK"); return; }
    if (c.rfind("AT+COPS=1,2,", 0) == 0) { if (set_["slow"] == "yes") { waiting = true; return; } line(set_["pick"].empty() ? "OK" : set_["pick"]); return; }
    if (c == "AT+COPS=0" && cfun == 1) { set_["name"] = ""; line("OK"); return; }
    if (c == "AT+COPS=3,0") { set_["name"] = "+COPS: 1,0,\\"Test Net\\",0"; line("OK"); return; }
    if (c == "AT+COPS?" && !set_["name"].empty()) { line(set_["name"]); line("OK"); return; }
    if (c == "AT+CPIN?" && !set_["cpin"].empty()) { line(set_["cpin"]); return; }
    static bool three; bool old = set_["old"] == "yes";
    if (c == "AT+CREG=?") { if (old) line("ERROR"); else { line("+CREG: (0-3)"); line("OK"); } return; }
    if (c == "AT+CREG=3" || c == "AT+CREG=0" || c == "AT+CREG=2") { three = c == "AT+CREG=3"; line("OK"); return; }
    if (c == "AT+CREG?" && three) { line("+CREG: 3,3,\\"1A2B\\",\\"3C4D5E\\",0,0,13"); line("OK"); return; }
    if (c == "AT+CREG?" && !set_["creg"].empty()) { line(set_["creg"]); line("OK"); return; }
    if (c == "AT+CEER") { if (old) line("ERROR"); else { line("+CEER: National roaming not allowed"); line("OK"); } return; }
    if (c == "AT+CRSM=176,28539,0,0,12") { if (old) line("+CME ERROR: 4"); else { line("+CRSM: 144,0,\\"05F221130051FFFFFFFFFFFF\\""); line("OK"); } return; }
    if (c == "AT+WS46?" || c == "AT+WS46=?") { if (set_["ws"].empty()) line("ERROR"); else { line(c.back() == '?' && c.size() == 9 ? set_["ws"] : "+WS46: " + set_["wsnow"]); line("OK"); } return; }
    if (c.rfind("AT+WS46=", 0) == 0) { if (set_["wsno"] == "yes") line("ERROR"); else { set_["wsnow"] = c.substr(8); line("OK"); } return; }
    bool on = cfun == 1; double age'''),
         ('static bool slowReader;', 'static bool slowReader; static uint64_t crashAt;'),
         ('if (waiting) { waiting = false; stops++; line("ERROR"); continue; }', 'if (waiting) { waiting = false; stops++; for (auto &l : slowly) l.first = 0; line("ERROR"); continue; }'),
         ('if (l.first && clockNs >= l.first) { l.first = 0;', 'if (l.first && clockNs >= l.first) { l.first = 0; waiting = false;'),
         ('\nint main(int c, char **v)', open(HERE + r'\scenes.inc', encoding='utf-8').read() + '\nint main(int c, char **v)'))
open(out + r'\auto2.cpp', 'w', encoding='utf-8').write(t)
CALLS = ns['CALLS'] = ns['CELL'] + r'\calls'
INC = ['-I' + out, '-I' + CALLS + r'\test', '-I' + CALLS]
build('auto2', *INC, out + r'\auto2.cpp')
SCENES = 'silent leftout off held takeback normal gps plane nosim cme simbusy denied reset1 reset2 reset3 reset4 reset5 reset6 reset7 names pick why type leave lost'.split()
run('auto2', *([a for a in sys.argv[2:] if a in SCENES] or SCENES))
if 'all' in sys.argv:
    open(out + r'\IOS6LeoModem.h', 'wb').write(open(v2.A + r'\IOS6LeoModem.h', 'rb').read())
    t = swap(open(CALLS + r'\test\test_calls.cpp', encoding='utf-8').read(), ('"../kernel/leo_calls.h"', '"leo_calls.h"'), ('"../leo_sms.h"', '"leo_sms.h"'))
    open(out + r'\test_calls.cpp', 'w', encoding='utf-8').write(t)
    build('test_calls', *INC, out + r'\test_calls.cpp')
    run('test_calls', 'all')
    ns['texts'] = {}
    open(out + r'\cell_calls.cpp', 'w', encoding='utf-8').write(base)
    ns.update(shlex=shlex, apply=type('Apply', (), dict(X=v2.X, A=v2.A)), t=base)
    exec(harness[harness.index("INC = ['-I' + out"):harness.index("X, src = apply.X")], ns)       # the phone compile belongs to the common kernel build
sys.exit('FAILED' if ns['failed'] else print('ALL OK'))
