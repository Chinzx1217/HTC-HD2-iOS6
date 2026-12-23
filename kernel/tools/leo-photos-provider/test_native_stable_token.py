"""Production token stability body across a deliberately different proc layout.

The native accessor is the authority; the local p_idversion field is a decoy
representing the observed IOKit/BSD CONFIG_EMBEDDED layout disagreement.
"""
from pathlib import Path
import subprocess,tempfile,unittest
from test_native_profile_helper import production_function,PROVIDER
PRELUDE=r'''#include <cassert>
#include <cstdint>
struct vnode {unsigned vid;};typedef vnode *vnode_t;
struct ucred {unsigned uid,ruid;};typedef ucred *kauth_cred_t;
struct proc {kauth_cred_t p_ucred;vnode_t p_textvp;long long p_textoff;unsigned p_csflags,p_lflag,p_pid,p_idversion,nativeVersion;bool locked;};typedef proc *proc_t;
struct audit_token_t {unsigned val[8];};
struct LeoPhotosCredentialRecord {vnode_t vnode;long long offset;struct {unsigned vnode_vid;} proof;bool valid;};
static unsigned accesses;
static void proc_lock(proc_t p){assert(!p->locked);p->locked=true;}
static void proc_unlock(proc_t p){assert(p->locked);p->locked=false;}
static unsigned proc_pidversion(proc_t p){assert(p->locked);++accesses;return p->nativeVersion;}
static unsigned kauth_cred_getuid(kauth_cred_t c){return c->uid;}
static unsigned kauth_cred_getruid(kauth_cred_t c){return c->ruid;}
static unsigned vnode_vid(vnode_t v){return v->vid;}
static bool valid_record(LeoPhotosCredentialRecord *r){return r->valid;}
#define CS_VALID 1U
#define CS_HARD 0x100U
#define P_LINTRANSIT 0x40U
#define P_LEXIT 8U
'''
MAIN=r'''
int main(){
 vnode v={19};ucred c={501,501},other={501,501};
 proc p={&c,&v,0,0x101,0,77,999,37,false};
 LeoPhotosCredentialRecord r={&v,0,{19},true};audit_token_t t={{0,501,501,501,501,77,0,37}};
 // Correct native identity succeeds even when local layout's decoy differs.
 assert(stable(&p,&c,&r,&t));assert(accesses==1&&!p.locked);
 // Reused PID/version must still reject, even if the decoy matches the token.
 p.p_idversion=37;p.nativeVersion=38;assert(!stable(&p,&c,&r,&t));p.nativeVersion=37;
 t.val[5]=78;assert(!stable(&p,&c,&r,&t));t.val[5]=77;
 t.val[1]=0;assert(!stable(&p,&c,&r,&t));t.val[1]=501;
 t.val[3]=0;assert(!stable(&p,&c,&r,&t));t.val[3]=501;
 assert(!stable(&p,&other,&r,&t));
 p.p_csflags=1;assert(!stable(&p,&c,&r,&t));p.p_csflags=0x101;
 for(unsigned flags:{P_LINTRANSIT,P_LEXIT}){p.p_lflag=flags;assert(!stable(&p,&c,&r,&t));}p.p_lflag=0;
 r.valid=false;assert(!stable(&p,&c,&r,&t));r.valid=true;
 v.vid++;assert(!stable(&p,&c,&r,&t));v.vid--;
 assert(stable(&p,&c,&r,nullptr));assert(!p.locked);return 0;
}
'''
class NativeStableTokenTests(unittest.TestCase):
 def test_native_version_accessor_preserves_real_identity_and_rejects_reuse(self):
  with tempfile.TemporaryDirectory(prefix='leo-stable-token-') as temporary:
   root=Path(temporary);source=root/'test.cpp';source.write_text('#include <initializer_list>\n'+PRELUDE+production_function(PROVIDER.read_text(),'static bool stable')+MAIN);binary=root/'test'
   build=subprocess.run(['clang++','-std=c++11','-fsanitize=address,undefined',str(source),'-o',str(binary)],capture_output=True,text=True);self.assertEqual(build.returncode,0,build.stdout+build.stderr)
   run=subprocess.run([str(binary)],capture_output=True,text=True);self.assertEqual(run.returncode,0,run.stdout+run.stderr)
