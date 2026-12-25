"""run_chain.py [FILMS]   chain.sh at Idle priority, output to out/chain.log. Films from W/youtube/samples."""
import os
import subprocess
import sys
N = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with open(N + r'\out\chain.log', 'w') as o:
    r = subprocess.run([r'E:\Tools\msys64\usr\bin\bash.exe', N.replace('\\', '/') + '/tests/chain.sh'] + sys.argv[1:], stdout=o, stderr=subprocess.STDOUT,
                       creationflags=0x40 | 0x08000000)
print(open(N + r'\out\chain.log', errors='replace').read()[-6000:])
sys.exit(r.returncode)
