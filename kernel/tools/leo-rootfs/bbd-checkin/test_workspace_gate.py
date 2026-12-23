"""Exercise the actual scoped workspace check-in against stale or wrong peers."""
from pathlib import Path
import subprocess,tempfile,unittest
from test_gate import HARNESS
HERE=Path(__file__).resolve().parent
class WorkspaceTests(unittest.TestCase):
 def test_audit_bound_original_peer_and_original_policy(self):
  self.assertTrue((HERE/'workspace_gate.c').exists(),'workspace gate not implemented')
  s=HARNESS[:HARNESS.index('int main(void)')]
  s=s.replace('#include "gate.c"',r'''
static uint32_t peer[8]={0xffffffff,501,501,501,501,20,0,12};
static int workspace_normal,audit_fail,audit_calls;
int original_workspace_helper(const void *connection,const void *key) {(void)key;return connection?workspace_normal:0;}
int original_connection_audit(const void *connection,uint32_t *out) {audit_calls++;if(audit_fail || connection!=(void*)1)return 0;memcpy(out,peer,sizeof(peer));return 1;}
#include "gate.c"
#include "workspace_gate.c"
''')
  s+=r'''
int main(void) {
 void *c=(void*)1;
 workspace_normal=1;REQUIRE(workspace_checkin_gate(c,0)==1);REQUIRE(audit_calls==0 && calls==0);
 workspace_normal=0;normal=1;peer[1]=0;REQUIRE(workspace_checkin_gate(c,0)==0);peer[1]=501;normal=0;audit_calls=0;
 workspace_normal=0;REQUIRE(workspace_checkin_gate(c,0)==1);REQUIRE(audit_calls==1 && hash_calls==2);
 audit_fail=1;REQUIRE(workspace_checkin_gate(c,0)==0);audit_fail=0;
 REQUIRE(workspace_checkin_gate(0,0)==0);
 peer[1]=0;REQUIRE(workspace_checkin_gate(c,0)==0);peer[1]=501;
 peer[3]=0;REQUIRE(workspace_checkin_gate(c,0)==0);peer[3]=501;
 peer[7]=13;REQUIRE(workspace_checkin_gate(c,0)==0);peer[7]=12;
 peer[5]=21;REQUIRE(workspace_checkin_gate(c,0)==0);peer[5]=20;
 mutate=1;REQUIRE(workspace_checkin_gate(c,0)==0);mutate=0;
 mutate_after=1;hash_calls=0;REQUIRE(workspace_checkin_gate(c,0)==0);mutate_after=0;
 blob_error=1;REQUIRE(workspace_checkin_gate(c,0)==0);blob_error=2;REQUIRE(workspace_checkin_gate(c,0)==0);
 return 0;
}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.c').write_text(s)
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Wno-unused-parameter','-I',str(HERE),str(p/'test.c'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
