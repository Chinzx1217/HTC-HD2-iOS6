"""Puts the rectangle test into the kernel tree: `gpu rect`, `gpu tex`, `gpu show`. Run once, while nobody builds.

  py -3 apply.py          only check that every place is found exactly once
  py -3 apply.py write    do it

NOT before the author of work/gpu-gl reports that pm4_test passes (24 Dec 00:45: it does not yet).
"""
import os, re, sys
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
G = W + r'\gpu-gl' + '\\'
new = {}

def load(p):
    if p not in new:
        new[p] = open(p, encoding='utf-8', newline='').read()
    return new[p]

def swap(p, old, put):
    t = load(p)                                     # some of these files mix both line ends
    found = list(re.finditer('\\r?\\n'.join(re.escape(x) for x in old.split('\n')), t))
    if len(found) != 1:
        sys.exit('%s: %d times: %r' % (os.path.basename(p), len(found), old[:70]))
    m = found[0]
    new[p] = t[:m.start()] + (put.replace('\n', '\r\n') if '\r\n' in m.group() else put) + t[m.end():]

# ---- IOS6LeoGPU.cpp
P = A + 'IOS6LeoGPU.cpp'
swap(P, '#include "IOS6LeoGPUMicrocode.inc"\n', '#include "IOS6LeoGPUMicrocode.inc"\n#include "hd2gl_pm4.h"\n')
swap(P, 'extern "C" void ios6leo_gpu_status(uint32_t out[4]);\n',
 'extern "C" void ios6leo_gpu_status(uint32_t out[4]);\nextern "C" void ios6leo_gpu_reserve(void);\n'
 'extern "C" int ios6leo_display_show_picture(const uint8_t *pixels,uint32_t bytes,uint32_t row,uint32_t format,uint32_t ms);\n')
