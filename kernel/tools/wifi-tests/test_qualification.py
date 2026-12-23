"""Source-driven WPA event and control-deadline regression from physical RUN47."""
from pathlib import Path
import subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parent
SRC=HERE.parents[1]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class QualificationTests(unittest.TestCase):
 def run_case(self,name,replacement,case='wpa'):
  base=(HERE/'association_fixture.c').read_text();text=replacement(base);self.assertNotEqual(text,base)
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);c=p/(name+'.c');c.write_text(text);exe=p/'case'
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),'-I'+str(HERE),str(c),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(exe)],check=True)
   r=subprocess.run([str(exe),case],capture_output=True,text=True,timeout=30)
   self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_zero_address_keyed_event_requires_current_firmware_identity(self):
  self.run_case('zero-keyed',lambda s:s.replace('e[48]=2;e[53]=9;wire_frame','if(type!=46U){e[48]=2;e[53]=9;}wire_frame'))
 def test_valid_control_reply_over_poll_slice_within_control_deadline(self):
  def asynchronous(s):
   s=s.replace('static uint8_t pmk[32];','''static uint8_t pmk[32];
static uint64_t reply_ready_ns;
static int delayed_read(uint32_t a,uint32_t*v){int h=extra_read(a,v);if(a==0x18002020U&&S.ns<reply_ready_ns)*v&=~0x40U;return h;}''')
   s=s.replace('if(cmd==25U){store32(out,3);','if(cmd==25U){reply_ready_ns=S.ns+1100000000ULL;store32(out,3);')
   return s.replace('bf_live_reply=associate_reply;for(unsigned i=0;','bf_live_reply=associate_reply;rt_extra_read=delayed_read;for(unsigned i=0;',1)
  self.run_case('slow-query',asynchronous,'open')
 def test_nonzero_foreign_keyed_cannot_override_unauthenticated_firmware(self):
  self.run_case('foreign-keyed',lambda s:s.replace('firmware_auth_status=6','firmware_auth_status=0').replace('e[48]=2;e[53]=9;wire_frame','e[48]=2;e[53]=type==46U?10U:9U;wire_frame').replace('if(!strcmp(argv[1],"keyfail"))assert','if(security_mode==2)assert').replace('!state().link_up&&!state().association);\n else {assert','!state().link_up&&state().association);\n else {assert'))
 def test_zero_keyed_with_current_wrong_ssid_never_qualifies(self):
  def inject(s):
   s=s.replace('e[48]=2;e[53]=9;wire_frame','if(type!=46U){e[48]=2;e[53]=9;}wire_frame')
   point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
   return s.replace(point,' wrong_ssid=1;event(16,0,1);event(0,0,0);event(46,6,0);assert(!state().link_up&&!state().fault);wrong_ssid=0;poll_ok(1);assert(state().link_up);close_live();return 0;'+point)
  self.run_case('wrong-ssid-zero',inject)
 def test_failed_key_exchange_keeps_link_down(self):
  self.run_case('failed-keyed-zero',lambda s:s.replace('e[48]=2;e[53]=9;wire_frame','if(type!=46U){e[48]=2;e[53]=9;}wire_frame'),'keyfail')
 def test_control_phases_are_separate_and_disconnect_invalidates_candidate(self):
  session=(HERE/'session_fixture.c').read_text().replace('#include <stdlib.h>','#include <stdlib.h>\nstatic unsigned manual_qualification;').replace('if(e>=0){int q=leo_wifi_session_qualify','if(e>=0&&!manual_qualification){int q=leo_wifi_session_qualify')
  text=(HERE/'association_fixture.c').read_text()
  point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
  text=text.replace(point,r'''
 manual_qualification=1;event(16,0,1);event(0,0,0);event(46,6,0);assert(!state().link_up);
 unsigned before=command_n;
 assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before+1&&commands[command_n-1]==25U);
 event(12,0,0);before=command_n;
 assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before);
 command_n=0;assert(leo_wifi_session_join(live,(const uint8_t*)"lab",3,2,pmk)==0);
 event(16,0,1);event(0,0,0);event(46,6,0);before=command_n;
 assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before+1);
 assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before+2&&commands[command_n-1]==23U);
 assert(leo_wifi_session_qualify(live,2000000U)==0&&state().link_up&&command_n==before+3&&commands[command_n-1]==262U);
 close_live();return 0;
'''+point)
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'session_fixture.c').write_text(session);(p/'phases.c').write_text(text);exe=p/'case'
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),'-I'+str(HERE),str(p/'phases.c'),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(exe)],check=True)
   r=subprocess.run([str(exe),'wpa'],capture_output=True,text=True,timeout=30);self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_peer_change_event_orders_preserve_only_matching_fresh_keys(self):
  import itertools
  for order in itertools.permutations((0,16,46)):
   with self.subTest(order=order):
    def change(s):
     s=s.replace('static uint8_t pmk[32];','static uint8_t pmk[32];\nstatic unsigned event_peer=9;')
     s=s.replace('e[48]=2;e[53]=9;wire_frame','e[48]=2;e[53]=(uint8_t)event_peer;wire_frame')
     point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
     events=''.join('event(%d,%d,%d);'%(t,6 if t==46 else 0,1 if t==16 else 0) for t in order)
     code=' event(16,0,1);event(0,0,0);event(46,6,0);assert(state().link_up);event_peer=8;wrong_bssid=1;'+events+'assert(state().link_up&&!state().fault);close_live();return 0;'
     return s.replace(point,code+point)
    self.run_case('peer-order',change)
 def test_invalid_setssid_does_not_mutate_established_candidate(self):
  def invalid(s):
   s=s.replace('static uint8_t pmk[32];','static uint8_t pmk[32];\nstatic unsigned invalid_peer;')
   s=s.replace('e[48]=2;e[53]=9;wire_frame','if(!invalid_peer){e[48]=2;e[53]=9;}wire_frame')
   point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
   code=' event(16,0,1);event(0,0,0);event(46,6,0);assert(state().link_up);invalid_peer=1;event(0,0,0);assert(state().link_up);close_live();return 0;'
   return s.replace(point,code+point)
  self.run_case('invalid-peer',invalid)
 def test_established_explicit_keyed_link_is_revoked_on_peer_change(self):
  def change(s):
   s=s.replace('static uint8_t pmk[32];','static uint8_t pmk[32];\nstatic unsigned event_peer=9;')
   s=s.replace('e[48]=2;e[53]=9;wire_frame','e[48]=2;e[53]=(uint8_t)event_peer;wire_frame')
   point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
   code=' event(16,0,1);event(0,0,0);event(46,6,0);assert(state().link_up);event_peer=8;wrong_bssid=1;event(0,0,0);event(16,0,1);assert(!state().link_up&&!state().fault);event(46,6,0);assert(state().link_up);close_live();return 0;'
   return s.replace(point,code+point)
  self.run_case('established-peer-change',change)
 def test_zero_keyed_is_revoked_on_observed_peer_change(self):
  def peer_change(s):
   s=s.replace('static uint8_t pmk[32];','static uint8_t pmk[32];\nstatic unsigned event_peer=9;')
   s=s.replace('e[48]=2;e[53]=9;wire_frame','if(type!=46U){e[48]=2;e[53]=(uint8_t)event_peer;}wire_frame')
   # Suppress qualification until both identities have been received.
   s=s.replace('poll_ok(1);}', 'assert(leo_wifi_session_poll(live,8,1000000U)>=0);}')
   point=' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
   code=' event(16,0,1);event(0,0,0);event(46,6,0);event_peer=8;wrong_bssid=1;event(0,0,0);event(16,0,1);assert(leo_wifi_session_qualify(live,2000000U)==0);assert(leo_wifi_session_qualify(live,2000000U)==0);assert(!state().link_up&&!state().fault);event(46,6,0);assert(leo_wifi_session_qualify(live,2000000U)==0);assert(leo_wifi_session_qualify(live,2000000U)==0);assert(!state().link_up);assert(leo_wifi_session_qualify(live,2000000U)==0);assert(state().link_up);close_live();return 0;'
   return s.replace(point,code+point)
  self.run_case('peer-change',peer_change)
 def test_association_expiry_during_valid_query_does_not_publish_late_link(self):
  def delayed_expiry(s):
   s=s.replace('static uint8_t pmk[32];','''static uint8_t pmk[32];
static uint64_t reply_ready_ns;
static int delayed_read(uint32_t a,uint32_t*v){int h=extra_read(a,v);if(a==0x18002020U&&S.ns<reply_ready_ns)*v&=~0x40U;return h;}''')
   s=s.replace('if(cmd==25U){store32(out,3);','if(cmd==25U){reply_ready_ns=S.ns+1100000000ULL;store32(out,3);')
   s=s.replace('bf_live_reply=associate_reply;for(unsigned i=0;','bf_live_reply=associate_reply;rt_extra_read=delayed_read;for(unsigned i=0;',1)
   s=s.replace('if(security_mode==2){assert(!state().link_up);event(46,','if(security_mode==2){S.ns+=29500000000ULL;assert(!state().link_up);event(46,')
   return s.replace('else {assert(state().link_up&&state().link_generation==1);','else {assert(!state().link_up&&!state().association&&state().association_result==-2&&!state().fault);close_live();return 0;')
  self.run_case('deadline-after-query',delayed_expiry)

