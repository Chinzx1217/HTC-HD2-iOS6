from pathlib import Path
import subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parents[3]/"xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
HARNESS=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "IOS6LeoButtons.h"
#include "IOS6LeoButtonWire.h"
#define REQUIRE(c) do {if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
struct Model {uint32_t out,oe,oe3,matrix,power;unsigned writes,delays;int invalid;uint32_t irq1,irq3;};
static uint32_t rd(void *c,uint32_t r,uint32_t o){struct Model*m=(struct Model*)c;if(r==3&&o==0xc60)return m->irq1;if(r==2&&o==0x8b8)return m->irq3;if(r==3&&o==0xc00)return m->out;if(r==3&&o==0xc08)return m->oe;if(r==2&&o==0x828)return m->oe3;if(r==2&&o==0x858)return m->power;if(r==3&&o==0xc20){if(m->invalid)return 0xffffffffU;uint32_t x=0xffffffffU;unsigned pins[3]={33,32,31};for(unsigned col=0;col<3;col++)if(!(m->out&(1U<<(pins[col]-16))))for(unsigned row=0;row<3;row++)if(m->matrix&(1U<<(col*3+row)))x&=~(1U<<(26-row));return x;}return 0xffffffffU;}
static void wr(void*c,uint32_t r,uint32_t o,uint32_t v){struct Model*m=(struct Model*)c;if(r==3&&o==0xc60)m->irq1=v;else if(r==2&&o==0x8b8)m->irq3=v;else if(r==3&&o==0xc00)m->out=v;else if(r==3&&o==0xc08)m->oe=v;else if(r==2&&o==0x828)m->oe3=v;else m->invalid=1;m->writes++;}
static int delay(void*c,uint32_t us){struct Model*m=(struct Model*)c;m->delays++;return us==40;}
static int mapped(void*c){return !((struct Model*)c)->invalid;}
int main(){
 LeoButtonPacket p;REQUIRE(leo_button_packet(0x40,1,0x1122334455667788ULL,0,&p));
 const uint8_t golden[56]={0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,0,0,0,0,1,0,0,0,40,0,0,0,3,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,12,0,64,0,1,0,0,0};REQUIRE(!memcmp(&p,golden,56));
 uint32_t filtered=99;p.options=1;REQUIRE(leo_button_filter_usage(&p,56,&filtered)&&filtered==0x40);p.usage=0xe9;REQUIRE(leo_button_filter_usage(&p,56,&filtered)&&filtered==0xe9);p.page=7;REQUIRE(!leo_button_filter_usage(&p,56,&filtered)&&filtered==0xe9);p.page=12;p.usage=0x41;REQUIRE(!leo_button_filter_usage(&p,56,&filtered));p.usage=0x40;REQUIRE(!leo_button_filter_usage(&p,55,&filtered));p.depth=1;REQUIRE(!leo_button_filter_usage(&p,56,&filtered));p.depth=0;p.eventCount=2;REQUIRE(!leo_button_filter_usage(&p,56,&filtered));p.eventCount=1;p.options=0x10000;REQUIRE(!leo_button_filter_usage(&p,56,&filtered));
 unsigned usages[4]={0x40,0x30,0xe9,0xea};for(unsigned i=0;i<4;i++)for(unsigned down=0;down<2;down++){REQUIRE(leo_button_packet(usages[i],down,100,9,&p));REQUIRE(p.usage==usages[i]&&p.down==down&&p.options==0&&p.sender==9);}REQUIRE(!leo_button_packet(0x10040,1,100,0,&p));REQUIRE(!leo_button_packet(0x41,1,100,0,&p));REQUIRE(!leo_button_packet(0x40,2,100,0,&p));
 struct Model m={0xa5a5a5a5,0x5a5a5a5a,0x5a5a5a5a,0,0xffffffffU,0,0,0};m.irq1=m.irq3=0xa5a5a5a5U;uint32_t origOut=m.out,origOE=m.oe,orig3=m.oe3;LeoButtonsIO io={&m,rd,wr,delay,mapped};LeoButtonsState s;REQUIRE(leo_buttons_init(&s,&io));REQUIRE(m.irq1==(0xa5a5a5a5U&~0x07000000U)&&m.irq3==(0xa5a5a5a5U&~(1U<<26)));REQUIRE((m.out&~0x38000U)==(origOut&~0x38000U));REQUIRE((m.oe&~0x7038000U)==(origOE&~0x7038000U));REQUIRE((m.oe3&~(1U<<26))==(orig3&~(1U<<26)));
 uint32_t mask=99;REQUIRE(leo_buttons_poll(&s,100000000,&mask)&&mask==0);m.matrix=1U<<7;REQUIRE(leo_buttons_poll(&s,110000000,&mask)&&mask==0);REQUIRE(leo_buttons_poll(&s,114000000,&mask)&&mask==0);REQUIRE(leo_buttons_poll(&s,115000000,&mask)&&mask==1);m.matrix=0;REQUIRE(leo_buttons_poll(&s,116000000,&mask)&&mask==1);REQUIRE(leo_buttons_poll(&s,121000000,&mask)&&mask==0);
 m.matrix=(1U<<2)|(1U<<3)|(1U<<4)|(1U<<6);REQUIRE(leo_buttons_poll(&s,130000000,&mask)&&mask==0);REQUIRE(leo_buttons_poll(&s,136000000,&mask)&&mask==0);m.matrix=(1U<<0)|(1U<<1)|(1U<<5)|(1U<<7);REQUIRE(leo_buttons_poll(&s,140000000,&mask));REQUIRE(leo_buttons_poll(&s,145000000,&mask)&&mask==15);m.invalid=1;REQUIRE(!leo_buttons_poll(&s,150000000,&mask)&&mask==15);m.invalid=0;REQUIRE(!leo_buttons_poll(&s,120000000,&mask)&&mask==15);
 m.matrix=3U|(3U<<3);REQUIRE(leo_buttons_poll(&s,155000000,&mask)&&mask==15);
 m.matrix=0;m.power=0;REQUIRE(leo_buttons_poll(&s,160000000,&mask));REQUIRE(leo_buttons_poll(&s,165000000,&mask)&&mask==2);m.matrix=1U<<5;REQUIRE(leo_buttons_poll(&s,170000000,&mask)&&mask==2);m.power=1U<<26;REQUIRE(leo_buttons_poll(&s,175000000,&mask)&&mask==2);m.matrix=0;REQUIRE(leo_buttons_poll(&s,180000000,&mask));REQUIRE(leo_buttons_poll(&s,185000000,&mask)&&mask==0);
 m.matrix=0;m.power=0xffffffffU;REQUIRE(leo_buttons_init(&s,&io));REQUIRE(leo_buttons_poll(&s,200000000,&mask)&&mask==0);m.matrix=3U|(3U<<3);m.power=~(1U<<26);REQUIRE(leo_buttons_poll(&s,210000000,&mask)&&mask==0);REQUIRE(leo_buttons_poll(&s,215000000,&mask)&&mask==2);m.power=0xffffffffU;REQUIRE(leo_buttons_poll(&s,220000000,&mask)&&mask==2);REQUIRE(leo_buttons_poll(&s,225000000,&mask)&&mask==0);
 LeoButtonFIFO fifo={0};REQUIRE(leo_button_capture(&fifo,1,100,0));REQUIRE(leo_button_capture(&fifo,0,101,0));REQUIRE(leo_button_capture(&fifo,1,102,0));REQUIRE(leo_button_capture(&fifo,0,103,0));for(unsigned i=0;i<4;i++){REQUIRE(leo_button_peek(&fifo,&p));REQUIRE(p.usage==0x40&&p.down==(i%2?0:1)&&p.timeStamp==100+i);leo_button_pop(&fifo);}REQUIRE(fifo.count==0);
 for(unsigned i=0;i<32;i++)REQUIRE(leo_button_capture(&fifo,i%2?0:1,200+i,0));REQUIRE(fifo.count==32);REQUIRE(!leo_button_capture(&fifo,1,300,0));for(unsigned i=0;i<32;i++){REQUIRE(leo_button_peek(&fifo,&p));REQUIRE(p.timeStamp==200+i);leo_button_pop(&fifo);}REQUIRE(leo_button_capture(&fifo,15,400,0)&&fifo.count==4);puts("physical keys, native wire, debounce and ordered FIFO pass");return 0;
}
"""
class ButtonTests(unittest.TestCase):
 def test_real_matrix_wire_and_ordered_edges(self):
  self.assertTrue((HERE/"IOS6LeoButtons.h").exists(),"physical key scanner missing")
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(HARNESS);subprocess.run(["c++","-fsanitize=address,undefined","-I",str(HERE),str(p/"test.cpp"),"-o",str(p/"test")],check=True);r=subprocess.run([str(p/"test")],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=="__main__":unittest.main()