swap(P, '''  IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(
   kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache,BLOCK,4096);
  if(!m)return false;
  IOByteCount length=0;uint64_t pa=m->getPhysicalSegment(0,&length,kIOMemoryMapperNone);
  uint8_t *va=(uint8_t *)m->getBytesNoCopy();uint32_t covered=(uint32_t)length;
  bool ok=va&&length&&length<=BLOCK&&!(pa&4095U)&&pa>=0x12000000ULL&&pa<=0x2e700000ULL-BLOCK;
  while(ok&&covered<BLOCK){
   IOByteCount more=0;uint64_t next=m->getPhysicalSegment(covered,&more,kIOMemoryMapperNone);
   if(!more||more>BLOCK-covered||next!=pa+covered)ok=false;else covered+=(uint32_t)more;
  }
  if(!ok){IOLog("IOS6LEO GPU buffer rejected pa=%llx\\n",(unsigned long long)pa);m->release();return false;}
  flush_dcache((vm_offset_t)va,BLOCK,0);
  block=m;blockVA=va;blockPA=(uint32_t)pa;
''', '''  block=contiguous(BLOCK,&blockVA,&blockPA);
  if(!block)return false;
''')
swap(P, 'static bool prepare(void)\n', '''/* uncached, in one piece, never given back */
static IOBufferMemoryDescriptor *contiguous(uint32_t bytes,uint8_t **outVA,uint32_t *outPA)
{
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(
  kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache,bytes,4096);
 if(!m)return 0;
 IOByteCount length=0;uint64_t pa=m->getPhysicalSegment(0,&length,kIOMemoryMapperNone);
 uint8_t *va=(uint8_t *)m->getBytesNoCopy();uint32_t covered=(uint32_t)length;
 bool ok=va&&length&&length<=bytes&&!(pa&4095U)&&pa>=0x12000000ULL&&pa<=0x2e700000ULL-bytes;
 while(ok&&covered<bytes){
  IOByteCount more=0;uint64_t next=m->getPhysicalSegment(covered,&more,kIOMemoryMapperNone);
  if(!more||more>bytes-covered||next!=pa+covered)ok=false;else covered+=(uint32_t)more;
 }
 if(!ok){IOLog("IOS6LEO GPU buffer rejected pa=%llx\\n",(unsigned long long)pa);m->release();return 0;}
 flush_dcache((vm_offset_t)va,bytes,0);
 *outVA=va;*outPA=(uint32_t)pa;return m;
}
static bool prepare(void)
''')
swap(P, '/* true = off. false = not idle, left powered. */\n', r'''/* ---- a whole picture, 320x480, drawn in strips by the builder in hd2gl_pm4.c. The MMU is still off, so its addresses
 * are the physical ones of this second private buffer: vertices, commands, texture, guard, picture, guard. */
enum { BIG_VERTS=0, BIG_CMD=0x1000, BIG_CMD_WORDS=0x1c00, BIG_TEX=0x8000, TEX_W=80, TEX_H=120, TEX_ROW=384,
       BIG_GUARD0=0x14000, BIG_PIC=0x15000, PIC_W=320, PIC_H=480, PIC_ROW=1280, PIC_BYTES=PIC_ROW*PIC_H,
       BIG_GUARD1=BIG_PIC+PIC_BYTES, BIG_BYTES=BIG_GUARD1+GUARD_BYTES, SPEED_FRAMES=30 };
static IOBufferMemoryDescriptor *big;static uint8_t *bigVA;static uint32_t bigPA;
static const uint32_t BACK_PIXEL=0xff604020U,RECT_PIXEL=0xff1080ffU; /* bytes r g b a in memory */

/* At start-up, while memory still lies together; takes nothing without leo_gpu=1. */
extern "C" void ios6leo_gpu_reserve(void)
{
 int enabled=0;(void)PE_parse_boot_argn("leo_gpu",&enabled,sizeof(enabled));
 if(enabled==1&&!big)big=contiguous(BIG_BYTES,&bigVA,&bigPA);
 if(enabled==1)IOLog("IOS6LEO GPU picture buffer %s\n",big?"reserved":"not available");
}
static uint32_t tex_pixel(uint32_t x,uint32_t y)
{return 0xff000000U|((((x>>3)+(y>>3))&1U)?0xff0000U:0U)|(y*2U)<<8|x*3U;}
/* what has to be at x, y */
static uint32_t want_pixel(uint32_t x,uint32_t y,bool textured)
{
 if(textured&&x>=120U&&x<200U&&y>=180U&&y<300U)return tex_pixel(x-120U,y-180U);
 return x>=40U&&x<280U&&y>=60U&&y<420U?RECT_PIXEL:BACK_PIXEL;
}
static uint32_t resolve_surface(void *,uint32_t kind,uint32_t id,uint32_t *access)
{
 if(kind!=HD2GL_BUFFER)return 0;
 if(id==1U){*access=HD2GL_READ|HD2GL_WRITE;return PIC_BYTES;}
 if(id==2U){*access=HD2GL_READ;return TEX_ROW*TEX_H;}
 return 0;
}
/* six corners of a rectangle from (-half,-half) to (half,half); all numbers as bits, no floating point in the kernel */
static uint32_t *corners6(uint32_t *w,uint32_t half,uint32_t colour)
{
 static const uint8_t at[6]={0,1,3,0,3,2};
 for(unsigned i=0;i<6U;i++,w+=12){
  uint32_t right=at[i]&1U,down=at[i]>>1;
  bzero(w,48);
  w[0]=right?half:half|0x80000000U;w[1]=down?half:half|0x80000000U;w[3]=0x3f800000U;
  w[4]=right?0x3f800000U:0;w[5]=down?0x3f800000U:0;w[10]=colour;
 }
 return w;
}
static uint32_t listWords[256];
static int make_list(bool textured,struct hd2gl_view *view)
{
 uint32_t commands=textured?3U:2U,vertexCount=textured?12U:6U,at=0;
 bzero(listWords,sizeof(listWords));
 struct hd2gl_list *l=(struct hd2gl_list *)listWords;
 struct hd2gl_surface *s=(struct hd2gl_surface *)(l+1);struct hd2gl_command *c=(struct hd2gl_command *)(s+2);
 l->magic=HD2GL_MAGIC;l->version=HD2GL_VERSION;l->surfaces=2;l->commands=commands;l->vertices=vertexCount;
 l->bytes=sizeof(*l)+2U*sizeof(*s)+commands*sizeof(*c)+vertexCount*sizeof(struct hd2gl_vertex);
 if(l->bytes>sizeof(listWords))return -1;
 s[0].kind=s[1].kind=HD2GL_BUFFER;s[0].id=1;s[1].id=2;s[0].format=s[1].format=HD2GL_RGBA8;
 s[0].width=PIC_W;s[0].height=PIC_H;s[0].stride=PIC_ROW;s[1].width=TEX_W;s[1].height=TEX_H;s[1].stride=TEX_ROW;
 for(uint32_t i=0;i<commands;i++){c[i].op=i?HD2GL_DRAW:HD2GL_CLEAR;c[i].w=PIC_W;c[i].h=PIC_H;}
 for(unsigned i=0;i<4U;i++)c[0].color[i]=(uint8_t)(BACK_PIXEL>>(8U*i));
 c[1].program=HD2GL_P_COLOR;c[1].count=6;
 if(textured){c[2].program=HD2GL_P_TEX;c[2].first=6;c[2].count=6;c[2].unit[0].surface=1;}
 uint32_t *w=corners6((uint32_t *)(c+commands),0x3f400000U,RECT_PIXEL);   /* 40..280, 60..420 */
 if(textured)(void)corners6(w,0x3e800000U,0xffffffffU);                    /* 120..200, 180..300: one texel, one pixel */
 int r=hd2gl_check(listWords,l->bytes,resolve_surface,0,view,&at);
 if(r)IOLog("IOS6LEO GPU list refused: rule %d at %u\n",r,(unsigned)at);
 return r;
}
/* What is in the ring from now on is done when the value arrives. Short waits first: this one is also timed. */
static bool finish_frame(uint32_t value,uint32_t *us)
{
 volatile uint32_t *f=(volatile uint32_t *)(blockVA+OFF_FENCE);uint32_t w[16];
 uint32_t n=hd2gl_pm4_fence(w,16,blockPA+OFF_FENCE,value);
 if(!n)return false;
 for(uint32_t i=0;i<n;i++)out(w[i]);
 if(overflow){IOLog("IOS6LEO GPU ring overflow, not submitted\n");return false;}
 uint64_t begin=mach_absolute_time(),ns=0;wr(R_RB_WPTR,wptr);
 for(;;){
  barrier();bool there=*f==value&&rd(R_RBBM_STATUS)==IDLE_STATUS;
  uint64_t passed=mach_absolute_time()-begin;AbsoluteTime t;bcopy(&passed,&t,sizeof(t));absolutetime_to_nanoseconds(t,&ns);
  if(there){*us=(uint32_t)(ns/1000ULL);lastStatus=IDLE_STATUS;return true;}
  if(ns>500000000ULL)break;
  if(ns<20000000ULL)IODelay(20);else IOSleep(1);
 }
 IOLog("IOS6LEO GPU fence holds %08x, expected %08x\n",(unsigned)*f,(unsigned)value);dump("frame");return false;
}
static int compare_picture(bool textured)
{
 volatile uint32_t *d=(volatile uint32_t *)(bigVA+BIG_PIC);uint32_t wrong=0,first=0,outside=0;
 for(uint32_t y=0;y<PIC_H;y++)for(uint32_t x=0;x<PIC_W;x++)
  if(d[y*PIC_W+x]!=want_pixel(x,y,textured)&&!wrong++)first=y<<16|x;
 for(uint32_t i=0;i<GUARD_BYTES/4U;i++){
  if(((volatile uint32_t *)(bigVA+BIG_GUARD0))[i]!=PATTERN)outside++;
  if(((volatile uint32_t *)(bigVA+BIG_GUARD1))[i]!=PATTERN)outside++;
 }
 IOLog("IOS6LEO GPU picture: %u of %u pixels wrong, %u words written outside\n",(unsigned)wrong,(unsigned)(PIC_W*PIC_H),(unsigned)outside);
 if(wrong){uint32_t x=first&0xffffU,y=first>>16;
  IOLog("IOS6LEO GPU first wrong pixel %u,%u = %08x want %08x\n",(unsigned)x,(unsigned)y,(unsigned)d[y*PIC_W+x],(unsigned)want_pixel(x,y,textured));}
 return wrong||outside?-76:0;
}
static int picture(bool textured)
{
 struct hd2gl_view view;uint32_t base[2],words=0,us=0,n;
 uint32_t *cmd=(uint32_t *)(bigVA+BIG_CMD);
 for(uint32_t i=0;i<BIG_BYTES/4U;i++)((volatile uint32_t *)bigVA)[i]=i>=BIG_GUARD0/4U?PATTERN:0;
 for(uint32_t y=0;y<TEX_H;y++)for(uint32_t x=0;x<TEX_W;x++)((volatile uint32_t *)(bigVA+BIG_TEX))[y*(TEX_ROW/4U)+x]=tex_pixel(x,y);
 if(make_list(textured,&view))return -71;
 base[0]=bigPA+BIG_PIC;base[1]=bigPA+BIG_TEX;
 n=hd2gl_pm4_init(cmd,BIG_CMD_WORDS);if(!n)return -72;
 for(uint32_t i=0;i<n;i++)out(cmd[i]);
 if(!submit("state"))return -73;
 int r=hd2gl_pm4_build(&view,base,bigPA+BIG_VERTS,(struct hd2gl_vertex *)(bigVA+BIG_VERTS),cmd,BIG_CMD_WORDS,&words);
 if(r||!words){IOLog("IOS6LEO GPU builder refused: %d\n",r);return -72;}
 barrier();
 if(!textured)for(uint32_t i=0;i<words;i++)out(cmd[i]);               /* straight in the ring, like the small test */
 else{pkt3(0x37,2);out(bigPA+BIG_CMD);out(words);}                     /* a list of its own: what the real driver will do */
 if(!finish_frame(0x4c454f33,&us))return -74;
 IOLog("IOS6LEO GPU picture drawn, %u command words, %u us\n",(unsigned)words,(unsigned)us);
 r=compare_picture(textured);
 if(r||!textured)return r;
 uint32_t total=0,longest=0;
 for(uint32_t i=0;i<SPEED_FRAMES;i++){
  pkt3(0x37,2);out(bigPA+BIG_CMD);out(words);
  if(!finish_frame(0x4c460000U+i,&us))return -77;
  total+=us;if(us>longest)longest=us;
 }
 IOLog("IOS6LEO GPU %u pictures: average %u us, longest %u us\n",(unsigned)SPEED_FRAMES,(unsigned)(total/SPEED_FRAMES),(unsigned)longest);
 return compare_picture(textured);
}
/* true = off. false = not idle, left powered. */
''')
swap(P, '/* stage 1 = power and chip ID, 2 = and ring, 3 = and fill.\n',
     '/* stage 1 = power and chip ID, 2 = and ring, 3 = and fill, 4 = ring and coloured rectangle, 5 = also textured, 6 = 5 and on the screen.\n')
