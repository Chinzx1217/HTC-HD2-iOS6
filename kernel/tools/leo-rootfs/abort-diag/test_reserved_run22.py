from pathlib import Path
import unittest,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[3];D=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class ReservedTests(unittest.TestCase):
 def test_bounded_power_and_profile_after_ordinary_quota(self):
  s=(D/'IOS7LeoSDLogger.cpp').read_text();self.assertTrue('bool IOS7LeoSDLogger::observeRun22(' in s,'missing reserved snapshots')
  a=s.index('bool IOS7LeoSDLogger::observeRun22(');b=s.index('bool IOS7LeoSDLogger::observeTouchWake(',a);body=s[a:b]
  h=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "leo_frame_profile.h"
#include "leo_mdp_ppp.h"
#include "IOS6LeoPowerObservation.h"
#define LEO_LOG_PAYLOAD 436
#define kIOReturnNoSpace -1
static uint64_t ns;static unsigned p0,qd,qu,frame;static uint64_t log_now_ns(){return ns;}
extern "C" void ios6leo_backlight_observe(LeoPowerObservation*p){p->available=1;p->power0_requests=p0;p->last_hardware_level=512;}
extern "C" void ios6leo_button_power_counts(uint32_t*p){p[0]=qd;p[1]=qu;}
extern "C" void ios6leo_frame_profile_observe(LeoFrameProfile*p){p->known=1;p->samples=++frame;}
extern "C" void ios6leo_ppp_snapshot(LeoPPPState*p){p->timeouts=1;p->late_retired=1;}
class IOS7LeoSDLogger{public:uint64_t startNs;int result,loggerState;enum{Failed};unsigned records,powers,frames,ppps;bool appendObservation(uint8_t*b,uint32_t n,uint8_t*){assert(n<436);records++;if(!memcmp(b,"BOOTPOWER",9))powers++;if(!memcmp(b,"BOOTFRAME",9))frames++;if(!memcmp(b,"BOOTPPP",7))ppps++;return true;}bool observeRun22(uint32_t&,uint32_t[6],uint8_t*,uint8_t[512]);};
'''
  m=r'''
int main(){IOS7LeoSDLogger l={};uint32_t stage=0,state[6];memset(state,255,sizeof(state));state[5]=0;uint8_t payload[436],sector[512];assert(l.observeRun22(stage,state,payload,sector)&&l.powers==1&&l.frames==3);assert(l.observeRun22(stage,state,payload,sector)&&l.powers==1);qd++;assert(l.observeRun22(stage,state,payload,sector)&&l.powers==2);p0++;assert(l.observeRun22(stage,state,payload,sector)&&l.powers==3);for(int i=0;i<100;i++){qd++;ns=700000000000ULL;assert(l.observeRun22(stage,state,payload,sector));}assert(l.powers==24&&stage==8&&l.frames==24&&l.ppps==8&&l.records==56);}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'h.cpp').write_text(h+body+m);subprocess.run(['c++','-I',str(D),'-I',str(ROOT/'xnu/pexpert/arm'),'-fsanitize=address,undefined',str(p/'h.cpp'),'-o',str(p/'h')],check=True);subprocess.run([str(p/'h')],check=True)
  run=s[s.index('void IOS7LeoSDLogger::run()'):];self.assertLess(run.index('observeRun22('),run.index('if(next>=LEO_LOG_SECTORS-256U){'))
if __name__=='__main__':unittest.main()
