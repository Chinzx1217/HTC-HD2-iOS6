from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
class ProfileTests(unittest.TestCase):
 def test_real_accumulator_bounds_paths_and_saturation(self):
  self.assertTrue((ROOT/'xnu/pexpert/arm/leo_frame_profile.h').exists(),'missing phase profile')
  code=r'''
#include "leo_frame_profile.h"
#include <assert.h>
int main(){LeoFrameProfile p={0};uint64_t t[7]={1,2,3,4,5,6,30};assert(leo_frame_profile_record(&p,3,t,2));assert(p.version==1&&p.known&&p.samples==1&&p.direct==1&&p.yields==2&&p.last_ns[3]==4);assert(leo_frame_profile_record(&p,1,t,0)&&p.cpu==1&&p.sum_ns[0]==2);t[0]=31;assert(!leo_frame_profile_record(&p,2,t,0)&&p.samples==2);t[0]=1;p.sum_ns[0]=UINT64_MAX;assert(leo_frame_profile_record(&p,2,t,0)&&p.sum_ns[0]==UINT64_MAX&&p.copied==1);assert(!leo_frame_profile_record(&p,4,t,0));}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'h.cpp').write_text(code);subprocess.run(['c++','-I',str(ROOT/'xnu/pexpert/arm'),'-fsanitize=address,undefined',str(p/'h.cpp'),'-o',str(p/'h')],check=True);subprocess.run([str(p/'h')],check=True)
if __name__=='__main__':unittest.main()
