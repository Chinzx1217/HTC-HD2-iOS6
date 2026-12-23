from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
class BindingTests(unittest.TestCase):
 def test_actual_binding_failure_fatal_and_original_restore(self):
  s=(ROOT/'xnu/pexpert/arm/pe_qsd8250_leo.c').read_text();self.assertIn('static int leo_bind_scanout(',s)
  a=s.index('static int leo_bind_scanout(');b=s.index('static int leo_dma_ok(',a);code=s[a:b]
  a=s.index('static void leo_refresh(void)');b=s.index('static void leo_render(',a);refresh=s[a:b]
  harness=r'''
#include <stdint.h>
#include <assert.h>
static uint32_t original[480*800],output[480*800];
static volatile uint32_t *leo_pixels=original;static const volatile uint32_t *leo_scanout_pixels;
static uint32_t leo_fb_physical=0x2e700000,leo_scanout_physical,leo_fatal_active,leo_graphics_faulted,reg,writes,bad;
static uint32_t ios6leo_ppp_scanout_address(const uint8_t*p){return p==(const uint8_t*)output?0x22000000:0;}
static unsigned kicks,leo_mdp=1,leo_obs_refresh_requests,leo_obs_pending_skips,leo_obs_normal_kicks,leo_graphics_owner,leo_obs_normal_after_owner,leo_refresh_pending,ack=1;
static int leo_ack_refresh(){return ack;}
static void leo_write(uint32_t a,uint32_t v){if(a==0x44){assert(v==0);++kicks;return;}if(a==0x28){assert(v==(1U<<14));return;}assert(a==0x90008);reg=v;writes++;}static void leo_sync(){}
static uint32_t leo_read(uint32_t a){if(a==0x24)return 0;assert(a==0x90008);return bad?0:reg;}
'''
  main=r'''
int main(){assert(leo_active_framebuffer()==leo_fb_physical);assert(leo_bind_scanout((uint8_t*)output,1));assert(reg==0x22000000&&leo_scanout_pixels==output&&leo_active_framebuffer()==reg);
 unsigned n=writes;assert(!leo_bind_scanout((uint8_t*)original,1)&&writes==n);leo_fatal_active=1;assert(!leo_bind_scanout((uint8_t*)output,1)&&writes==n);leo_refresh();assert(kicks==1&&reg==leo_fb_physical&&leo_scanout_physical==0&&leo_scanout_pixels==original);leo_fatal_active=0;
 assert(leo_bind_scanout(0,0)&&reg==leo_fb_physical&&leo_scanout_pixels==original);bad=1;assert(!leo_bind_scanout((uint8_t*)output,1)&&leo_graphics_faulted&&leo_active_framebuffer()==leo_fb_physical);bad=0;ack=0;n=kicks;leo_refresh();assert(kicks==n&&leo_obs_pending_skips==1);ack=1;leo_refresh();assert(kicks==n+1&&leo_refresh_pending==1);}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'h.cpp').write_text(harness+code+refresh+main);subprocess.run(['c++','-fsanitize=address,undefined',str(p/'h.cpp'),'-o',str(p/'h')],check=True);subprocess.run([str(p/'h')],check=True)
if __name__=='__main__':unittest.main()