class JoinDrainTests(unittest.TestCase):
 def test_actual_join_drains_queued_events_to_quiet_before_arming(self):
  source=(SRC/'leo_wifi_sdio.c').read_text();sig='static int session_drain_before_join(';start=source.index(sig);opening=source.index('{',start);depth=1;end=opening+1
  while depth:depth+=(source[end]=='{')-(source[end]=='}');end+=1
  body=source[start:end]
  self.assertLess(source.index('e=session_drain_before_join(s);'),source.index('association_clear(s);s->stats.association=1;'))
  code=r'''
#include <stdint.h>
#include <assert.h>
struct Stats{unsigned association;};struct leo_wifi_session{Stats stats;unsigned remaining,reads,armed;};
static void session_begin(leo_wifi_session*,uint32_t u){assert(u==2000000U);}
static int session_frame(leo_wifi_session*s,uint8_t*,uint32_t*,uint32_t*,unsigned*){assert(!s->armed);++s->reads;if(s->remaining){--s->remaining;return 1;}return 0;}
static int session_result(leo_wifi_session*,int e){return e;}
'''+body+r'''
int main(){leo_wifi_session s={};s.remaining=3;assert(session_drain_before_join(&s)==0&&s.remaining==0&&s.reads==4);s={};s.remaining=100;assert(session_drain_before_join(&s)==-18&&s.remaining==36&&s.reads==64);}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'case.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined',str(p/'case.cpp'),'-o',str(p/'case')],check=True)
   subprocess.run([str(p/'case')],check=True)
   mutant=code.replace('if(!e)return session_result(s,0);','if(e>=0)return session_result(s,0);');self.assertNotEqual(mutant,code);(p/'mutant.cpp').write_text(mutant)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined',str(p/'mutant.cpp'),'-o',str(p/'mutant')],check=True)
   r=subprocess.run([str(p/'mutant')],capture_output=True);self.assertNotEqual(r.returncode,0,'one-frame drain mutation survived')

if __name__=='__main__':unittest.main()
