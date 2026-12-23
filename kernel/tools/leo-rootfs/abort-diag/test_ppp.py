from pathlib import Path
import subprocess,tempfile,unittest
H=Path(__file__).resolve().parents[3]/'xnu/pexpert/arm/leo_mdp_ppp.h'
HARNESS=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_mdp_ppp.h"
#define R(c) do{if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
struct M{uint32_t r[0x50800/4];uint64_t t,step;unsigned pauses;unsigned kicks,ack,writes;int done,stuck,alive;};
static uint32_t rd(void*c,uint32_t o){M*m=(M*)c;if(o==0x24)return m->r[o/4]|(m->stuck?1:0);return m->r[o/4];}
static void wr(void*c,uint32_t o,uint32_t v){M*m=(M*)c;m->writes++;if(o==0x28){m->r[0x24/4]&=~v;m->ack++;}else{m->r[o/4]=v;if(o==0x30){m->kicks++;if(m->done)m->r[0x24/4]|=1;}}}
static uint64_t now(void*c){M*m=(M*)c;return m->t+=m->step?m->step:1000000;}
static int alive(void*c){return ((M*)c)->alive;}
static void pause(void*c){M*m=(M*)c;m->pauses++;m->t+=1000000;}
static void fence(void*){}
int main(){
 M m={};m.alive=m.done=1;LeoPPPIO io={&m,rd,wr,fence,now,alive};LeoPPPState state={};LeoPPPJob j={};
 R(leo_ppp_job(&j,0x21000000,614400,0x22000000,1536000,320,480,480,800,0x42475241));
 R(j.src_cfg==0x267ff&&j.src_pack==0x03020001&&j.dst_cfg==0x327ff&&j.dst_pack==0x03020001&&j.dst_stride==0x07800780&&j.op==3&&j.scale_cfg==0x3c&&j.phase_x==0x154fa1f0&&j.phase_y==0x132f1950);
 LeoPPPJob saved=j;R(!leo_ppp_job(&j,0x21000000,614400,0x22000000,1535999,320,480,480,800,0x42475241));R(!leo_ppp_job(&j,0xfffff000,614400,0x22000000,1536000,320,480,480,800,0x42475241));R(!memcmp(&j,&saved,sizeof(j)));
 R(!leo_ppp_job(&j,0x21000000,614399,0x22000000,1536000,320,480,480,800,0x42475241));R(!leo_ppp_job(&j,0x21000000,614400,0x21010000,1536000,320,480,480,800,0x42475241));R(!leo_ppp_job(&j,0x21000001,614400,0x22000000,1536000,320,480,480,800,0x42475241));R(!leo_ppp_job(&j,0x21000000,614400,0x22000000,1536000,321,480,480,800,0x42475241));
 m.r[0x24/4]=(1<<14)|1;R(leo_ppp_run(&state,&io,&j));R(m.kicks==1&&state.completed==1&&m.r[0x24/4]==(1<<14)&&m.r[0x30/4]==0x1000&&m.r[0x10060/4]==1&&m.r[0x10230/4]==0x3c);R(m.r[0x50700/4]==0x01ff0000);R(m.r[0x507fc/4]!=0);
 R(leo_ppp_job(&j,0x21000000,614400,0x22000000,1536000,16,16,16,16,0x52474241)&&j.src_pack==0x03010002&&j.op==0&&j.phase_x==0);
 m.done=0;m.r[0x24/4]|=1;R(!leo_ppp_run(&state,&io,&j));R(state.quarantined&&state.pending&&state.completed==1&&m.kicks==2);unsigned writes=m.writes;m.r[0x24/4]|=1;R(!leo_ppp_run(&state,&io,&j)&&m.writes==writes&&m.kicks==2);
 M stale={};stale.alive=stale.done=stale.stuck=1;LeoPPPIO b={&stale,rd,wr,fence,now,alive};LeoPPPState bad={};R(!leo_ppp_run(&bad,&b,&j));R(stale.kicks==0&&bad.quarantined&&stale.ack==8);
 M gone={};gone.done=1;LeoPPPIO c={&gone,rd,wr,fence,now,alive};LeoPPPState dead={};R(!leo_ppp_run(&dead,&c,&j)&&gone.writes==0);
 M sleepy={};sleepy.alive=1;sleepy.step=1000;LeoPPPIO sleepyio={&sleepy,rd,wr,fence,now,alive,pause};LeoPPPState sleepyState={};R(!leo_ppp_run(&sleepyState,&sleepyio,&j)&&sleepy.pauses>0&&sleepyState.pending&&sleepyState.quarantined);
 puts("PPP pinned geometry/pack/phases, independent DONE, stale/no DONE and quarantine pass");return 0;
}
'''
class PPPTests(unittest.TestCase):
 def test_real_recipe_and_bounded_completion(self):
  self.assertTrue(H.exists(),'PPP implementation missing')
  self.assertIn('(*pause)',H.read_text(),'bounded PPP wait must yield CPU')
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'test.cpp').write_text(HARNESS);subprocess.run(['c++','-fsanitize=address,undefined','-I',str(H.parent),str(p/'test.cpp'),'-o',str(p/'test')],check=True);r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
