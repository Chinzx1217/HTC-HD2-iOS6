"""release.py   build.py, then the new hash goes into card_music.py"""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

H = Path(__file__).resolve().parent
print(subprocess.run([sys.executable, '-B', str(H / 'build.py')], capture_output=True, text=True, check=True).stdout.splitlines()[-1])
h = hashlib.sha256((H / 'out/Music~iphone').read_bytes()).hexdigest()
p = H / 'card_music.py'
t, n = re.subn(r"(NEW = H .*?, ')[0-9a-f]{64}'", lambda m: m[1] + h + "'", p.read_text(encoding='utf-8'))
assert n == 1
p.write_text(t, encoding='utf-8', newline='\n')
print(h)
