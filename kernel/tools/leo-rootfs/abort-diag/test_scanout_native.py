"""Differential checks of actual scanout helpers, including bounds and formats."""
from pathlib import Path
import subprocess,tempfile,unittest
HEADER=Path(__file__).resolve().parents[3]/"xnu/pexpert/arm/leo_scanout.h"
HARNESS=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_scanout.h"
#define REQUIRE(c) do {if(!(c)){fprintf(stderr,"line %d: %s\n",__LINE__,#c);return 1;}}while(0)
static uint32_t expected(const uint8_t *p,uint32_t f){unsigned r=f==0x42475241?p[2]:p[0],g=p[1],b=f==0x42475241?p[0]:p[2];return ((uint32_t)p[3]<<24)|(r<<16)|(g<<8)|b;}
int main(void){
 REQUIRE(leo_scanout_geometry(1536000,1920,0x42475241));
 REQUIRE(!leo_scanout_geometry(614400,1280,0x42475241));
 REQUIRE(leo_scanout_geometry_for_source(614400,1280,0x42475241,320,480));
 REQUIRE(leo_scanout_geometry_for_source(1536000,1920,0x52474241,480,800));
 REQUIRE(leo_scanout_geometry_for_source(630000,1312,0x42475241,320,480));
 REQUIRE(!leo_scanout_geometry_for_source(614399,1280,0x42475241,320,480));
 REQUIRE(!leo_scanout_geometry_for_source(614400,1276,0x42475241,320,480));
 REQUIRE(!leo_scanout_geometry_for_source(0xffffffff,0xfffffffc,0x42475241,320,480));
 REQUIRE(!leo_scanout_geometry_for_source(614400,1280,0x42475241,321,480));
 REQUIRE(!leo_scanout_geometry_for_source(614400,1280,0,320,480));
 uint8_t source[1920+32], saved[sizeof(source)];
 struct {uint32_t before[16],pixels[480],after[16];} d;
 uint32_t seed=1;for(unsigned i=0;i<sizeof(source);i++){seed=seed*1664525U+1013904223U;source[i]=seed>>24;}memcpy(saved,source,sizeof(source));
 for(unsigned width=320;width<=480;width+=160)for(unsigned fmt=0;fmt<2;fmt++){
  uint32_t f=fmt?0x52474241:0x42475241;memset(&d,0xa5,sizeof(d));
  leo_scanout_expand_row(d.pixels,source,width,f);
  for(unsigned x=0;x<480;x++)REQUIRE(d.pixels[x]==expected(source+4*(x*width/480),f));
  for(unsigned i=0;i<16;i++)REQUIRE(d.before[i]==0xa5a5a5a5&&d.after[i]==0xa5a5a5a5);
  REQUIRE(!memcmp(source,saved,sizeof(source)));
 }
 for(unsigned y=0;y<800;y++)REQUIRE(leo_scanout_source_y(y,480)==y*480/800);
 REQUIRE(leo_scanout_source_y(799,480)==479);
 REQUIRE(leo_scanout_source_y(799,800)==799);
 puts("native geometry, full-channel BGRA8888, input immutability and canaries pass");return 0;
}
"""
class NativeScanoutTests(unittest.TestCase):
 def test_actual_converter_geometry_and_memory_bounds(self):
  text=HEADER.read_text()
  self.assertIn("leo_scanout_geometry_for_source",text,"explicit logical source geometry missing")
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.c").write_text(HARNESS)
   subprocess.run(["cc","-std=c99","-O0","-Wall","-Wextra","-I",str(HEADER.parent),str(p/"test.c"),"-o",str(p/"test")],check=True)
   r=subprocess.run([str(p/"test")],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
 def test_real_scanout_observer_does_not_count_black_alpha_as_rgb(self):
  text=(HEADER.parent/'pe_qsd8250_leo.c').read_text();a=text.index('void ios7leo_scanout_observe(');b=text.index('void ios7leo_checkpoint(',a);body=text[a:b]
  harness=r"""
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include "IOS7LeoDisplayObservation.h"
typedef int boolean_t;
#define FALSE 0
static uint32_t frame[480*800];static volatile uint32_t *leo_pixels=frame;static const volatile uint32_t *leo_scanout_pixels;
static unsigned leo_mdp=1,leo_obs_attempts,leo_obs_rows,leo_obs_last_rows,leo_obs_completed,leo_obs_failures,leo_obs_failure_phase,leo_graphics_owner,leo_fatal_active,leo_obs_refresh_requests,leo_obs_owner_blocks,leo_obs_pending_skips,leo_obs_normal_kicks,leo_obs_normal_at_claim,leo_obs_normal_after_owner,leo_obs_graphics_kicks;static uint64_t leo_graphics_sequence;
struct {struct {unsigned v_width,v_height,v_rowBytes,v_depth;}video;}PE_state={{480,800,1920,32}};
static boolean_t ml_set_interrupts_enabled(int){return 1;}static uint32_t leo_read(unsigned){return 0;}
"""+body+r"""
int main(){for(unsigned i=0;i<480*800;i++)frame[i]=0xff000000;LeoDisplayObservation o;memset(&o,0,sizeof(o));o.version=1;ios7leo_scanout_observe(&o);assert(o.scanout_samples==1024&&o.scanout_nonzero_rgb==0);frame[0]=0xff000001;ios7leo_scanout_observe(&o);assert(o.scanout_nonzero_rgb==1);}
"""
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'observer.cpp').write_text(harness);subprocess.run(['c++','-fsanitize=address,undefined','-I',str(HEADER.parent),str(p/'observer.cpp'),'-o',str(p/'observer')],check=True);r=subprocess.run([str(p/'observer')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
 def test_primary_observer_samples_native_canvas(self):
  source=HEADER.parents[2]/"iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoDisplay.cpp"
  text=source.read_text();start=text.index('extern "C" void ios7leo_primary_observe');end=text.index('static uint32_t offscreenPixelBytes',start)
  body=text[start:end]
  harness=r"""
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "IOS7LeoDisplayObservation.h"
struct Map {uint8_t *p;uint32_t size;uintptr_t getAddress(){return (uintptr_t)p;}uint32_t getLength(){return size;}};
struct Control {uint32_t v[1024];void *getBytesNoCopy(){return v;}};
static unsigned leoWidth=320,leoHeight=480,leoRow=1280,primaryBytes=614400,activeScanoutSurfaceID=2;
static Map map;static Control control;
static void *primaryLock=(void *)1,*primaryPixels=(void *)1;
static Map *primaryKernelPixels=&map;static Control *primaryControl=&control;
static int IOLockTryLock(void *){return 1;}static void IOLockUnlock(void *){}
"""+body+r"""
int main(){map.p=(uint8_t *)malloc(primaryBytes);map.size=primaryBytes;memset(map.p,0xff,primaryBytes);control.v[2]=7;LeoDisplayObservation o;memset(&o,0,sizeof(o));o.version=1;ios7leo_primary_observe(&o);if(!(o.known&LEO_OBS_PRIMARY_SAMPLES)||o.primary_bytes!=614400||o.primary_samples!=1024||o.primary_nonzero_rgb!=1024||o.primary_nonzero_alpha!=1024||o.primary_seed_after!=7||o.active_surface!=2)return 1;primaryBytes--;memset(&o,0,sizeof(o));o.version=1;ios7leo_primary_observe(&o);if(o.known&LEO_OBS_PRIMARY_SAMPLES)return 2;free(map.p);return 0;}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"observer.cpp").write_text(harness)
   subprocess.run(["c++","-fsanitize=address","-I",str(HEADER.parent),str(p/"observer.cpp"),"-o",str(p/"observer")],check=True)
   r=subprocess.run([str(p/"observer")],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stderr or "native primary metadata unavailable")
if __name__=="__main__":unittest.main()
