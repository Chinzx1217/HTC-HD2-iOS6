from pathlib import Path
import subprocess,tempfile,unittest
from test_ppp_buffers import HARNESS,ROOT,SRC
HEADER=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_mdp_ppp.h"
#define R(c) do{if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
struct M {uint32_t regs[0x50800/4];unsigned kicks,reads;uint64_t ns;int alive,preempt;};
static uint32_t rd(void*c,uint32_t o){M*m=(M*)c;return m->regs[o/4];}
static void wr(void*c,uint32_t o,uint32_t v){M*m=(M*)c;if(o==0x28)m->regs[0x24/4]&=~v;else m->regs[o/4]=v;if(o==0x30)m->kicks++;}
static void fence(void*){}
static int alive(void*c){return ((M*)c)->alive;}
static uint64_t now(void*c){M*m=(M*)c;if(!m->ns){m->ns=1;return 1;}if(m->preempt)m->regs[0x24/4]|=1;m->ns+=100000001;return m->ns;}
int main(){M m={};m.alive=1;m.preempt=1;LeoPPPIO io={&m,rd,wr,fence,now,alive};LeoPPPState state={};LeoPPPJob j={};
 R(leo_ppp_job(&j,0x21000000,614400,0x22000000,1536000,320,480,480,800,0x42475241));
 // Hardware completes after the no-DONE read, while the worker is descheduled.
 R(leo_ppp_run(&state,&io,&j));R(state.completed==1&&!state.pending&&!state.quarantined&&m.kicks==1);
 return 0;}
"""
class PPPRecoveryTests(unittest.TestCase):
 def compile_run(self,code,includes):
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-fsanitize=address,undefined','-I',str(includes),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   result=subprocess.run([str(p/'test')],text=True,capture_output=True)
   self.assertEqual(result.returncode,0,result.stderr+result.stdout)
 def test_completion_during_descheduling_is_resampled_at_deadline(self):
  self.compile_run(HEADER,ROOT/'xnu/pexpert/arm')
 def test_late_retirement_rejects_missing_done_fatal_and_stuck_ack(self):
  prefix=HEADER.split('int main(){')[0]
  prefix=prefix.replace('int alive,preempt;','int alive,preempt,stuck;')
  prefix=prefix.replace('return m->regs[o/4];','return m->regs[o/4]|((o==0x24&&m->stuck)?1U:0U);')
  main=r"""
int main(){
 M m={};m.alive=1;LeoPPPIO io={&m,rd,wr,fence,now,alive};LeoPPPState state={};LeoPPPJob j={};
 R(leo_ppp_job(&j,0x21000000,614400,0x22000000,1536000,320,480,480,800,0x42475241));
 R(!leo_ppp_run(&state,&io,&j)&&state.pending&&state.quarantined&&state.timeout_pending);
 R(!leo_ppp_retire_late(&state,&io)&&m.kicks==1&&state.completed==0&&state.late_retired==0);
 m.regs[0x24/4]|=1;m.alive=0;
 R(!leo_ppp_retire_late(&state,&io)&&state.pending&&state.quarantined&&m.kicks==1);
 m.alive=1;m.stuck=1;
 R(!leo_ppp_retire_late(&state,&io)&&state.quarantined&&!state.timeout_pending);
 m.stuck=0;m.regs[0x24/4]|=1;
 R(!leo_ppp_retire_late(&state,&io)&&state.quarantined&&m.kicks==1);
 return 0;}
"""
  self.compile_run(prefix+main,ROOT/'xnu/pexpert/arm')
 def test_real_wrapper_retires_late_done_before_reusing_staging(self):
  source='\n'.join(line for line in SRC.read_text().splitlines() if not line.startswith('#include'))
  harness=HARNESS.replace('if(failure==4)return;','if(failure==4||failure==11)return;')
  main=r"""
int main(){
 LeoPPPIO io={0,rd,wr,fence,now,alive};static uint8_t pixels[480*1280];
 for(unsigned i=0;i<sizeof(pixels);i++)pixels[i]=i*17;
 const uint8_t*out=0;R(ios6leo_ppp_blit(pixels,sizeof(pixels),1280,0x42475241,320,480,&io,&out));
 R(validated&&kicks==3&&out);const uint8_t*old=out;uint32_t oldPixel=*(const uint32_t*)old;
 for(unsigned repeat=0;repeat<3;repeat++){
  failure=11;out=0;pixels[0]^=23;
  R(!ios6leo_ppp_blit(pixels,sizeof(pixels),1280,0x42475241,320,480,&io,&out));R(!out&&state.pending&&state.quarantined);
  LeoPPPState snapshot={};ios6leo_ppp_snapshot(&snapshot);R(snapshot.pending&&snapshot.quarantined&&snapshot.timeout_pending&&interrupts==1);
  unsigned beforeKicks=kicks,beforeCleans=cleans;static uint8_t saved[614400];memcpy(saved,stageVA,sizeof(saved));
  pixels[1]^=43;
  R(!ios6leo_ppp_blit(pixels,sizeof(pixels),1280,0x42475241,320,480,&io,&out));
  R(kicks==beforeKicks&&cleans==beforeCleans&&!memcmp(saved,stageVA,sizeof(saved)));
  // Only a real observed DONE permits retirement and a fresh independent job.
  failure=0;regs[0x24/4]|=1;
  R(ios6leo_ppp_blit(pixels,sizeof(pixels),1280,0x42475241,320,480,&io,&out));
  R(out&&!state.pending&&!state.quarantined&&kicks==beforeKicks+1&&allocations==3);
  ios6leo_ppp_snapshot(&snapshot);R(snapshot.late_retired==repeat+1&&snapshot.timeouts==repeat+1&&!snapshot.timeout_pending&&interrupts==1);
 }
 return 0;}
"""
  self.compile_run(harness+source+main,ROOT/'xnu/pexpert/arm')
if __name__=='__main__':unittest.main()