swap(P, ' step(2,"rail and clocks on");\n',
     ' if(stage>=4&&!big){IOLog("IOS6LEO GPU no picture buffer\\n");return lastResult=-70;}\n step(2,"rail and clocks on");\n')
swap(P, ' if(!r&&stage>=3){step(6,"64x64 fill and check");r=fill();}\n',
     ' if(!r&&stage==3){step(6,"64x64 fill and check");r=fill();}\n if(!r&&stage>=4){step(6,stage==4?"coloured rectangle, 320x480":"textured rectangle, 320x480");r=picture(stage>4);}\n')
swap(P, ''' IOLog("IOS6LEO GPU %s result=%d stage=%d\\n",r?"FAILED":"PASSED",r,stage);
''', ''' if(!r&&stage>=6){ /* the GPU is off again: only the display is new here */
  step(8,"show the picture for 2 seconds");
  int shown=ios6leo_display_show_picture(bigVA+BIG_PIC,PIC_BYTES,PIC_ROW,0x52474241U,2000);
  if(shown){IOLog("IOS6LEO GPU show result=%d\\n",shown);r=-80;}
 }
 IOLog("IOS6LEO GPU %s result=%d stage=%d\\n",r?"FAILED":"PASSED",r,stage);
''')

# ---- IOS7LeoDisplay.cpp
D = A + 'IOS7LeoDisplay.cpp'
swap(D, 'static IOReturn ios7lab_present_owned_scanout(uint32_t id)\n{\n', 'static IOReturn ios7lab_present_owned_scanout(uint32_t id,bool again=false)\n{\n')
swap(D, '    uint64_t callBegin=mach_absolute_time();\n    bool tryAsync=false,staged=false;',
     '    if(again)id=activeScanoutSurfaceID; /* only changes under presentationLock */\n    uint64_t callBegin=mach_absolute_time();\n    bool tryAsync=false,staged=false;')
