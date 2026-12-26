"""test_kernel.py SCRATCH   compiles the patched driver alone for the phone and runs torch's PC test plus the steps against the chip model. Tree only read."""
import os
import shutil
import subprocess
import sys

H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
out = os.path.abspath(sys.argv[1])
os.makedirs(out + r'\torch\tools', exist_ok=True)
subprocess.run([sys.executable, '-B', H + r'\apply.py', '--out', out + r'\torch\src'], check=True)
shutil.copyfile(W + r'\torch\src\IOS6LeoTorch.h', out + r'\torch\src\IOS6LeoTorch.h')
t = open(W + r'\torch\tools\host_test.cpp', encoding='utf-8').read()
a, b = t.index(' static const double ratio[17]'), t.index('return chip.r[2] == 4')
t = t[:a] + ''' static const double ratio[17] = {0, 1/2.0, 1/3.8, 1/5.5, 1/7.3, 1/8.9, 1/10.5, 1/12.2, 1/13.8, 1/14.9, 1/16.5, 1/18.0, 1/19.6, 1/21.1, 1/22.6, 1/24.0, 0};
 static const double share[17] = {0, 1, .89, .79, .71, .63, .56, .50, .45, .40, .36, .32, .28, .25, .22, .20, 0};
 double movie = share[chip.r[0]]; ''' + t[b:]
end = ' CHECK(maxPercent < 10.01); puts("ALL OK"); return 0;'
kill = ' irq = 0; ios6leo_torch_kill();'
assert t.count(end) == t.count(kill) == 1
t = t.replace(kill, ''' torchSet(0);
 { auto set = [](unsigned s) { OSDictionary *d = level(1); d->m["step"] = new OSNumber(s); return torchService->setProperties(d); };
  double was = 0; for (unsigned s = 1; s <= 23; s++) { CHECK(!set(s)); step(1000000); CHECK(percent() > was * 1.03 && percent() < 10.01); CHECK(torchService->p["step"] == s); was = percent(); printf("%u:%.2f ", s, was); } puts("");
  CHECK(set(24) && set(0) && torchStep == 23);
  for (unsigned a = 1; a <= 23; a++) for (unsigned b = 1; b <= 23; b++) { CHECK(!set(a)); step(1000000); double x = percent(); maxPercent = 0; CHECK(!set(b)); step(1000000); double y = percent();
   CHECK(maxPercent <= (x > y ? x : y) + 1e-9 && y > 0); torchUntil = torchNow() + 300000000000ULL; }
  puts("every step to every step: never brighter than the brighter one");
  torchSet(0); CHECK(!set(12)); run(500); CHECK(torchLevel); CHECK(!set(20)); run(95); CHECK(torchLevel); run(10); CHECK(!torchLevel); puts("moving the slider does not lengthen the time");
  int n = 0; for (int at = 0; ; at++) { torchSet(0); CHECK(!set(6)); stall = 700000; stallAt = at; IOReturn r = set(23); if (stall) { CHECK(!r); stall = 0; break; } CHECK(r == kIOReturnIOError && !torchLevel); step(1000000); CHECK(!percent()); ++n; }
  stalled = false; printf("stall at each of %d edges while moving: off\\n", n); torchSet(0);
  OSDictionary *o = level(0); o->m["step"] = new OSNumber(9); CHECK(!set(9) && !torchService->setProperties(o) && !torchLevel); maxPercent = 0; CHECK(!torchSet(1)); }
''' + kill)
open(out + r'\torch\tools\host_test.cpp', 'w', encoding='utf-8', newline='\n').write(t)
c = open(W + r'\torch\tools\check.py', encoding='utf-8').read()
line = "W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))"
assert c.count(line) == 1 and c.count("W + r'\\torch'") == 1
c = c.replace(line, 'W = %r' % W).replace("W + r'\\torch'", repr(out + r'\torch'))
open(out + r'\torch\tools\check.py', 'w', encoding='utf-8').write(c)
sys.exit(subprocess.run([sys.executable, '-B', '-X', 'utf8', out + r'\torch\tools\check.py', out + r'\build']).returncode)
