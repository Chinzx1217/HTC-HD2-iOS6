from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/"xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
HARNESS=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "IOS7LeoTouchTransport.h"
#define REQUIRE(c) do {if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
struct Model {uint32_t words[64];unsigned n,reads;uint64_t time;int reading,error,stuck,active,failAt,full;};
static uint32_t rd(void*c,uint32_t region,uint32_t off){struct Model*m=(struct Model*)c;if(region!=0)return 0;if(off==8)return m->full?1:m->stuck?0x100:(m->error?4:0)|(m->active?0x300:0)|(m->reading?0x1802:0);if(off==12){m->reads++;if(m->n&&m->words[m->n-1]==0x200)m->active=0;return 0xa5;}return 0;}
static void wr(void*c,uint32_t region,uint32_t off,uint32_t value){struct Model*m=(struct Model*)c;if(region||off){m->error=1;return;}m->words[m->n++]=value;if(value&0x100){m->reading=value&1;m->active=1;m->error=0;}if(value&0x200){m->active=0;}if(m->failAt&&(int)m->n==m->failAt){m->active=1;m->error=1;}}
static uint64_t now(void*c){struct Model*m=(struct Model*)c;return m->time+=100000;}
static unsigned delays,delayUs;static int delay(void*,uint32_t us){if(us>=1000){delays++;delayUs+=us;}return 1;}
int main(){struct Model m={};LeoTouchState s={};s.ready=1;s.io.cookie=&m;s.io.read=rd;s.io.write=wr;s.io.now_ns=now;s.io.delay_us=delay;s.io.poll_bound=4096;uint8_t enable=0;
 REQUIRE(leo_touch_aux_write(&s,0x66,0x26,&enable,1)==0);REQUIRE(m.n==3&&m.words[0]==0x1cc&&m.words[1]==0x26&&m.words[2]==0x200);
 m.n=0;uint8_t autoOff[2]={1,0};REQUIRE(leo_touch_aux_write(&s,0x66,0x23,autoOff,2)==0);REQUIRE(m.n==4&&m.words[3]==0x200);
 m.n=0;enable=0x90;REQUIRE(leo_touch_aux_write(&s,0x66,0x22,&enable,1)==0);REQUIRE(m.words[2]==0x290);
 m.n=0;REQUIRE(leo_touch_aux_write(&s,0x26,0x01,&enable,1)==LEO_TOUCH_ARGUMENT&&m.n==0);REQUIRE(leo_touch_aux_write(&s,0x66,0x22,autoOff,2)==LEO_TOUCH_ARGUMENT&&m.n==0);
 uint8_t out[10];memset(out,0x71,10);m.reading=0;REQUIRE(leo_touch_aux_read(&s,0x26,8,out,10)==0);REQUIRE(m.n==4&&m.words[0]==0x14c&&m.words[1]==0x208&&m.words[2]==0x14d&&m.words[3]==0x200&&m.reads==10);for(unsigned i=0;i<10;i++)REQUIRE(out[i]==0xa5);
 m.n=0;m.reads=0;m.reading=0;REQUIRE(leo_touch_aux_read(&s,0x26,1,out,1)==0);REQUIRE(m.n==4&&m.words[1]==0x201&&m.reads==1);
 m.n=0;REQUIRE(leo_touch_aux_read(&s,0x26,0x10,out,2)==LEO_TOUCH_ARGUMENT&&m.n==0);
 m.error=1;memset(out,0x71,10);REQUIRE(leo_touch_aux_read(&s,0x26,8,out,10)==LEO_TOUCH_BUS_ERROR);for(unsigned i=0;i<10;i++)REQUIRE(out[i]==0x71);
 m.error=0;m.stuck=1;m.n=0;REQUIRE(leo_touch_aux_read(&s,0x26,1,out,1)==LEO_TOUCH_TIMEOUT&&m.n==0);
m=Model{};m.failAt=2;s.io.cookie=&m;s.ready=1;enable=0;delays=delayUs=0;REQUIRE(leo_touch_aux_write(&s,0x66,0x26,&enable,1)==0);REQUIRE(m.n==6&&m.words[2]==0x3cc&&m.words[3]==0x1cc&&m.words[4]==0x26&&m.words[5]==0x200&&!m.active&&s.ready);REQUIRE(delays==2&&delayUs==1000+5000);m=Model{};m.failAt=-1;s.io.cookie=&m;s.ready=1;delays=delayUs=0;{struct P{static void w(void*c,uint32_t region,uint32_t off,uint32_t value){struct Model*m=(struct Model*)c;wr(c,region,off,value);if(!region&&!off&&value==0x26){m->active=1;m->error=1;}}};s.io.write=P::w;}REQUIRE(leo_touch_aux_write(&s,0x66,0x26,&enable,1)==LEO_TOUCH_BUS_ERROR);REQUIRE(m.n==33&&s.ready);REQUIRE(delays==11&&delayUs==1000+10*5000);s.io.write=wr;m=Model{};s.io.cookie=&m;s.ready=1;REQUIRE(leo_touch_aux_write(&s,0x66,0x26,&enable,1)==0);
m=Model{};m.full=1;s.io.cookie=&m;s.ready=1;REQUIRE(leo_touch_aux_write(&s,0x66,0x26,&enable,1)==LEO_TOUCH_TIMEOUT);REQUIRE(!s.ready&&m.n==0);
 puts("shared I2C exact addresses/STOP, read-only gauge whitelist and error bounds pass");return 0;}
