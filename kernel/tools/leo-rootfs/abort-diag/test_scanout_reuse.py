from pathlib import Path
import subprocess,tempfile,unittest
H=Path(__file__).resolve().parents[3]/'xnu/pexpert/arm/leo_scanout.h'
HARNESS=r'''
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "leo_scanout.h"
#define R(c) do{if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
int main(){uint8_t *s=(uint8_t*)malloc(480*1312),*old=(uint8_t*)malloc(480*1312);uint32_t seed=7;for(unsigned i=0;i<480*1312;i++){seed=seed*1664525+1013904223;s[i]=seed>>24;}memcpy(old,s,480*1312);uint32_t *out=(uint32_t*)malloc(800*1920+128);unsigned converted=0,copied=0;
 for(unsigned fmt=0;fmt<2;fmt++){memset(out,0xa5,800*1920+128);unsigned prev=~0U;converted=copied=0;uint32_t f=fmt?0x52474241:0x42475241;
  for(unsigned y=0;y<800;y++){unsigned sy=leo_scanout_source_y(y,480);uint32_t*d=out+16+y*480;if(sy==prev){leo_scanout_copy_bgra_row(d,d-480);copied++;}else{leo_scanout_expand_row(d,s+sy*1312,320,f);converted++;}prev=sy;}
  R(converted==480&&copied==320);for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x++)R(out[16+y*480+x]==leo_scanout_bgra32(s+(y*480/800)*1312+(x*320/480)*4,f));for(unsigned i=0;i<16;i++)R(out[i]==0xa5a5a5a5&&out[16+800*480+i]==0xa5a5a5a5);R(!memcmp(s,old,480*1312));
 }free(out);free(old);free(s);puts("Exact full-frame row reuse: 480 conversions/320 copies, BGRA/RGBA and canaries pass");return 0;}
'''
class ReuseTests(unittest.TestCase):
 def test_exact_frame_and_bounds_after_duplicate_row_reuse(self):
  self.assertIn('leo_scanout_copy_bgra_row',H.read_text(),'BGRA row reuse missing')
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'test.c').write_text(HARNESS);subprocess.run(['cc','-O0','-fsanitize=address,undefined','-I',str(H.parent),str(p/'test.c'),'-o',str(p/'test')],check=True);r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
