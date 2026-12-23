from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class IdentityTests(unittest.TestCase):
 def test_real_kernel_policy_original_and_audio_manifest_every_single_bit_rejected(self):
  code=r'''
#include <assert.h>
#include <string.h>
#include "leo_springboard_identity.h"
int main(void){
 unsigned char pins[2][20]={{0xa8,0xd1,0x16,0x73,0xe9,0x82,0x3b,0x38,0x18,0x11,0xfc,0xcb,0xc7,0x9e,0x0e,0x69,0x19,0xab,0xf2,0x32},{0x46,0x8c,0xde,0x2c,0xe7,0x6d,0x56,0x78,0x36,0xab,0xa6,0x16,0x18,0x81,0xef,0xd4,0x63,0xb7,0x79,0x90}};
 assert(!leo_springboard_requires_hard_validation(0));
 for(unsigned i=0;i<2;i++){assert(leo_springboard_requires_hard_validation(pins[i]));for(unsigned b=0;b<160;b++){unsigned char changed[20];memcpy(changed,pins[i],20);changed[b/8]^=1U<<(b%8);assert(!leo_springboard_requires_hard_validation(changed));}}
 unsigned char zero[20]={0};assert(!leo_springboard_requires_hard_validation(zero));return 0;
}'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'t.c').write_text(code);subprocess.run(['cc','-fsanitize=address,undefined','-iquote',str(ROOT/'xnu/bsd/sys'),str(p/'t.c'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
if __name__=='__main__':unittest.main()
