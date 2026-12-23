"""Real SDCC driver: operational clock waits, cleanup, and slow scheduling model.

The slow model is synthetic and is not calibrated hardware timing.
"""
from pathlib import Path
import subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parent
SRC=HERE.parents[1]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class OperationalDelayTests(unittest.TestCase):
 def case(self,slow,failed_restore=False,mutate_restore=False):
  code=r'''
#define WIFI_RUNTIME_NO_MAIN
#include "runtime_fixture.c"
static unsigned fast_one,fast_fifty,restored_fifty,operational_seen,restoring;
static int timed_rpc(void*p,uint32_t cmd,uint32_t*a,uint32_t*b,uint32_t*status){
 if(cmd==58U&&*a==66U){
  if(*b==7U)operational_seen=1;
  if(*b==1U&&operational_seen){restoring=1;if(FAIL_RESTORE){*status=0;return -4;}}
 }
 return rpc(p,cmd,a,b,status);
}
static int timed_delay(void*p,uint32_t us){
 if(S.clock_selector==7U){if(us==1U)++fast_one;if(us==50U)++fast_fifty;}
 if(restoring&&us<=50U){assert(us==50U);++restored_fifty;}
 if(SLOW&&us<=50U)S.ns+=(uint64_t)us*5000ULL;
 return rt_delay(p,us);
}
int main(void){runtime_setup();io.delay_us=timed_delay;io.rpc=timed_rpc;
 assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
 if(report.runtime.result){fprintf(stderr,"result=%d verified=%u elapsed=%llu\\n",report.runtime.result,report.runtime.firmware_verified,(unsigned long long)report.elapsed_ns);return 1;}
 assert(report.bus_profile_valid&&report.bus_requested_hz==25000000U&&report.bus_width==4U);
 assert(fast_one>1000U&&fast_fifty<100U&&restored_fifty>=6U);
 assert(report.runtime.firmware_verified==sizeof(image)&&report.runtime.token_verified);
 assert(!memcmp(image,ram,sizeof(image)));assert(report.cleanup_result==(FAIL_RESTORE?-4:0));return 0;
}
'''.replace('SLOW','1'if slow else'0').replace('FAIL_RESTORE','1'if failed_restore else'0')
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'case.c').write_text(code);driver=SRC/'leo_wifi_sdio.c'
   if mutate_restore:
    text=driver.read_text();old='p->write_delay_us=50U;\n if(p->clock_changed)';assert old in text;driver=p/'driver.c';driver.write_text(text.replace(old,'if(p->clock_changed)',1))
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),'-I'+str(HERE),str(p/'case.c'),str(driver),str(SRC/'leo_wifi_download.c'),'-o',str(p/'case')],check=True)
   result=subprocess.run([str(p/'case')],capture_output=True,text=True,timeout=30);self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)if mutate_restore else self.assertEqual(result.returncode,0,result.stdout+result.stderr)
 def test_actual_download_uses_operational_clock_wait_and_restores_identification_wait(self):self.case(False)
 def test_progressing_download_survives_slow_scheduling_without_extending_deadline(self):self.case(True)
 def test_failed_clock_restore_keeps_conservative_wait_and_records_failure(self):self.case(False,True)
 def test_missing_cleanup_restore_is_detected(self):self.case(False,False,True)
if __name__=='__main__':unittest.main()
