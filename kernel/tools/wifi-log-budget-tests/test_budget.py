from pathlib import Path
import os,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class WiFiLogBudgetTests(unittest.TestCase):
 def compile_run(self,code,cxx=False):
  with tempfile.TemporaryDirectory(prefix='wifi-log-budget-',dir=os.environ.get('TMPDIR')) as d:
   p=Path(d);f=p/('test.cpp'if cxx else'test.c');f.write_text(code)
   subprocess.run(['clang++'if cxx else'clang','-std=c++11'if cxx else'-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(SRC),str(f),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
 def test_actual_header_boundaries_success_only_commit_and_infinite_changes(self):
  self.assertTrue((SRC/'leo_wifi_log_budget.h').exists(),'bounded WIFICONTROL policy is absent')
  self.compile_run(r'''#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "leo_wifi_log_budget.h"
int main(void){
 struct leo_wifi_log_budget b={0};
 assert(LEO_WIFI_LOG_STOP_SECTOR==1856U);
 assert(leo_wifi_log_next(&b,1792,1)==LEO_WIFI_LOG_DATA);
 assert(leo_wifi_log_next(&b,1855,1)==LEO_WIFI_LOG_DATA);
 assert(leo_wifi_log_next(&b,1856,1)==LEO_WIFI_LOG_NONE);
 assert(leo_wifi_log_next(&b,2048,1)==LEO_WIFI_LOG_NONE);
 assert(leo_wifi_log_next(0,1792,1)==LEO_WIFI_LOG_NONE);
 assert(leo_wifi_log_next(&b,1792,0)==LEO_WIFI_LOG_NONE);
 assert(!leo_wifi_log_complete(&b,1856,1,LEO_WIFI_LOG_DATA,1));
 assert(!b.data_records&&!b.last_sequence&&!b.quota_noted);
 assert(!leo_wifi_log_complete(&b,1792,1,LEO_WIFI_LOG_DATA,0));
 assert(!b.data_records&&!b.last_sequence&&!b.quota_noted);
 assert(leo_wifi_log_next(&b,1792,1)==LEO_WIFI_LOG_DATA);
 assert(!leo_wifi_log_complete(&b,1792,1,LEO_WIFI_LOG_QUOTA,1));
 uint32_t sector=1792;
 for(uint32_t sequence=1;sequence<=31;sequence++){
  assert(leo_wifi_log_next(&b,sector,sequence)==LEO_WIFI_LOG_DATA);
  assert(leo_wifi_log_complete(&b,sector,sequence,LEO_WIFI_LOG_DATA,1));
  assert(leo_wifi_log_next(&b,sector,sequence)==LEO_WIFI_LOG_NONE);
  ++sector;
 }
 assert(b.data_records==31&&!b.quota_noted);
 assert(leo_wifi_log_next(&b,sector,32)==LEO_WIFI_LOG_QUOTA);
 assert(!leo_wifi_log_complete(&b,sector,32,LEO_WIFI_LOG_QUOTA,0));
 assert(!b.quota_noted&&b.last_sequence==31);
 assert(leo_wifi_log_next(&b,sector,32)==LEO_WIFI_LOG_QUOTA);
 assert(leo_wifi_log_complete(&b,sector,32,LEO_WIFI_LOG_QUOTA,1));++sector;
 assert(sector==1824&&b.data_records==31&&b.quota_noted==1);
 for(uint32_t sequence=33;sequence<1000000;sequence++)
  assert(leo_wifi_log_next(&b,sector,sequence)==LEO_WIFI_LOG_NONE);
 struct leo_wifi_log_budget edge={31,0,31};
 assert(leo_wifi_log_next(&edge,1855,32)==LEO_WIFI_LOG_QUOTA);
 assert(leo_wifi_log_next(&edge,1856,32)==LEO_WIFI_LOG_NONE);
 assert(leo_wifi_log_complete(&edge,1855,32,LEO_WIFI_LOG_QUOTA,1));
 assert(leo_wifi_log_next(&edge,1856,33)==LEO_WIFI_LOG_NONE);
 puts("actual WiFi budget: 31data+1quota, no reserved-tail append, failure remains retryable PASS");
 return 0;
}''')
 def test_actual_logger_block_obeys_policy_and_retries_same_snapshot(self):
  self.assertTrue((SRC/'leo_wifi_log_budget.h').exists(),'bounded WIFICONTROL policy is absent')
  text=(SRC/'IOS7LeoSDLogger.cpp').read_text();a=text.index('  LeoWiFiControllerState wifiController;');b=text.index('  if(!observeRun22(',a)
  self.compile_run(r'''#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "IOS6LeoWiFiController.h"
#include "leo_wifi_log_budget.h"
static LeoWiFiControllerState current;
int ios6leo_wifi_controller_snapshot(LeoWiFiControllerState *p){*p=current;return current.sequence!=0;}
class Logger {public:
 uint32_t next;leo_wifi_log_budget wifiBudget;unsigned data,quota,failures;bool fail;
 bool appendObservation(uint8_t *p,uint32_t n,uint8_t*){
  assert(next<1856&&n>0&&n<436&&!memcmp(p,"WIFICONTROL ",12));
  if(fail){fail=false;++failures;return false;}
  if(!memcmp(p,"WIFICONTROL QUOTA ",18))++quota;else ++data;
  ++next;return true;
 }
 void observe(uint8_t *payload,uint8_t *sector){
'''+text[a:b]+r'''
 }
};
int main(){
 Logger s={};s.next=1792;uint8_t payload[436],sector[512];
 for(unsigned i=1;i<=31;i++){current.sequence=i;s.observe(payload,sector);}
 assert(s.data==31&&s.quota==0&&s.next==1823);
 current.sequence=32;s.fail=true;s.observe(payload,sector);
 assert(s.failures==1&&s.quota==0&&!s.wifiBudget.quota_noted&&s.next==1823);
 s.observe(payload,sector);assert(s.quota==1&&s.next==1824&&s.wifiBudget.quota_noted==1);
 for(unsigned i=33;i<100000;i++){current.sequence=i;s.observe(payload,sector);}
 assert(s.data==31&&s.quota==1&&s.next==1824);
 Logger edge={};edge.next=1855;current.sequence=1;edge.fail=true;edge.observe(payload,sector);
 assert(edge.next==1855&&!edge.wifiBudget.data_records);
 edge.observe(payload,sector);assert(edge.next==1856&&edge.data==1);
 for(unsigned i=2;i<100000;i++){current.sequence=i;edge.observe(payload,sector);}
 assert(edge.next==1856&&edge.data==1&&edge.quota==0);
 puts("actual logger block: finite controller records, tail retained, append failure not acknowledged PASS");
}''',True)
if __name__=='__main__':unittest.main()
