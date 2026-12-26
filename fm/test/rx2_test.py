"""rx2_test.py SCRATCHDIR   fix_rx2.py on a copy: PC test of volume and band numbers, undo gives the same bytes, syntax check of the kernel file."""
import importlib.util
import re
import subprocess
import sys
from pathlib import Path

H, S = Path(__file__).resolve().parents[1], Path(sys.argv[1])
A = H.parent / 'xnu-hd2/xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
S.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, '-X', 'utf8', '-B', str(H / 'fix_rx2.py'), 'out', str(S)], check=True)
new, old = (S / 'IOS6LeoFM.h').read_bytes(), (A / 'IOS6LeoFM.h').read_bytes()
spec = importlib.util.spec_from_loader('e', None)
m = importlib.util.module_from_spec(spec)
exec((H / 'fix_rx2.py').read_text(encoding='utf-8').rsplit('\nmain()', 1)[0], dict(m.__dict__, __file__=str(H / 'fix_rx2.py')), m.__dict__)
back = new
eol = b'\r\n' if old.count(b'\r\n') * 2 > old.count(b'\n') else b'\n'
for _, a, b in reversed(m.EDITS):
    a, b = (x.encode().replace(b'\n', eol) for x in (a, b))
    assert back.count(b) == 1, b[:60]
    back = back.replace(b, a)
assert back == old
print('undo: same bytes')
core = re.search(r'/\* FM CORE BEGIN.*?/\* FM CORE END \*/', new.decode(), re.S).group(0)
(S / 'core.inc').write_text(core, encoding='utf-8')
(S / 't.cpp').write_text("""#include <stdint.h>
#include <stdio.h>
#include "core.inc"
int main(){int bad=0;
#define C(x) if(!(x)){bad++;printf("FAILED %s\\n",#x);}
 C(fm_volume(0)==0);C(fm_volume(1)==32);C(fm_volume(38)==32);C(fm_volume(32768)==255);C(fm_volume(99999)==255);C(fm_volume(8192)==127);
 int last=0;for(uint32_t g=0;g<=32768;g++){int v=fm_volume(g);C(v>=last&&v<=255);last=v;}
 int o[4];const int8_t p[7]={-112,-112,-112,-99,-107,-112,-60};fm_band_numbers(p,7,o);C(o[0]==-112&&o[1]==-60&&o[2]==3&&o[3]==1);
 fm_band_numbers(p,0,o);C(o[1]==-128&&!o[2]);const int8_t q[1]={-95};fm_band_numbers(q,1,o);C(o[0]==-95&&o[1]==-95&&o[2]==1&&o[3]==1);
 puts(bad?"FAILED":"core: all passed");return bad!=0;}
""", encoding='utf-8')
CC = next(p for p in (Path(r'E:\Tools\msys64\ucrt64\bin\g++.exe'), Path(r'E:\Tools\msys64\mingw64\bin\g++.exe'), Path(r'E:\Tools\msys64\usr\bin\g++.exe')) if p.exists())
import os  # noqa: E402
env = dict(os.environ, PATH=str(CC.parent) + ';' + os.environ['PATH'])
subprocess.run([str(CC), '-Wall', '-Wextra', '-Wno-unused-function', str(S / 't.cpp'), '-o', str(S / 't.exe')], env=env, check=True)
subprocess.run([str(S / 't.exe')], env=env, check=True)
(S / 'IOS6LeoBluetooth.cpp').write_bytes((A / 'IOS6LeoBluetooth.cpp').read_bytes())
subprocess.run([r'E:\Tools\msys64\usr\bin\bash.exe', str(H / 'test/kcheck.sh'), str(S / 'IOS6LeoBluetooth.cpp')])
