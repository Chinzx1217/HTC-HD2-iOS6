"""Exercise the actual dependency-CD allowlist without granting metadata identity."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class DependencyScopeTests(unittest.TestCase):
 def test_actual_original_plugin_allowlist_rejects_null_and_mutated_identities(self):
  source=(ROOT/'xnu/security/leo_photos_integrity.c').read_text()
  lo=source.index('int leo_photos_runtime_signed_cd_approved(')
  hi=source.index('void leo_photos_runtime_revoke(',lo)
  code=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "leo_photos_sb_dependencies.inc"
static int leo_equal(const unsigned char *a,const unsigned char *b,unsigned n){return memcmp(a,b,n)==0;}
static int leo_photos_find_approved_image(const unsigned char *){return 0;}
static const unsigned char leo_photos_dyld_cdhash[20]={0xf1};
static const unsigned char leo_photos_sandboxd_cdhash[20]={0xf2};
static const unsigned char leo_photos_axloader_cdhash[20]={0xf3};
'''+source[lo:hi]+r'''
int main(){
 /* Original signed FaceCoreLight data image used by Photo Edit. */
 const unsigned char facecore[20]={0xeb,0x81,0x49,0xb3,0xb0,0x56,0x38,0x9d,0x4f,0x7f,0x7b,0xe9,0xeb,0xde,0xe7,0xeb,0x33,0x6a,0x74,0xb6};
 assert(leo_photos_runtime_signed_cd_approved(facecore));
 const unsigned char facecore1[20]={0x01,0x9a,0x95,0x17,0xda,0x64,0xd4,0x50,0x04,0xeb,0x81,0x22,0x86,0x20,0xe2,0xad,0xc0,0xbb,0x77,0x80};
 assert(leo_photos_runtime_signed_cd_approved(facecore1));
 assert(!leo_photos_runtime_signed_cd_approved(0));
 unsigned char unknown[20]={0};assert(!leo_photos_runtime_signed_cd_approved(unknown));
 for(unsigned i=0;i<LEO_SB_DEPENDENCY_COUNT;i++){
  assert(leo_photos_runtime_signed_cd_approved(leo_sb_dependencies[i].cdhash));
  for(unsigned byte=0;byte<20;byte++){
   unsigned char changed[20];memcpy(changed,leo_sb_dependencies[i].cdhash,20);changed[byte]^=1;
   assert(!leo_photos_runtime_signed_cd_approved(changed));
  }
 }
 return 0;
}
'''
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
    '-I',str(ROOT/'xnu/security'),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
