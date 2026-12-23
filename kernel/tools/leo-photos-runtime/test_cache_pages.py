from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class ActualLocalCacheHashTests(unittest.TestCase):
 def test_every_local_executable_page_and_single_byte_mutation(self):
  cache=ROOT.parents[1]/'analysis/ios6-run43-wifi-dhcp-20261019/cache-bootstrap-candidate-2/dyld_shared_cache_armv7'
  code=r'''
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <CommonCrypto/CommonDigest.h>
#include "leo_photos_cache_identity.h"
#include "leo_photos_cache_identity.inc"
int main(int argc,char**argv){assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);unsigned char page[4096],digest[20];
 for(uint64_t i=0;i<LEO_PHOTOS_CACHE_EXEC_PAGES;i++){
  assert(fread(page,1,sizeof(page),f)==sizeof(page));CC_SHA1(page,sizeof(page),digest);
  assert(leo_photos_local_cache_digest_matches(i*4096,sizeof(page),digest));
  assert(!leo_photos_local_cache_digest_matches(i*4096+1,sizeof(page),digest));
  page[i%4096]^=1;CC_SHA1(page,sizeof(page),digest);assert(!leo_photos_local_cache_digest_matches(i*4096,sizeof(page),digest));
 }
 assert(!leo_photos_local_cache_digest_matches(LEO_PHOTOS_CACHE_EXEC_BYTES,4096,digest));
 assert(!leo_photos_local_cache_digest_matches(0,4095,digest));assert(!leo_photos_local_cache_digest_matches(0,4096,0));
 assert(!leo_photos_local_cache_digest_matches(UINT64_MAX,4096,digest));fclose(f);return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'t.c').write_text(code);subprocess.run(['clang','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations','-fsanitize=address,undefined','-I',str(ROOT/'xnu/bsd/sys'),'-I',str(ROOT/'xnu/security'),str(p/'t.c'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t'),str(cache)],check=True)
if __name__=='__main__':unittest.main()
