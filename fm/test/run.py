"""run.py SCRATCHDIR   PC test of the command, band and RDS parts, then the check of the patched kernel files. Idle priority, writes only there."""
import ctypes
import re
import subprocess
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
H, S = Path(__file__).resolve().parents[1], Path(sys.argv[1])
S.mkdir(parents=True, exist_ok=True)
text = (H / 'src/IOS6LeoFM.h').read_text(encoding='utf-8')
(S / 'core.inc').write_text(re.search(r'/\* FM CORE BEGIN.*?/\* FM CORE END \*/', text, re.S).group(0), encoding='utf-8')
clang = next(p for p in (Path(r'E:\Tools\llvm\bin\clang++.exe'), Path(r'E:\Tools\msys64\ucrt64\bin\g++.exe'), Path(r'E:\Tools\msys64\mingw64\bin\g++.exe'),
                         Path(r'E:\Tools\msys64\usr\bin\g++.exe'), Path(r'C:\Program Files\LLVM\bin\clang++.exe')) if p.exists())
import os  # noqa: E402
env = dict(os.environ, PATH=str(clang.parent) + ';' + os.environ['PATH'])
r = subprocess.run([str(clang), '-O1', '-Wall', '-Wextra', '-I', str(S), str(H / 'test/core_test.cpp'), '-o', str(S / 'core_test.exe')], env=env)
if r.returncode or subprocess.run([str(S / 'core_test.exe')], env=env).returncode:
    sys.exit('CORE TEST FAILED')
subprocess.run([sys.executable, '-B', str(H / 'apply.py'), 'out', str(S / 'k')], check=True)
subprocess.run([r'E:\Tools\msys64\usr\bin\bash.exe', str(H / 'test/kcheck.sh')] + [str(S / 'k' / n) for n in ('IOS6LeoBluetooth.cpp', 'IOS6LeoAudio.cpp', 'IOS6LeoUSBSerial.cpp')])
