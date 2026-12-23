"""Real logger method: no duplicate append when acknowledgement is busy."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3];D=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class GraphicsRejectionLogger(unittest.TestCase):
 def test_bounded_postquota_records_retry_commit_without_reappend(self):
  src=(D/'IOS7LeoSDLogger.cpp').read_text();start='bool IOS7LeoSDLogger::observeGraphicsRejections('
  self.assertTrue(start in src,'missing reserved rejection logger')
  body=src[src.index(start):src.index('bool IOS7LeoSDLogger::observeBootArgs(')]
  h=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <assert.h>
#include "IOS7LeoGraphicsRejection.h"
#define LEO_LOG_PAYLOAD 436U
#define kIOReturnNoSpace -1
static LeoGraphicsRejectionStore store;static unsigned busyCommits,commits;static bool busyPeek;
extern "C" uint32_t ios7leo_graphics_rejection_peek(LeoGraphicsRejection*out,uint32_t*lost){if(busyPeek)return 0;return leo_graphics_rejection_peek(&store,out,lost);}
extern "C" uint32_t ios7leo_graphics_rejection_commit(uint32_t seq){commits++;if(busyCommits){busyCommits--;return 0;}return leo_graphics_rejection_commit(&store,seq);}
class IOS7LeoSDLogger {public:int result=0,loggerState=0;enum{Failed=1};bool fail=false;std::vector<std::string> lines;
 bool appendObservation(uint8_t*p,uint32_t n,uint8_t*){assert(n<436U);if(fail)return false;lines.emplace_back((char*)p,n);return true;}
 bool observeGraphicsRejections(uint32_t&,uint8_t*,uint8_t[512]);
};
'''
  tail=r'''
int main(){IOS7LeoSDLogger l;uint32_t ack=0;uint8_t payload[436],sector[512];LeoGraphicsEvent e={};
 e.kind=LEO_GRAPHICS_EVENT_METHOD;e.selector=5;e.result=0xe00002c2U;e.reason=9;e.owner_pid=13;e.client=2;e.surface=4;e.transaction_hi=5;e.transaction_lo=6;e.mismatch=70;
 for(unsigned i=0;i<19;i++)leo_graphics_rejection_record(&store,&e,737000000000ULL+i);
 assert(store.count==8&&store.lost==11);busyPeek=true;assert(l.observeGraphicsRejections(ack,payload,sector)&&!l.lines.size());busyPeek=false;
 l.fail=true;assert(!l.observeGraphicsRejections(ack,payload,sector)&&!ack&&!store.committed);l.fail=false;busyCommits=2;
 assert(l.observeGraphicsRejections(ack,payload,sector)&&l.lines.size()==1&&ack==1&&!store.committed);
 assert(l.observeGraphicsRejections(ack,payload,sector)&&l.lines.size()==1&&ack==1&&!store.committed);
 assert(l.observeGraphicsRejections(ack,payload,sector)&&l.lines.size()==2&&store.committed==2);
 for(unsigned i=0;i<32;i++)assert(l.observeGraphicsRejections(ack,payload,sector));
 assert(l.lines.size()==8&&store.committed==8&&!ack);
 assert(l.lines[0].find("RESULT=e00002c2")!=std::string::npos&&l.lines[0].find("NS=737000000000")!=std::string::npos&&l.lines[0].find("LOSS=11")!=std::string::npos);
 memset(&store,0,sizeof(store));memset(&e,255,sizeof(e));e.kind=1;e.selector=5;assert(leo_graphics_rejection_record(&store,&e,UINT64_MAX));
 assert(l.observeGraphicsRejections(ack,payload,sector)&&l.lines.size()==9);return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.cpp').write_text(h+body+tail)
   subprocess.run(['c++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(D),str(p/'test.cpp'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
  run=src[src.index('void IOS7LeoSDLogger::run()'):]
  self.assertLess(run.index('observeGraphicsRejections('),run.index('if(next>=LEO_LOG_SECTORS-256U){'))
if __name__=='__main__':unittest.main()
