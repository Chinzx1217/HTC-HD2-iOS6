from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
PROFILE=ROOT/'xnu/makedefs/MakeInc.leo-cpu'
SELECTED=['leo_scanout_fast.o','IOS6LeoPPP.cpo','IOS7LeoHFSFile.cpo','leo_cow.o','fat_locator.o']
class ProfileTests(unittest.TestCase):
 def flags(self,arch='ARM',board='QSD8250_LEO',config='RELEASE',enabled=None):
  self.assertTrue(PROFILE.exists(),'selective CPU profile is missing')
  objs=SELECTED+['pe_qsd8250_leo.o','IOS7LeoSDCC2.cpo','IOS7LeoHIDTouch.cpo','sched_prim.o']
  src='ARCH_CONFIG='+arch+'\nMACHINE_CONFIG='+board+'\nKERNEL_CONFIG='+config+'\nCFLAGS=-O0 -msoft-float -fno-strict-aliasing\nOBJS='+' '.join(objs)+'\n'
  if enabled is not None:src+='LEO_CPU_OPT='+enabled+'\n'
  src+='include '+str(PROFILE).replace(' ',r'\ ')+'\n.PHONY: print\nprint:\n'
  for obj in objs:src+='\t@echo '+obj+' $(filter-out $('+obj+'_CFLAGS_RM),$(CFLAGS)) $('+obj+'_CFLAGS_ADD)\n'
  with tempfile.TemporaryDirectory() as t:
   p=Path(t)/'Makefile';p.write_text(src);r=subprocess.run(['make','-s','-f',str(p),'print'],capture_output=True,text=True)
  self.assertEqual(r.returncode,0,r.stderr)
  return {line.split()[0]:line.split()[1:] for line in r.stdout.splitlines()}
 def test_exact_selected_units_and_no_vectorizers(self):
  for obj,flags in self.flags().items():
   self.assertIn('-msoft-float',flags)
   if obj in SELECTED:
    self.assertIn('-O2',flags);self.assertNotIn('-O0',flags);self.assertIn('-fno-vectorize',flags);self.assertIn('-fno-slp-vectorize',flags)
   else:self.assertIn('-O0',flags);self.assertNotIn('-O2',flags)
 def test_other_boards_architectures_debug_and_explicit_off_remain_o0(self):
  for kw in [{'board':'REALVIEW'},{'arch':'ARM64'},{'config':'DEBUG'},{'enabled':'0'}]:
   for flags in self.flags(**kw).values():self.assertIn('-O0',flags);self.assertNotIn('-O2',flags)
 def test_both_components_use_profile(self):
  for d in ['iokit','pexpert']:
   self.assertIn('MakeInc.leo-cpu',(ROOT/'xnu'/d/'conf/Makefile.template').read_text())
 def test_switching_profile_recompiles_selected_object(self):
  self.assertTrue(PROFILE.exists())
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'makedefs').mkdir();(p/'makedefs/MakeInc.leo-cpu').write_bytes(PROFILE.read_bytes())
   make='ARCH_CONFIG=ARM\nMACHINE_CONFIG=QSD8250_LEO\nKERNEL_CONFIG=RELEASE\nSRCROOT='+t+'\nOBJS=IOS6LeoPPP.cpo\nCFLAGS=-O0 -msoft-float\ninclude '+str(p/'makedefs/MakeInc.leo-cpu')+'\nIOS6LeoPPP.cpo:\n\t@echo $(filter-out $(IOS6LeoPPP.cpo_CFLAGS_RM),$(CFLAGS)) $(IOS6LeoPPP.cpo_CFLAGS_ADD) >> history\n\t@touch $@\n'
   (p/'Makefile').write_text(make)
   for enabled in ['1','0','1']:
    subprocess.run(['make','-s','IOS6LeoPPP.cpo','LEO_CPU_OPT='+enabled],cwd=p,check=True)
   lines=(p/'history').read_text().splitlines();self.assertEqual(len(lines),3,'profile switch reused stale object')
   self.assertIn('-O2',lines[0]);self.assertIn('-O0',lines[1]);self.assertNotIn('-O2',lines[1]);self.assertIn('-O2',lines[2])
class RowTests(unittest.TestCase):
 def test_production_rows_o0_o2_with_padding_canaries_and_immutable_source(self):
  c=ROOT/'xnu/pexpert/arm/leo_scanout_fast.c';self.assertTrue(c.exists(),'separately optimizable production row unit missing')
  harness=r'''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include "leo_scanout.h"
static uint32_t source[512],original[512],dest[256],copy[256];
int main(){for(unsigned i=0;i<512;i++)source[i]=i*0x9e3779b9U+0x12345678U;memcpy(original,source,sizeof(source));
for(unsigned w=320;w<=480;w+=160)for(unsigned f=0;f<2;f++){
 uint32_t fmt=f?0x42475241U:0x52474241U;memset(dest,0xa5,sizeof(dest));memset(copy,0x5a,sizeof(copy));uint16_t *d=(uint16_t*)dest+8,*e=(uint16_t*)copy+8;
 leo_scanout_fast_expand_row(d,(uint8_t*)source,w,fmt);
 for(unsigned x=0;x<480;x++)assert(d[x]==leo_scanout_rgb565((uint8_t*)source+(x*w/480)*4,fmt));
 for(unsigned x=0;x<8;x++)assert(((uint16_t*)dest)[x]==0xa5a5&&((uint16_t*)dest)[488+x]==0xa5a5);
 leo_scanout_fast_copy_row(e,d);assert(!memcmp(e,d,960));for(unsigned x=0;x<8;x++)assert(((uint16_t*)copy)[x]==0x5a5a&&((uint16_t*)copy)[488+x]==0x5a5a);
 assert(!memcmp(source,original,sizeof(source)));}
}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'h.c').write_text(harness)
   for opt in ['-O0','-O2']:
    subprocess.run(['cc',opt,'-fno-vectorize','-fno-slp-vectorize','-fsanitize=address,undefined','-I',str(c.parent),str(p/'h.c'),str(c),'-o',str(p/'h')],check=True)
    subprocess.run([str(p/'h')],check=True)
if __name__=='__main__':unittest.main()
