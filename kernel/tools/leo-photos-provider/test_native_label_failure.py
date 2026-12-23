"""Actual provider label/copy-record/profile bodies with host kernel boundaries.

Exercises rejected protected metadata and reference handling, not native MAC
registration, real OSObjects or a running Sandbox policy.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import test_native_profile_helper as profile

PRELUDE = profile.PRELUDE.split('struct LeoPhotosCredentialRecord')[0] + r'''
#include <cstdint>
struct vnode {bool protectedPath,approvedCD;bool dependencyOnly;};typedef vnode *vnode_t;
struct proc {};typedef proc *proc_t;
struct proof {int unused;};
static unsigned retains,releases;
struct LeoPhotosCredentialRecord {
 OSDictionary *dictionary;unsigned refs;unsigned valid;vnode_t vnode;long offset;proof proofValue;
 void retain(){assert(refs);++refs;++retains;}
 void release(){assert(refs);--refs;++releases;}
};
struct label {intptr_t value;};
struct credential {label *cr_label;bool verified;};typedef credential *kauth_cred_t;
static bool gRegistered=true;static int gSlot=0;
static const intptr_t kRejectedProtectedMetadata=1;
static intptr_t mac_label_get(label *l,int slot){assert(slot==0);return l->value;}
static void mac_label_set(label *l,int slot,intptr_t value){assert(slot==0);l->value=value;}
static unsigned kauth_cred_getuid(kauth_cred_t){return 501;}
static unsigned kauth_cred_getruid(kauth_cred_t){return 501;}
static void OSMemoryBarrier(){}
static int leo_photos_integrity_ready(){return 1;}
static int leo_photos_integrity_credential_attest(kauth_cred_t c,vnode_t,long,const proof *){return c->verified?0:1;}
static int leo_photos_runtime_candidate(vnode_t v){return v&&(v->protectedPath||v->dependencyOnly);}
static int leo_photos_runtime_metadata_candidate(vnode_t v){return v&&v->protectedPath;}
struct cs_blob {unsigned char csb_sha1[20];};
static cs_blob hostBlob;
static cs_blob *ubc_cs_blob_get(vnode_t v,int,int){return v&&v->approvedCD?&hostBlob:0;}
static void *leo_photos_find_approved_image(const unsigned char *){return &hostBlob;}
static LeoPhotosCredentialRecord *nextRecord;
static LeoPhotosCredentialRecord *record_at_exec(kauth_cred_t,vnode_t v){return v&&v->protectedPath?nextRecord:0;}
static void *IOMalloc(size_t n){return std::malloc(n);}
static void IOFree(void *p,size_t){std::free(p);}
'''
MAIN = r'''
#define CHECK(x) do{if(!(x)){std::cerr<<"failed line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(0)
int main(int argc,char **argv){
 CHECK(argc==2);std::string mode=argv[1];
 vnode approved={true,true,false},missingBlob={true,false,false},copiedCD={false,true,false},ordinaryImage={false,false,false},dependency={false,false,true};
 label ordinaryLabel={0},failedLabel={0},forkLabel={0};
 credential ordinary={&ordinaryLabel,true},failed={&failedLabel,true},forked={&forkLabel,true};
 char **table=reinterpret_cast<char **>(1);int platform=77,disjoint=0;
 if(mode=="failure"){
  CHECK(leo_photos_copy_seatbelt_profiles(&ordinary,&table,&platform)==0&&!table&&!platform);
  for(vnode_t vp:{&approved,&missingBlob,&copiedCD}){
   exec_label(&ordinary,&failed,vp,0,0,0,&disjoint);
   CHECK(disjoint&&failedLabel.value);
   CHECK(!copy_record(&failed));
   CHECK(leo_photos_copy_seatbelt_profiles(&failed,&table,&platform)==-1&&!table&&!platform);
   associate_label(&failed,&forked);CHECK(forkLabel.value==failedLabel.value);
   destroy_label(&failedLabel);CHECK(!failedLabel.value&&forkLabel.value);
   CHECK(exec_transition(&forked,&ordinaryImage,0,0,0,0)==1);
   exec_label(&forked,&failed,&ordinaryImage,0,0,0,&disjoint);
   CHECK(!failedLabel.value);
   CHECK(leo_photos_copy_seatbelt_profiles(&failed,&table,&platform)==0&&!table&&!platform);
   empty_label(&forked);CHECK(!forkLabel.value);
  }
  CHECK(!retains&&!releases);
 }else if(mode=="dependency"){
  CHECK(leo_photos_runtime_candidate(&dependency)&&!leo_photos_runtime_metadata_candidate(&dependency));
  exec_label(&ordinary,&failed,&dependency,0,0,0,&disjoint);
  CHECK(disjoint&&!failedLabel.value&&!copy_record(&failed));
  CHECK(leo_photos_copy_seatbelt_profiles(&failed,&table,&platform)==0&&!table&&!platform);
  associate_label(&failed,&forked);CHECK(!forkLabel.value);destroy_label(&failedLabel);destroy_label(&forkLabel);
  CHECK(!retains&&!releases);
 }else if(mode=="success"){
  OSDictionary dict;OSString name("MobileSlideShow");OSArray profiles;profiles.items.push_back(&name);
  dict.objects["seatbelt-profiles"]=&profiles;
  LeoPhotosCredentialRecord record={&dict,1,1,&approved,0,{0}};nextRecord=&record;
  exec_label(&ordinary,&failed,&approved,0,0,0,&disjoint);CHECK(failedLabel.value==reinterpret_cast<intptr_t>(&record));
  associate_label(&failed,&forked);CHECK(record.refs==2);
  destroy_label(&failedLabel);CHECK(record.refs==1);
  CHECK(leo_photos_copy_seatbelt_profiles(&forked,&table,&platform)==1&&table&&!std::strcmp(table[0],"MobileSlideShow"));
  leo_photos_free_seatbelt_profiles(1,table);CHECK(record.refs==1);
  destroy_label(&forkLabel);CHECK(record.refs==0&&retains==2&&releases==3);
 }else if(mode=="replace"){
  OSDictionary dict;LeoPhotosCredentialRecord old={&dict,1,1,&approved,0,{0}};
  failedLabel.value=reinterpret_cast<intptr_t>(&old);
  exec_label(&ordinary,&failed,&approved,0,0,0,&disjoint);CHECK(old.refs==0&&failedLabel.value);
  CHECK(leo_photos_copy_seatbelt_profiles(&failed,&table,&platform)==-1&&!table);
  LeoPhotosCredentialRecord other={&dict,1,1,&approved,0,{0}};forkLabel.value=reinterpret_cast<intptr_t>(&other);
  associate_label(&failed,&forked);CHECK(other.refs==0&&forkLabel.value==failedLabel.value);
  destroy_label(&failedLabel);destroy_label(&forkLabel);CHECK(!retains&&releases==2);
 }else return 91;
 std::cout<<"ok "<<mode<<"\n";return 0;
}
'''
class NativeLabelFailureTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  if not shutil.which('clang++'):raise unittest.SkipTest('clang++ required')
  cls.tmp=tempfile.TemporaryDirectory(prefix='leo-native-label-')
  text=profile.PROVIDER.read_text()
  # The real record field is named proof; use a distinct host type name.
  prelude=PRELUDE.replace('struct proof {','struct HostProof {').replace('proof proofValue;','HostProof proof;').replace('const proof *','const HostProof *')
  markers=['static bool valid_record','static LeoPhotosCredentialRecord *copy_record',
   'static void init_label','static void destroy_label','static void associate_label',
   'static void empty_label','static int exec_transition','static void exec_label',
   'extern "C" int leo_photos_copy_seatbelt_profiles',
   'extern "C" void leo_photos_free_seatbelt_profiles']
  functions='\n'.join(profile.production_function(text,m) for m in markers)
  source=Path(cls.tmp.name)/'label.cpp';source.write_text(prelude+functions+MAIN)
  cls.exe=Path(cls.tmp.name)/'label'
  result=subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Wno-unused-function',
   '-Wno-unused-variable','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(source),'-o',str(cls.exe)],capture_output=True,text=True)
  if result.returncode:raise AssertionError(result.stdout+result.stderr)
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def run_case(self,name):
  result=subprocess.run([str(self.exe),name],capture_output=True,text=True)
  self.assertEqual(result.returncode,0,result.stdout+result.stderr)
 def test_restricted_dependency_has_no_metadata_and_is_not_marked_as_failed_metadata(self):self.run_case('dependency')
 def test_failed_protected_construction_is_rejected_without_sentinel_dereference(self):self.run_case('failure')
 def test_actual_successful_label_association_keeps_owned_record_alive(self):self.run_case('success')
 def test_failed_exec_and_association_release_previous_records_once(self):self.run_case('replace')