swap(D, 'extern "C" int ios6leo_ppp_prepare(void);\nvoid ios7leo_register_display(IOService *platform)\n', '''extern "C" int ios6leo_ppp_prepare(void);
extern "C" void ios6leo_gpu_reserve(void);
/* Serial command "gpu show" only: a 320x480 picture for a while, then what iOS showed last. iOS waits in SwapEnd meanwhile. */
extern "C" int ios6leo_display_show_picture(const uint8_t *pixels,uint32_t bytes,uint32_t row,uint32_t format,uint32_t ms)
{
    if(!pixels||!primaryLock||!presentationLock||leoWidth!=320U||ms>5000U)return -1;
    IOLockLock(presentationLock);
    if(asyncEnabled){
        IOLockLock(asyncLock);
        while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);
        IOLockUnlock(asyncLock);
    }
    uint64_t completed=0;
    IOLockLock(primaryLock);scanoutInFlight=true;IOLockUnlock(primaryLock);
    bool ok=ios7leo_display_present_with_source_release(pixels,bytes,row,format,320U,480U,&completed,0,0)!=0;
    IOLockLock(primaryLock);if(ok)scanoutSequence=completed;scanoutInFlight=false;IOLockUnlock(primaryLock);
    if(ok)IOSleep(ms);
    IOLockUnlock(presentationLock);
    IOReturn back=ios7lab_present_owned_scanout(0,true);
    if(back!=kIOReturnSuccess)IOLog("Leo display: iOS picture not back yet (%x), its next frame brings it\\n",back);
    return ok?0:-2;
}
void ios7leo_register_display(IOService *platform)
''')
swap(D, '    if(leoWidth==320U)(void)ios6leo_ppp_prepare();\n    ios7lab_async_present_init();\n',
     '    if(leoWidth==320U)(void)ios6leo_ppp_prepare();\n    ios6leo_gpu_reserve(); /* nothing without leo_gpu=1 */\n    ios7lab_async_present_init();\n')