"""
class SharedI2CTests(unittest.TestCase):
 def test_actual_transfer_and_no_gauge_configuration_writes(self):
  self.assertIn("leo_touch_aux_write",(ROOT/"IOS7LeoTouchTransport.h").read_text(),"serialized auxiliary I2C missing")
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"main.cpp").write_text(HARNESS);subprocess.run(["c++","-x","c++","-fsanitize=address,undefined","-I",str(ROOT),str(p/"main.cpp"),str(ROOT/"leo_touch_transport.c"),"-o",str(p/"test")],check=True);r=subprocess.run([str(p/"test")],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
 def test_microp_brightness_matches_linux_led_protocol(self):
  self.assertTrue((ROOT/"IOS6LeoBacklightProtocol.h").exists(),"hardware backlight protocol missing")
  code=r"""
#include <stdint.h>
#include "IOS6LeoBacklightProtocol.h"
struct Calls {unsigned n,cmd[4],size[4];uint8_t data[4][2];unsigned fail;};
static int write(void*c,uint32_t cmd,const uint8_t*p,uint32_t n){Calls*m=(Calls*)c;unsigned i=m->n++;m->cmd[i]=cmd;m->size[i]=n;for(unsigned x=0;x<n;x++)m->data[i][x]=p[x];return m->fail==m->n?-4:0;}
int main(){Calls m={};if(leo_microp_set_backlight(512,write,&m)||m.n!=3||m.cmd[0]!=0x23||m.size[0]!=2||m.data[0][0]!=1||m.data[0][1]!=0||m.cmd[1]!=0x26||m.data[1][0]!=1||m.cmd[2]!=0x22||m.data[2][0]!=0x60)return 1;m=Calls{};if(leo_microp_set_backlight(0,write,&m)||m.n!=1||m.cmd[0]!=0x26||m.data[0][0]!=0)return 2;m=Calls{};if(leo_microp_set_backlight(1024,write,&m)||m.data[2][0]!=0x90)return 3;m=Calls{};if(leo_microp_set_backlight(1025,write,&m)!=-1||m.n)return 4;m=Calls{};m.fail=2;if(leo_microp_set_backlight(512,write,&m)!=-4||m.n!=2)return 5;return 0;}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(code);subprocess.run(["c++","-std=c++11","-fsanitize=address,undefined","-I",str(ROOT),str(p/"test.cpp"),"-o",str(p/"test")],check=True);r=subprocess.run([str(p/"test")],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
if __name__=="__main__":unittest.main()
