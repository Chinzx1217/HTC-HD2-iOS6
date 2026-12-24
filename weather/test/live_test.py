"""live_test.py   one real question for Tokyo and New York to open-meteo.com through the program built for the PC (no test server). Idle priority."""
import ctypes
import os
import subprocess
import sys
from pathlib import Path
from urllib.parse import quote

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
H = Path(__file__).resolve().parents[1]
MSYS = Path(r'E:\Tools\msys64\usr\bin')
env = dict(os.environ, PATH=str(MSYS) + ';' + os.environ['PATH'])
exe = H / 'out' / 'host-live.exe'
posix = lambda p: '/' + p.drive[0].lower() + p.as_posix()[2:]
subprocess.run([str(MSYS / 'gcc.exe'), '-std=gnu11', '-O1', "-DLEO_CITIES=\"%s\"" % posix(H / 'out' / 'leo-weather-cities.bin'), '-o', posix(exe),
                posix(H / 'src' / 'core.c'), posix(H / 'src' / 'main.c'), '-lm'], env=env, check=True)
q = "select * from yql.query.multi where queries=\"select * from partner.weather.forecasts where (woeid=1118370 or woeid=2459115) and lang='zh-Hans' and unit='c'\""
r = subprocess.run([str(exe)], input=('GET /v1/yql?q=%s HTTP/1.1\r\nHost: x\r\n\r\n' % quote(q, safe='')).encode(), capture_output=True, timeout=55, env=env)
exe.unlink()
sys.stdout.reconfigure(encoding='utf-8')
print('exit', r.returncode, len(r.stdout), 'bytes')
print(r.stdout.decode()[:1300])
