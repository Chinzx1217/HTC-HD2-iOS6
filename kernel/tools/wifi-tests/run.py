#!/usr/bin/env python3
from pathlib import Path
import subprocess,sys,tempfile
r=Path(__file__).resolve().parents[2];src=r/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
for name in [a for a in sys.argv[1:] if not a.startswith('--')] or ['proc','sdio']:
 missing=[p for p in [src/('leo_proc_comm.c' if name=='proc' else 'leo_wifi_sdio.c')] if not p.exists()]
 assert not missing,'missing production implementation: '+str(missing)
 with tempfile.TemporaryDirectory(prefix='hd2-wifi-') as t:
  out=Path(t)/name
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-O1','-fsanitize=address,undefined','-pthread','-I'+str(src),str(Path(__file__).with_name(name+'_fixture.c')),str(src/('leo_proc_comm.c' if name=='proc' else 'leo_wifi_sdio.c')),*([str(src/'leo_wifi_download.c')] if name=='sdio' else []),'-o',str(out)],check=True)
  if name=='sdio' and '--review-red' in sys.argv:
   for case in ['r4','f1','block','spacing','b0']:
    a=subprocess.run([str(out),case],capture_output=True,text=True,timeout=20);print(case,'RED' if a.returncode else 'GREEN',a.stderr.splitlines()[0] if a.stderr else '')
  else:subprocess.run([str(out)],check=True,timeout=20)
