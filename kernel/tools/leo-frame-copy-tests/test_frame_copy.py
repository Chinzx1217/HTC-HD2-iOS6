"""Compile the production blit body against real PPP logic and host DMA interfaces.

Catches: contiguous-copy regression, bad stride/extent, dropped clean/fence,
invalid-input access, and publication after actual PPP failure. No target runs.
"""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoPPP.cpp'
HEADER = ROOT / 'xnu/pexpert/arm'

PRELUDE = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "leo_mdp_ppp.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"line %d: %s\n",__LINE__,#c); exit(1); } } while (0)
using vm_offset_t = uintptr_t;
static std::vector<uint8_t> storage(614432,0xa5);
static uint8_t *stageVA=storage.data()+16,*scratchVA[2];
static uint32_t stagePA=0x21000000,scratchPA[2]={0x22000000,0x22400000};
static unsigned nextOutput,lastOutput,notes,copies,cleans;
static uint64_t copied,lastTiming[3];
static LeoPPPState state;
static bool attempted=true,validated=true,interrupts=true;
static char events[1024];static unsigned eventCount;
static void *tracked_memcpy(void *d,const void *s,size_t n){++copies;copied+=n;events[eventCount++]='C';return memcpy(d,s,n);}
static void clean_dcache_region(vm_offset_t p,unsigned n){CHECK(p==(vm_offset_t)stageVA&&n==614400);++cleans;events[eventCount++]='K';}
static bool ml_get_interrupts_enabled(){return interrupts;}
static void ppp_pause(void *){}
static void IOLog(const char *,...){}
extern "C" int ios6leo_ppp_prepare(){return 1;}
static bool color_test(const LeoPPPIO *,uint32_t){return true;}
struct DMA {uint32_t reg[0x50800/4];uint64_t now;bool alive,done;unsigned kicks;};
static uint32_t rd(void *c,uint32_t o){return ((DMA*)c)->reg[o/4];}
static void wr(void *c,uint32_t o,uint32_t v){DMA*d=(DMA*)c;if(o==0x28)d->reg[0x24/4]&=~v;else{d->reg[o/4]=v;if(o==0x30){++d->kicks;if(d->done)d->reg[0x24/4]|=1;}}}
static void fence(void *){if(eventCount<sizeof(events))events[eventCount++]='F';}
static uint64_t now(void *c){return ((DMA*)c)->now+=1000000;}
static int alive(void *c){return ((DMA*)c)->alive;}
#define memcpy tracked_memcpy
'''
TAIL = r'''
#undef memcpy
static void reset(){memset(&state,0,sizeof(state));memset(storage.data(),0xa5,storage.size());copies=cleans=eventCount=0;copied=0;nextOutput=lastOutput=0;interrupts=validated=attempted=true;scratchVA[0]=(uint8_t*)0x1000;scratchVA[1]=(uint8_t*)0x2000;}
static uint8_t pixel(unsigned y,unsigned x,uint32_t format){return (uint8_t)((y*73U)^(x*37U)^(format==0x42475241U?0x19U:0xd3U));}
static void valid_copy(unsigned row,unsigned offset,uint32_t format,bool done){
 reset();const unsigned bytes=479*row+1280;
 std::vector<uint8_t> input(bytes+offset+16,0xee);uint8_t*p=input.data()+offset;
 for(unsigned y=0;y<480;++y)for(unsigned x=0;x<1280;++x)p[y*row+x]=pixel(y,x,format);
 std::vector<uint8_t> before=input;
 DMA d={};d.alive=true;d.done=done;LeoPPPIO io={&d,rd,wr,fence,now,alive,nullptr};
 const uint8_t*out=(const uint8_t*)0x7777;
 int result=ios6leo_ppp_blit(p,bytes,row,format,320,480,&io,&out);
 CHECK(result==(done?1:0));CHECK(copies==(row==1280?1U:480U));CHECK(copied==614400&&cleans==1);
 CHECK(events[copies]=='K'&&events[copies+1]=='F');CHECK(d.kicks==1);
 for(unsigned y=0;y<480;++y)for(unsigned x=0;x<1280;++x)CHECK(stageVA[y*1280+x]==pixel(y,x,format));
 for(unsigned i=0;i<16;++i)CHECK(storage[i]==0xa5&&storage[614416+i]==0xa5);
 CHECK(input==before);
 if(done){CHECK(out==scratchVA[0]&&state.completed==1&&!state.pending&&!state.quarantined&&nextOutput==1);}
 else {CHECK(out==(const uint8_t*)0x7777&&state.pending&&state.quarantined&&state.completed==0&&nextOutput==0);
  unsigned oldCopies=copies;CHECK(!ios6leo_ppp_blit(p,bytes,row,format,320,480,&io,&out)&&copies==oldCopies&&d.kicks==1);}
}
static void rejected(unsigned bytes,unsigned row,unsigned format,unsigned width,unsigned height,int mode){
 reset();std::vector<uint8_t> input(614400,0x33);DMA d={};d.alive=true;d.done=true;LeoPPPIO io={&d,rd,wr,fence,now,alive,nullptr};
 if(mode==1)interrupts=false;if(mode==2)d.alive=false;
 const uint8_t*out=(const uint8_t*)0x7777;
 CHECK(!ios6leo_ppp_blit(mode==3?nullptr:input.data(),bytes,row,format,width,height,mode==4?nullptr:&io,mode==5?nullptr:&out));
 CHECK(!copies&&!cleans&&!eventCount&&!d.kicks&&out==(const uint8_t*)0x7777);
 for(uint8_t c:storage)CHECK(c==0xa5);
}
int main(){
 for(unsigned row:{1280U,1344U,16384U})for(unsigned offset:{0U,1U,7U})for(uint32_t format:{0x42475241U,0x52474241U})valid_copy(row,offset,format,true);
 valid_copy(1280,1,0x42475241U,false);valid_copy(1344,7,0x52474241U,false);
 rejected(614399,1280,0x42475241,320,480,0);rejected(645055,1344,0x42475241,320,480,0);
 for(unsigned row:{0U,1276U,1282U,16388U,0xfffffffcU})rejected(0xffffffff,row,0x42475241,320,480,0);
 rejected(614400,1280,0,320,480,0);rejected(614400,1280,0x42475241,321,480,0);rejected(614400,1280,0x42475241,320,481,0);
 for(int mode=1;mode<=5;++mode)rejected(614400,1280,0x42475241,320,480,mode);
 puts("actual production blit: contiguous/padded BGRA/RGBA, byte guards, bounds, clean/fence, no-DONE quarantine pass");
}
'''

class FrameCopyTest(unittest.TestCase):
    def test_real_blit_preserves_bytes_fences_and_failures_with_one_contiguous_copy(self):
        source = SOURCE.read_text()
        start = source.index('extern "C" int ios6leo_ppp_blit(')
        body = source[start:source.index('\n#endif', start)]
        # Only the production blit is extracted: IoKit allocation cannot run on
        # the host. The unchanged real PPP recipe/poller is included directly.
        with tempfile.TemporaryDirectory(prefix='leo-frame-copy-', dir=os.environ.get('LEO_TEST_TMPDIR')) as temporary:
            temp = Path(temporary)
            cpp = temp / 'blit.cpp'
            cpp.write_text(PRELUDE + body + TAIL)
            command = ['c++', '-std=c++11', '-O2', '-fno-builtin', '-fsanitize=address,undefined',
                       '-fno-omit-frame-pointer', '-I', str(HEADER), str(cpp), '-o', str(temp / 'blit')]
            compiled = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
            run = subprocess.run([str(temp / 'blit')], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            print(run.stdout.strip())

if __name__ == '__main__':
    unittest.main()
