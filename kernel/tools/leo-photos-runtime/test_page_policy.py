from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2];D=ROOT/'xnu/bsd/sys'
class PagePolicyTests(unittest.TestCase):
 def test_real_policy_denies_unknown_exec_and_never_trusts_unhashed_cache(self):
  self.assertTrue((D/'leo_photos_page_policy.h').exists(),'missing actual page decision policy')
  code=r'''
#include <assert.h>
#include "leo_photos_page_policy.h"
int main(){struct LeoPhotosPageFacts f={0};assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_ALLOW);
f.protected_map=1;f.execute=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
f.native_signed=f.native_validated=f.approved_cd=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_ALLOW);
f.native_tainted=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);f.native_tainted=0;
f.write_mapped=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);f.write_mapped=0;
f.internal=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);f.internal=0;
f.approved_cd=0;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
f.cache_rx_page=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
f.cache_hash_matched=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_LOCAL_CACHE_VALIDATED);
f.native_tainted=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);f.native_tainted=0;
f.write=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
f.protected_map=0;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
f.write=0;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_LOCAL_CACHE_VALIDATED);
f.execute=0;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_ALLOW);
f.write=1;assert(leo_photos_page_decide(&f)==LEO_PHOTOS_PAGE_DENY);
assert(leo_photos_page_decide(0)==LEO_PHOTOS_PAGE_DENY);return 0;}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'t.c').write_text(code);subprocess.run(['clang','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(D),str(p/'t.c'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
if __name__=='__main__':unittest.main()
