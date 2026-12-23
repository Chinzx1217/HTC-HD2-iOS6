"""Run actual MDP acknowledgment and completion with adversarial W1C timing."""
from pathlib import Path
import subprocess,tempfile,unittest
SOURCE=Path(__file__).resolve().parents[3]/'xnu/pexpert/arm/pe_qsd8250_leo.c'
class MdpAckTests(unittest.TestCase):
 def test_reasserted_done_not_a_permanent_fault_and_no_false_completion(self):
  text=SOURCE.read_text();helper=''
  if 'static int leo_mdp_ack_done(' in text:
   a=text.index('static int leo_mdp_ack_done(');b=text.index('static void leo_mdp_first_failure',a);helper=text[a:b]
  a=text.index('static int leo_graphics_try_complete(');b=text.index('/* Late DONE',a);completion=text[a:b]
  code=r'''
#include <stdint.h>
#include <stdio.h>
typedef int boolean_t;
#define FALSE 0
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"line%d %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned status=0xc000,writes,reassert,persistent,badConfig;
static unsigned leo_fatal_active,leo_graphics_faulted,leo_refresh_pending,leo_obs_completed,leo_graphics_late_pending;
static uint64_t leo_graphics_sequence;
static struct {uint32_t late_pending_count;} leo_mdp_fault_state;
static int ml_set_interrupts_enabled(int){return 1;}static void leo_sync(){}
static uint32_t leo_read(unsigned o){return o==0x24?status:0;}
static void leo_write(unsigned o,unsigned v){if(o!=0x28||v!=(1U<<14))__builtin_trap();writes++;status&=~v;if(persistent||reassert){status|=1U<<14;if(reassert)reassert--;}}
static int leo_dma_ok(){return !badConfig;}static void leo_mdp_inc(volatile uint32_t*v){++*v;}
''' + helper+completion+r'''
int main(){uint64_t sequence=777;reassert=1;REQUIRE(leo_graphics_try_complete(&sequence,0)==1);REQUIRE(!leo_graphics_faulted&&writes==2&&sequence==1&&leo_obs_completed==1&&status==0x8000);
 status=0x8000;sequence=777;writes=0;REQUIRE(leo_graphics_try_complete(&sequence,0)==0);REQUIRE(sequence==777&&writes==0&&leo_obs_completed==1);
 REQUIRE(leo_graphics_try_complete(&sequence,1)==0&&leo_graphics_late_pending==1&&sequence==777);
 status=0xc000;persistent=1;writes=0;REQUIRE(leo_graphics_try_complete(&sequence,0)==-6);REQUIRE(leo_graphics_faulted&&writes==8&&sequence==777&&leo_obs_completed==1&&status==0xc000);
 leo_graphics_faulted=0;persistent=0;badConfig=1;writes=0;REQUIRE(leo_graphics_try_complete(&sequence,0)==-8&&leo_graphics_faulted&&writes==0&&sequence==777);
 puts("MDP W1C reassertion, bounded stuck bit and real-completion guards pass");return 0;}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code);subprocess.run(['c++','-fsanitize=address,undefined',str(p/'test.cpp'),'-o',str(p/'test')],check=True);r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
