#!/usr/bin/env python3
"""Compile the actual controller and config/FAT C with explicit host mocks."""
from pathlib import Path
import json,os,subprocess,sys,hashlib
HERE=Path(__file__).resolve().parent
SRC=HERE.parents[1]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
BUILD=HERE/'.build';BUILD.mkdir(exist_ok=True)
# Prevent any private production payload, present or absent, entering the test.
# The production controller.cpp is included unchanged; only this header path is
# virtually mapped to our explicit tiny synthetic fixture.
overlay={'version':0,'roots':[{'type':'file','name':str(SRC/'IOS6LeoWiFiPayload.inc'),'external-contents':str(HERE/'include/IOS6LeoWiFiPayload.inc')}]}
(BUILD/'overlay.json').write_text(json.dumps(overlay))
flags=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-Wall','-Wextra','-Werror']
objects=[]
for name in ['fat_locator.c','leo_wifi_config.c']:
 out=BUILD/(name+'.o');objects.append(str(out))
 subprocess.run(['clang','-std=c99',*flags,'-I'+str(SRC),'-c',str(SRC/name),'-o',str(out)],check=True,timeout=60)
environment=dict(os.environ,ASAN_OPTIONS='halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
cases=['background-worker','missing','empty','malformed','bsd-not-ready','stop-before-ready','stop-ready','stop-during-wait','open-failure','partial-open','map-failure','network-failure','name-failure','poll-failure','join-failure','valid','wpa','publication','trylock','registration','numeric-snapshot','thread-failure','publication-failures','retain-lifetime']
for present in [1,0]:
 binary=BUILD/('controller-'+str(present))
 subprocess.run(['clang++','-std=c++17',*flags,'-Wno-builtin-macro-redefined','-DTEST_PAYLOAD='+str(present),'-I'+str(HERE),'-I'+str(HERE/'include'),'-I'+str(SRC),'-ivfsoverlay',str(BUILD/'overlay.json'),str(HERE/'test_controller.cpp'),*objects,'-o',str(binary)],check=True,timeout=60)
 for case in cases if present else ['missing','malformed','valid','bsd-not-ready']:
  subprocess.run([str(binary),case],env=environment,check=True,timeout=20)
print('PASS controller source/FAT/config sanitizer execution: 28 isolated cases; no hardware/RF evidence')

if '--mutations' in sys.argv:
 source=SRC/'IOS6LeoWiFiController.cpp';original=source.read_text()
 mutations=[
  ('config-gate','if(cfg!=LEO_WIFI_CONFIG_OK)','if(false)','missing'),
  ('stop-gate','if(stopRequested||!networkInitialized)','if(!networkInitialized)','stop-ready'),
  ('trylock-retry','if(!IOLockTryLock(s->backendLock))return LEO_WIFI_TX_RETRY;','if(!IOLockTryLock(s->backendLock))return LEO_WIFI_TX_ACCEPTED;','trylock'),
  ('typed-snapshot','link?kOSBooleanTrue:kOSBooleanFalse','v','publication'),
  ('worker-retain','retain();thread_t thread','thread_t thread','retain-lifetime'),
  ('callout-lock','IOLockUnlock(backendLock);\n   if(stats.fault)','/* mutation: lock still held */\n   if(stats.fault)','valid'),
 ]
 for name,before,after,case in mutations:
  assert original.count(before)==1,(name,'production source changed; update deliberate mutation anchor')
  changed=BUILD/(name+'.cpp');changed.write_text(original.replace(before,after,1))
  mutant={'version':0,'roots':overlay['roots']+[{'type':'file','name':str(source),'external-contents':str(changed),'use-external-name':False}]}
  path=BUILD/(name+'.json');path.write_text(json.dumps(mutant));binary=BUILD/('mutant-'+name)
  subprocess.run(['clang++','-std=c++17',*flags,'-Wno-builtin-macro-redefined','-DTEST_PAYLOAD=1','-I'+str(HERE),'-I'+str(HERE/'include'),'-I'+str(SRC),'-ivfsoverlay',str(path),str(HERE/'test_controller.cpp'),*objects,'-o',str(binary)],check=True,timeout=60)
  r=subprocess.run([str(binary),case],env=environment,capture_output=True,text=True,timeout=20)
  assert r.returncode!=0,(name,'test did not detect deliberate production regression')
  assert 'Assertion failed:' in r.stderr or 'ERROR: AddressSanitizer' in r.stderr,(name,r.stderr)
  print('DETECTED test-only mutation:',name)
 assert source.read_text()==original,'production source changed during mutation check'
 print('PASS six deliberate test-only regressions detected; actual production file unchanged')
result={'controller_sha256':hashlib.sha256((SRC/'IOS6LeoWiFiController.cpp').read_bytes()).hexdigest(),'actual_sources':['IOS6LeoWiFiController.cpp','leo_wifi_config.c','fat_locator.c'],'isolated_cases':len(cases)+4,'payload':'tiny explicit TEST fixture through VFS; never private firmware','sanitizers':['address','undefined'],'rf_exercised':False,'device_accessed':False}
(BUILD/'TEST-RESULT.json').write_text(json.dumps(result,indent=2)+'\n')