# ---- serial command
U = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
swap(U, '  int stage=word(rest,"id",&more)?1:word(rest,"ring",&more)?2:3;if(stage==3)more=rest;\n',
     '  int stage=word(rest,"id",&more)?1:word(rest,"ring",&more)?2:word(rest,"rect",&more)?4:word(rest,"tex",&more)?5:word(rest,"show",&more)?6:3;if(stage==3)more=rest;\n')
swap(U, '  if(*rest==\'s\'||gpuBusy)', '  if((*rest==\'s\'&&stage!=6)||gpuBusy)')
swap(U, 'usage: gpu [id|ring] [keep] | gpu s', 'usage: gpu [id|ring|rect|tex|show] [keep] | gpu s')

# ---- the builder, one unit
new[A + 'IOS6LeoGL.cpp'] = '''#if defined(BOARD_CONFIG_QSD8250_LEO)
/* The GL list check and the Adreno command builder; the files come from work/gpu-gl. */
extern "C" {
#include "hd2gl_check.inc"
#include "hd2gl_program.inc"
#include "hd2gl_pm4.inc"
}
#endif
'''
for n in ('hd2gl_check', 'hd2gl_program', 'hd2gl_pm4'):
    new[A + n + '.inc'] = open(G + 'kernel\\' + n + '.c', encoding='utf-8', newline='').read()
new[A + 'hd2gl_abi.h'] = open(G + 'include\\hd2gl_abi.h', encoding='utf-8', newline='').read()
for n in ('hd2gl_check.h', 'hd2gl_pm4.h'):
    new[A + n] = open(G + 'kernel\\' + n, encoding='utf-8', newline='').read().replace('../include/', '')
F = W + r'\xnu-hd2\xnu\iokit\conf\files.arm'
line = 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoGPU.cpp'
t = load(F)
full = [l for l in t.splitlines(True) if l.startswith(line)]
if len(full) != 1:
    sys.exit('files.arm')
new[F] = t.replace(full[0], full[0] + full[0].replace('IOS6LeoGPU.cpp', 'IOS6LeoGL.cpp'))

if __name__ == '__main__':
    if sys.argv[1:2] == ['write']:
        if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
            sys.exit('BUILD.lock is there: nothing written (its owner: write my-lock)')
        for p, t in new.items():
            open(p, 'w', encoding='utf-8', newline='').write(t)
            print('written', os.path.basename(p))
    else:
        print('all places found; %d files would change' % len(new))
