"""Exercise the real native worker and reserved logger block at their boundaries."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'

class B0NativeTests(unittest.TestCase):
 def run_cpp(self,source,link_production=True):
  with tempfile.TemporaryDirectory(prefix='hd2-b0-native-') as temp:
   p=Path(temp);f=p/'fixture.cpp';f.write_text(source);out=p/'fixture'
   common=['-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(SRC)]
   objects=[]
   if link_production:
    obj=p/'production.o';subprocess.run(['cc','-std=c99',*common,'-c',str(SRC/'leo_wifi_sdio.c'),'-o',str(obj)],check=True);objects=[str(obj)];dl=p/'download.o';subprocess.run(['cc','-std=c99',*common,'-c',str(SRC/'leo_wifi_download.c'),'-o',str(dl)],check=True);objects.append(str(dl))
   subprocess.run(['c++','-std=c++11',*common,str(f),*objects,'-o',str(out)],check=True)
   subprocess.run([str(out)],check=True)

 def test_real_reserved_logger_emits_all_parts_once_and_retries_failure(self):
  s=(SRC/'IOS7LeoSDLogger.cpp').read_text();a=s.index('  uint32_t wifiNow;leo_wifi_report wifiReport;');b=s.index('  LeoWiFiControllerState wifiController;',a)
  self.run_cpp(r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_wifi_sdio.h"
#define LEO_LOG_PAYLOAD 436
static bool available;static uint32_t state;static leo_wifi_report report;
extern "C" int ios6leo_wifi_snapshot(uint32_t *s,leo_wifi_report *r){if(!available)return 0;*s=state;*r=report;return 1;}
class Logger{public:uint32_t wifiState;unsigned records;int fail_at;
 bool appendObservation(uint8_t *p,uint32_t n,uint8_t*){assert(n>0&&n<436);assert(!memcmp(p,"BOOTWIFI ",9));records++;return fail_at!=(int)records;}
 void observe(uint8_t *payload,uint8_t *sector){
'''+s[a:b]+r'''
return;}};
int main(){Logger logger={};uint8_t payload[436],sector[512];
 logger.observe(payload,sector);assert(logger.records==0);
 available=true;state=3;report.inventory_attempted=1;report.inventory_result=-14;
 logger.observe(payload,sector);assert(logger.records==11&&logger.wifiState==3);
 logger.observe(payload,sector);assert(logger.records==11);
 state=4;logger.fail_at=13;logger.observe(payload,sector);assert(logger.records==13&&logger.wifiState==3);
 logger.fail_at=0;logger.observe(payload,sector);assert(logger.records==24&&logger.wifiState==4);
 puts("real reserved Wi-Fi logger: eleven bounded parts, once per state, failed append retried PASS");
}
''')

 def test_real_worker_keeps_identity_and_inventory_outcomes_separate(self):
  s=(SRC/'IOS6LeoWiFiDiagnostic.cpp').read_text();a=s.index(' static void worker(');b=s.index('\npublic:',a);worker=s[a:b]
  c=(SRC/'leo_wifi_sdio.c').read_text();formatter=c[c.index('int leo_wifi_format_report('):]
  source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_wifi_sdio.h"
typedef int wait_result_t;
static unsigned logs,terminated,published;static leo_wifi_report input,output;
static void IOSleep(unsigned){}
static void IOLog(const char*,...){logs++;}
static void publish(uint32_t state,const leo_wifi_report *r){if(state==2){assert(!r);return;}assert(state==3);published++;output=*r;}
static void thread_terminate_self(){terminated++;}
extern "C" int leo_wifi_probe(const leo_wifi_io*,leo_wifi_report *r){*r=input;return r->result;}
class IOS6LeoWiFiDiagnostic{public:
 const char *names[48];unsigned long long values[48];unsigned count,released;
 static uint32_t read(void*,unsigned){return 0;}static void write(void*,unsigned,uint32_t){}
 static uint64_t now(void*){return 0;}static int delay(void*,uint32_t){return 1;}
 static int rpc(void*,uint32_t,uint32_t*,uint32_t*,uint32_t*){return 0;}
 static void shutdown(void*,int){}static uint32_t gate(void*,int){return 0;}static uint32_t irq(void*){return 0;}
 void setProperty(const char *n,bool v){assert(count<48);names[count]=n;values[count++]=v;}
 void setProperty(const char *n,unsigned long long v,unsigned){assert(count<48);names[count]=n;values[count++]=v;}
 unsigned long long get(const char *n){for(unsigned i=0;i<count;i++)if(!strcmp(n,names[i]))return values[i];assert(!"missing property");return 0;}
 void release(){released++;}
'''+worker+r'''
};
int main(){IOS6LeoWiFiDiagnostic worker={};input.result=0;input.inventory_attempted=1;input.inventory_result=-14;
 IOS6LeoWiFiDiagnostic::worker(&worker,0);
 assert(worker.get("IdentityValid")==1&&worker.get("CoreInventoryValid")==0);
 assert(worker.get("CoreInventoryResult")==static_cast<unsigned long long>(static_cast<int64_t>(-14)));
 assert(worker.get("RAMSizeKnown")==0&&worker.released==1&&logs==11&&published==1&&terminated==1);
 assert(output.inventory_result==-14&&output.result==0);
 worker.count=0;logs=0;input.inventory_result=0;input.ram_known=1;input.ram_size=294912;
 input.runtime.attempted=1;input.runtime.result=-17;input.runtime.ram_size=294912;input.runtime.firmware_verified=32768;
 input.boot.attempted=1;input.boot.result=-20;input.boot.arm_release_attempted=1;input.boot.version_valid=1;input.boot.mac_policy=2;
 IOS6LeoWiFiDiagnostic::worker(&worker,0);
 assert(worker.get("CoreInventoryValid")==1&&worker.get("RAMSizeKnown")==1&&worker.get("RAMSize")==294912&&logs==11);
 assert(worker.get("CorePrepareAttempted")==1&&worker.get("CorePrepareResult")==static_cast<unsigned long long>(static_cast<int64_t>(-17)));
 assert(worker.get("PreparedRAMSize")==294912&&worker.get("FirmwareBytesVerified")==32768&&worker.get("DownloadTokenVerified")==0);
 assert(worker.get("FirmwareBootAttempted")==1&&worker.get("FirmwareBootResult")==static_cast<unsigned long long>(static_cast<int64_t>(-20)));
 assert(worker.get("ARMReleaseAttempted")==1&&worker.get("FirmwareVersionValid")==1&&worker.get("FirmwareMACMatchesConfiguration")==0&&worker.get("MACConfigurationPolicy")==2);
 puts("real Wi-Fi worker: physical identity distinct from optional inventory/RAM validity PASS");
}
'''
  self.run_cpp(source+formatter,False)
if __name__=='__main__':unittest.main()
