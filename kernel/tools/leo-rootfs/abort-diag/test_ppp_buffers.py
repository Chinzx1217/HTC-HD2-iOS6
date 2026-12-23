from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
SRC=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoPPP.cpp'
HARNESS=r'''
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "leo_mdp_ppp.h"
#define BOARD_CONFIG_QSD8250_LEO 1
#define IOLog(...) printf(__VA_ARGS__)
#define R(c) do{if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
typedef uintptr_t vm_offset_t;typedef unsigned IOOptionBits;typedef uint64_t IOByteCount;
enum{kIODirectionInOut=3,kIOMemoryPhysicallyContiguous=4,kIOMemoryMapperNone=8,kIOMapInhibitCache=16};
static void IOSleep(unsigned){}
typedef int boolean_t;
#define FALSE 0
static int interrupts=1;
static int ml_get_interrupts_enabled(){return interrupts;}
static int ml_set_interrupts_enabled(int enabled){int previous=interrupts;interrupts=enabled;return previous;}
static unsigned allocations,flushes,cleans,kicks;static int failure,disable;static uint32_t regs[0x50800/4];static uint64_t ns;
struct IOBufferMemoryDescriptor{uint8_t *va,*device;unsigned options,size,index;static IOBufferMemoryDescriptor* slots[3];
 static IOBufferMemoryDescriptor *withOptions(IOOptionBits o,unsigned n,unsigned){if(failure==1)return 0;IOBufferMemoryDescriptor*m=new IOBufferMemoryDescriptor;m->index=allocations++;m->options=o;m->size=n;m->va=(uint8_t*)calloc(n,1);m->device=(uint8_t*)calloc(n,1);slots[m->index]=m;return m;}
 uint64_t getPhysicalSegment(unsigned offset,IOByteCount*l,unsigned){*l=failure==2?size-1:size-offset;if(failure>=7&&size>1048576){*l=offset?size-offset:1048576;if(offset&&failure==9)*l=0;if(offset&&failure==10)*l=size-offset+1;}return failure==3?0x100000000ULL:0x21000000ULL+index*0x1000000ULL+offset+((offset&&failure==8)?4096:0);}
 void *getBytesNoCopy(){return va;}void release(){}
};IOBufferMemoryDescriptor* IOBufferMemoryDescriptor::slots[3];
extern "C" {uint64_t sane_size=0x0e700000;unsigned vm_page_free_count=50000,vm_page_free_reserved=10,vm_page_free_target=10;
 void flush_dcache(vm_offset_t,unsigned,int){flushes++;}
 void clean_dcache_region(vm_offset_t a,unsigned n){cleans++;auto*m=IOBufferMemoryDescriptor::slots[0];if(a==(uintptr_t)m->va)memcpy(m->device,m->va,n);}
 int PE_parse_boot_argn(const char*,void*out,unsigned){*(int*)out=!disable;return 1;}}
static uint32_t rd(void*,uint32_t o){return regs[o/4];}
static void wr(void*,uint32_t o,uint32_t v){if(o==0x28){regs[0x24/4]&=~v;return;}regs[o/4]=v;if(o!=0x30)return;kicks++;if(failure==4)return;
 auto*src=IOBufferMemoryDescriptor::slots[0];unsigned di=regs[0x10168/4]==0x23000000?2:1;auto*dst=IOBufferMemoryDescriptor::slots[di];uint8_t*d=dst->options&kIOMapInhibitCache?dst->va:dst->device;
 unsigned sw=regs[0x10108/4]&0xffff,sh=regs[0x10108/4]>>16,dw=regs[0x10164/4]&0xffff,dh=regs[0x10164/4]>>16;bool bgra=regs[0x10128/4]==0x03020001;
 for(unsigned y=0;y<dh;y++)for(unsigned x=0;x<dw;x++){const uint8_t*p=src->device+4*((y*sh/dh)*sw+x*sw/dw);unsigned r=bgra?p[2]:p[0],g=p[1],b=bgra?p[0]:p[2];assert(regs[0x10150/4]==0x327ff&&regs[0x10154/4]==0x03020001);((uint32_t*)d)[y*dw+x]=((uint32_t)p[3]<<24)|(r<<16)|(g<<8)|b;}
 if(failure==5)d[0]^=1;regs[0x24/4]|=1;}
static uint64_t now(void*){return ns+=1000000;}static void fence(void*){}static int alive(void*){return 1;}
'''
class PPPBufferTests(unittest.TestCase):
 def test_real_staging_cache_color_probe_and_timeout_isolation(self):
  self.assertTrue(SRC.exists())
  self.assertTrue('extern "C" int ios6leo_ppp_prepare(void)' in SRC.read_text(),'early reservation missing')
  src='\n'.join(l for l in SRC.read_text().splitlines() if not l.startswith('#include'))
  main=r'''
int main(int argc,char**argv){failure=argc>1?atoi(argv[1]):0;bool success=failure==0||failure==7;disable=failure==6;LeoPPPIO io={0,rd,wr,fence,now,alive};uint8_t pixels[480*1312],saved[sizeof(pixels)];for(unsigned i=0;i<sizeof(pixels);i++)pixels[i]=i*17;memcpy(saved,pixels,sizeof(pixels));const uint8_t*out=0;
 if(success||failure==4||failure==5){R(ios6leo_ppp_prepare()&&allocations==3&&kicks==0&&!validated);R(ios6leo_ppp_prepare()&&allocations==3&&kicks==0);}
 int ok=ios6leo_ppp_blit(pixels,sizeof(pixels),1312,0x42475241,320,480,&io,&out);R(!memcmp(saved,pixels,sizeof(pixels)));
 if(success){R(ok&&out&&kicks==3&&cleans==3&&flushes==3);R((IOBufferMemoryDescriptor::slots[0]->options&(kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone))==12);for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x++){const uint8_t*p=pixels+(y*480/800)*1312+(x*320/480)*4;R(((const uint32_t*)out)[y*480+x]==(((uint32_t)p[3]<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0]));}const uint8_t*first=out;uint32_t pa=ios6leo_ppp_scanout_address(first);R(pa==0x22000000);uint32_t firstpixel=((const uint32_t*)first)[0];pixels[2]^=128;R(ios6leo_ppp_blit(pixels,sizeof(pixels),1312,0x42475241,320,480,&io,&out));R(out!=first&&ios6leo_ppp_scanout_address(out)==0x23000000&&((const uint32_t*)first)[0]==firstpixel);R(!ios6leo_ppp_scanout_address(first)&&!ios6leo_ppp_scanout_address(pixels));R(ios6leo_ppp_blit(pixels,sizeof(pixels),1312,0x42475241,320,480,&io,&out)&&out==first);}
 else{R(!ok&&!out);unsigned before=kicks;R(!ios6leo_ppp_blit(pixels,sizeof(pixels),1312,0x42475241,320,480,&io,&out)&&kicks==before);if(failure==4||failure==5)R(kicks==1);else R(kicks==0);}
 return 0;}
'''
  with tempfile.TemporaryDirectory() as t:
   p=Path(t);(p/'h.cpp').write_text(HARNESS+src+main);subprocess.run(['c++','-I',str(ROOT/'xnu/pexpert/arm'),str(p/'h.cpp'),'-o',str(p/'h')],check=True)
   for n in range(11):
    r=subprocess.run([str(p/'h'),str(n)],capture_output=True,text=True);self.assertEqual(r.returncode,0,'case'+str(n)+':'+r.stderr+r.stdout)
if __name__=='__main__':unittest.main()
