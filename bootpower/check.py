"""check.py NEW-SCRATCH-DIR   before apply only: undo round trip, PC test of the real key code, phone compile of both files.
Writes only into the scratch folder. Idle priority, one compiler at a time."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(HERE), os.path.abspath(sys.argv[1])
os.makedirs(out)
sys.path.insert(0, HERE)
import apply  # noqa: E402

new = apply.build()
assert apply.build(True, new) == {p: apply.read(p) for p in (apply.PE, apply.SD)}
print('undo round trip: OK', flush=True)
subprocess.run([sys.executable, '-B', HERE + r'\apply.py', 'out', out], check=True)
t = new[apply.PE].decode('latin1').replace('\r\n', '\n')
cut = t[t.index('volatile unsigned int leo_boot_keys_busy;'):t.index(apply.STATE)]
with open(out + r'\keys.inc', 'w', newline='\n') as f:
    f.write(cut.replace('static unsigned int leo_continuation_active;', '').replace('extern uint64_t Leo_get_timebase(void);', '').replace('extern void ios6leo_motor_kill(void);extern void ios6leo_torch_kill(void);extern void ios6leo_lastlog_end(uint32_t);', ''))
BIN = r'E:\Tools\msys64\ucrt64\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'])
subprocess.run([BIN + r'\g++.exe', '-std=c++17', '-O1', '-Wall', '-Wno-misleading-indentation', '-static', '-I' + out, HERE + r'\test.cpp', '-o', out + r'\t.exe'], env=env, check=True)
failed = subprocess.run([out + r'\t.exe'], env=env, timeout=300).returncode
sys.stdout.flush()

source = open(W + r'\standby\check.py', encoding='utf-8').read()     # its compile commands, for these files
part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
part, n = re.subn(r"for name in \(.*?\):\n", "for name in ('pe_qsd8250_leo.c', 'IOS7LeoSDCC2.cpp'):\n", part, count=1, flags=re.S)
part, m = re.subn(re.escape("re.search('Standby|Light|_sb_|_dark|hop', x)"), "re.search('_off|matrix|writing|marked', x)", part)
assert n == 1 and m == 1
X = apply.X
ns = dict(os=os, re=re, subprocess=subprocess, sys=sys, X=X, out=out, A=os.path.dirname(apply.SD),
          R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO', E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
exec(part, ns)
sys.exit('FAILED' if failed | ns['failed'] else print('ALL OK'))
