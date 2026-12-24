"""test.py [SECONDS]   PC test of "fps async 0|1|2" on the real code (out\\tree of check.py) with an invented panel and scaler.
The panel reads an address at the start of every 16.7 ms refresh, as in the HTC source; "late" lets it miss an address written shortly
before (that is the suspicion about the flicker, not something measured). Every picture has a number. Counted: scaler writing into the
output that is being read, pictures never seen, wrong order. Then a scaler that hangs, a panel without done, and changing the mode."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
H = os.path.dirname(os.path.abspath(__file__))
T, out = H + r'\out\tree', H + r'\out'
A = T + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
P = os.path.dirname(H) + r'\xnu-hd2\xnu\pexpert\arm'
MSYS = r'E:\Tools\msys64\ucrt64\bin'


def read(p):
    return open(p, encoding='utf-8', errors='replace').read().replace('\r\n', '\n')


def cut(text, a, b):
    i = text.index(a)
    return text[i:text.index(b, i)]


pe = read(T + r'\pexpert\arm\pe_qsd8250_leo.c')
ppp = read(A + r'\IOS6LeoPPP.cpp')
show = read(A + r'\IOS7LeoDisplay.cpp')
panel = (cut(pe, 'static volatile uint32_t *leo_pixels;', 'static unsigned int leo_stage;') + 'static volatile unsigned int leo_fatal_active;\n'
         + 'static void leo_sync(void){}\n' + cut(pe, 'static int leo_ack_refresh(void)', 'static void leo_refresh(void)')
         + cut(pe, 'static int leo_bind_scanout(', 'void ios7leo_mdp_observe(')
         + cut(pe, 'static uint32_t leo_ppp_read(', 'int ios7leo_display_present(const uint8_t'))
panel = panel.replace('#include "leo_show3_watch.h"', '#include "%s"' % (H + r'\leo_show3_watch.h').replace('\\', '/'))
panel = panel.replace('#include "leo_show3_panel.h"', '#include "%s"' % (H + r'\leo_show3_panel.h').replace('\\', '/'))
panel = panel.replace('static vm_offset_t leo_mdp;', 'static int leo_mdp=1;')
scaler = ppp[ppp.index('/* Both descriptors retained'):ppp.rindex('#endif')]
scaler = scaler.replace(cut(scaler, 'static bool allocate_dma(', '/* Reserve before publishing'), 'static bool allocate_dma(IOBufferMemoryDescriptor **,uint8_t **,uint32_t *,uint32_t,bool);\n')
scaler = re.sub(r'\bstage(\[| ?=|\)|&&|,\*scratch|;)', r'stageM\1', scaler).replace('!stage|', '!stageM|').replace('&stage,', '&stageM,')
scaler = re.sub(r'\bstate\b', 'pppState', scaler)
sur = cut(show, 'struct IOS7LabOffscreenSurface {', 'static uint32_t nextOffscreenSurfaceID') + 'static uint32_t offscreenHeapBytes,offscreenWrappedBytes;\n'
body = cut(show, '/* ---- Asynchronous present + frame statistics', 'static IOReturn ios7lab_wait_owned_scanout(')
body = body.replace('#include "IOS6LeoBackgroundThread.h"\n', '').replace('#include "IOS6LeoShow3.h"', '#include "%s"' % (H + r'\IOS6LeoShow3.h').replace('\\', '/'))

SRC = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <map>
#include <thread>
#include <mutex>
#include <condition_variable>
#define NOMINMAX
#include <windows.h>
#define CHECK(x) do{if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);fflush(stdout);_exit(1);}}while(0)
typedef int boolean_t,IOReturn,kern_return_t,wait_result_t;typedef void *thread_t;typedef uintptr_t vm_offset_t;typedef uint64_t IOByteCount;
#undef FALSE
#undef TRUE
#undef THREAD_NULL
#define FALSE 0
#define TRUE 1
#define THREAD_NULL ((thread_t)0)
#define THREAD_UNINT 0
#define KERN_SUCCESS 0
#define kIOReturnSuccess 0
#define kIOReturnNotReady 1
#define kIOReturnNotFound 2
#define kIOReturnNoResources 3
#define kIOReturnIOError 4
#define kIODirectionInOut 3
#define bzero(p,n) memset((void*)(p),0,(n))
#define bcopy(a,b,n) memcpy(b,a,n)
typedef uint64_t AbsoluteTime;
/* time */
static uint64_t mach_absolute_time(){static LARGE_INTEGER f;if(!f.QuadPart)QueryPerformanceFrequency(&f);LARGE_INTEGER c;QueryPerformanceCounter(&c);return (uint64_t)((double)c.QuadPart*1e9/(double)f.QuadPart);}
static void absolutetime_to_nanoseconds(uint64_t a,uint64_t *n){*n=a;}
static void nanoseconds_to_absolutetime(uint64_t a,uint64_t *n){*n=a;}
static void IOSleep(unsigned ms){Sleep(ms);}
#define IOLog(...) do{if(getenv("SHOW3_LOG")){printf(__VA_ARGS__);fflush(stdout);}}while(0)
/* one processor: interrupts masked = nobody else */
static std::recursive_mutex cpu;static thread_local int depth;
static boolean_t ml_set_interrupts_enabled(boolean_t on){boolean_t was=!depth;if(!on){if(!depth){cpu.lock();depth=1;}}else if(depth){depth=0;cpu.unlock();}return was;}
static boolean_t ml_get_interrupts_enabled(){return !depth;}
struct IOLock{std::mutex m;std::condition_variable_any c;};
static IOLock *IOLockAlloc(){return new IOLock;}
static void IOLockLock(IOLock *l){l->m.lock();}
static void IOLockUnlock(IOLock *l){l->m.unlock();}
static void IOLockSleep(IOLock *l,volatile const void *,int){l->c.wait(l->m);}                 /* wakes too often: allowed */
static void IOLockWakeup(IOLock *l,volatile const void *,bool){l->c.notify_all();}
static kern_return_t kernel_thread_start_priority(void (*f)(void*,wait_result_t),void *a,int,thread_t *t){std::thread(f,a,0).detach();*t=0;return 0;}
static void thread_deallocate(thread_t){}
static int show3Arg=1;
static bool PE_parse_boot_argn(const char *n,void *v,int){if(!strcmp(n,"leo_show3")){*(int*)v=show3Arg;return true;}return false;}
static uint64_t sane_size=442ULL<<20;static unsigned vm_page_free_count=60000,vm_page_free_reserved=100,vm_page_free_target=2000;
static void clean_dcache_region(vm_offset_t,unsigned){}
static int switch_to_serial_console(){return 0;}
struct IOMemoryDescriptor{void complete(int){}void release(){}};
struct IOBufferMemoryDescriptor:IOMemoryDescriptor{uint8_t *p;void release();};
struct IOMemoryMap{uint8_t *p;uintptr_t getAddress(){return (uintptr_t)p;}void release(){}};
/* ---------------- invented hardware ---------------- */
static std::recursive_mutex hw;
static std::map<uint32_t,uint8_t*> memoryAt;
static std::map<uint32_t,uint32_t> reg;
static uint32_t status;
static const uint64_t PERIOD=16667000ULL;
static uint64_t frame0,frameNo,lateNs,scaleNs=6400000ULL,underEvery;
static bool frameStarted,panelStops,scalerStops;
static uint32_t scanned;                       /* address being read */
struct Write{uint64_t t;uint32_t a;};static std::vector<Write> writes;
static bool busy;static uint64_t busyFrom,busyTo;static uint32_t busySrc,busyDst,busyRoi,busyPack;
static uint32_t torn,lost,order,seenPictures,lastSeen;static bool watchPictures;
static uint32_t word_at(uint32_t a){uint32_t v=0;if(memoryAt.count(a))memcpy(&v,memoryAt[a],4);return v;}
static void finish_scale(){
 uint8_t *s=memoryAt[busySrc],*d=memoryAt[busyDst];
 if(busyRoi==(16U<<16|16U))for(int i=0;i<256;i++){uint8_t *q=s+i*4;uint8_t b=q[0],g=q[1],r=q[2],a=q[3];if(busyPack==0x03010002U){r=q[0];b=q[2];}
  uint32_t v=(uint32_t)a<<24|(uint32_t)r<<16|(uint32_t)g<<8|b;memcpy(d+i*4,&v,4);}
 else {memcpy(d,s,4);CHECK(!memcmp(s,s+614396,4));}
 busy=false;status|=1;
}
static void advance(){
 uint64_t now=mach_absolute_time();
 if(!frame0){frame0=now;return;}
 for(;;){
  uint64_t start=frame0+frameNo*PERIOD,done=start+PERIOD*92/100,next=!frameStarted?start:done;
  if(busy&&busyTo<=next&&busyTo<=now&&!scalerStops){finish_scale();continue;}
  if(next>now)return;
  if(!frameStarted){
   for(auto &w:writes)if(w.t+lateNs<=start)scanned=w.a;
   while(writes.size()>1&&writes[1].t+lateNs<=start)writes.erase(writes.begin());
   if(busy&&busyDst==scanned&&busyRoi!=(16U<<16|16U))++torn;
   uint32_t v=word_at(scanned);
   if(watchPictures&&v!=lastSeen){if(v<lastSeen)++order;else if(v>lastSeen+1&&lastSeen)lost+=v-lastSeen-1;lastSeen=v;++seenPictures;}
   if(!panelStops)status|=1U<<15;
   if(underEvery&&frameNo%underEvery==0)status|=1U<<16;
   frameStarted=true;
  }else{if(!panelStops)status|=1U<<14;frameStarted=false;++frameNo;}
 }
}
static unsigned leo_read(unsigned o){std::lock_guard<std::recursive_mutex> g(hw);advance();return o==0x24?status:reg[o];}
static void leo_write(unsigned o,unsigned v){
 std::lock_guard<std::recursive_mutex> g(hw);advance();reg[o]=v;
 if(o==0x28)status&=~v;
 if(o==0x90008)writes.push_back({mach_absolute_time(),v});
 if(o==0x30){busy=true;busyFrom=mach_absolute_time();busyTo=busyFrom+scaleNs;busySrc=reg[0x1010c];busyDst=reg[0x10168];busyRoi=reg[0x10164];busyPack=reg[0x10128];
  if(frameStarted&&busyDst==scanned&&busyRoi!=(16U<<16|16U))++torn;}
}
void IOBufferMemoryDescriptor::release(){}
extern "C" {void ios6leo_display_pause(void);uint32_t ios6leo_ppp_scanout_address(const uint8_t *);
int ios7leo_display_present_with_source_release(const uint8_t*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint64_t*,void(*)(void*),void*);}
#include "leo_frame_profile.h"
#include "IOS7LeoMDPFault.h"
#include "leo_scanout.h"
#include "leo_framebuffer.h"
extern "C" void leo_scanout_fast_expand_row(volatile uint32_t *o,const uint8_t *p,uint32_t w,uint32_t f){leo_scanout_expand_row(o,p,w,f);}
extern "C" void leo_scanout_fast_copy_row(volatile uint32_t *o,const volatile uint32_t *p){for(int i=0;i<480;i++)o[i]=p[i];}
#include "TREE/leo_mdp_ppp.h"
static struct{struct{uint32_t v_width,v_height,v_rowBytes,v_depth;}video;}PE_state={{480,800,1920,32}};
extern "C" {
PANEL
}
SCALER
static uint32_t nextPa=0x14000000U;static int failAllocations;
static bool allocate_dma(IOBufferMemoryDescriptor **m,uint8_t **va,uint32_t *pa,uint32_t size,bool){
 if(failAllocations&&!--failAllocations)return false;
 *m=new IOBufferMemoryDescriptor;(*m)->p=*va=(uint8_t*)calloc(1,size);*pa=nextPa;nextPa+=0x200000U;std::lock_guard<std::recursive_mutex> g(hw);memoryAt[*pa]=*va;return true;}
static IOLock *primaryLock,*presentationLock;static bool scanoutInFlight;static uint32_t primaryBytes=614400;static IOMemoryMap *primaryKernelPixels;
static uint64_t scanoutSequence;static uint32_t leoWidth=320,leoHeight=480,leoRow=1280;static const uint32_t primarySurfaceID=1;static uint32_t activeScanoutSurfaceID=1;
enum{IOS7LAB_MAX_OFFSCREEN=256};
SURFACES
static uint32_t surfaceWaitRule,surfaceRow;
BODY
/* ---------------- test ---------------- */
static uint32_t number;static uint8_t *surface;
static void picture(){++number;for(int i=0;i<614400;i+=614396)memcpy(surface+i,&number,4);CHECK(!ios7lab_present_owned_scanout(1));
 memset(surface,0xee,4);memset(surface+614396,0xee,4);}                                   /* iOS draws into it again at once */
static void idle(){int n=0;while(asyncBusy){IOSleep(1);CHECK(++n<3000);}}
static void calm(){idle();IOSleep(60);std::lock_guard<std::recursive_mutex> g(hw);advance();}
static void run(int mode,double drawMs,uint64_t late,double seconds,bool mustBeWhole){
 calm();CHECK(!ios6leo_async_present(mode));
 picture();picture();calm();
 {std::lock_guard<std::recursive_mutex> g(hw);lateNs=late;torn=lost=order=seenPictures=0;lastSeen=number;watchPictures=true;}
 uint32_t before=number;uint64_t begin=mach_absolute_time();unsigned r=7;
 while(mach_absolute_time()-begin<seconds*1e9){
  uint64_t t=mach_absolute_time();r=r*1103515245U+12345U;double wait=drawMs*(0.6+0.8*((r>>16)&255)/255.0);
  while(mach_absolute_time()-t<wait*1e6)IOSleep(1);
  picture();}
 double took=(double)(mach_absolute_time()-begin)/1e6;calm();
 std::lock_guard<std::recursive_mutex> g(hw);watchPictures=false;lateNs=0;uint32_t n=number-before;
 printf("mode %d, drawing about %4.1f ms, address late %.1f ms: %4u pictures, %.1f ms each | written while read %u, not seen %u, wrong order %u\n",mode,drawMs,late/1e6,n,took/n,torn,lost,order);fflush(stdout);
 CHECK(lastSeen==number);CHECK(!order);
 if(mustBeWhole){CHECK(!torn);CHECK(late?lost<5:!lost);}                      /* late: a kick just before a start may be missed once */
 CHECK(!asyncDegraded);
}
int main(int argc,char **argv){
 timeBeginPeriod(1);double s=atof(argv[1]);bool small=argc>2;
 leo_pixels=(volatile uint32_t*)calloc(1,1536000);leo_bgra_active=1;leo_fb_physical=0x03800000U;memoryAt[leo_fb_physical]=(uint8_t*)leo_pixels;
 reg[0x90000]=LEO_FB_CONFIG;reg[0x90004]=(800U<<16)|480U;reg[0x90008]=leo_fb_physical;reg[0x9000c]=LEO_FB_ROW;scanned=leo_fb_physical;
 primaryLock=IOLockAlloc();presentationLock=IOLockAlloc();primaryKernelPixels=new IOMemoryMap;surface=primaryKernelPixels->p=(uint8_t*)calloc(1,614400);
 CHECK(ios6leo_ppp_prepare());
 if(small){                                                            /* no memory, first or second buffer; and no boot argument */
  uint32_t o[18];
  if(argv[2][0]=='0')show3Arg=0;else failAllocations=argv[2][0]-'0';
  ios7lab_show3_init();ios7lab_async_present_init();CHECK(!leo_watch&&!show3Reserved&&!ios6leo_show3_stats(o));
  picture();CHECK(ios6leo_async_present(2)==-3);CHECK(!asyncEnabled);picture();CHECK(!ios6leo_async_present(1));picture();CHECK(ios6leo_async_present(2)==-3&&asyncMode==1);picture();calm();
  for(unsigned i=0;i<WATCH_END;i++)CHECK(!leo_watch_n[i]);
  printf("without the buffers (%s): modes 0 and 1 as before, 2 refused\n",argv[2]);fflush(stdout);_exit(0);
 }
 ios7lab_show3_init();ios7lab_async_present_init();CHECK(show3Reserved&&!asyncEnabled);
 for(double draw:{5.0,14.0,26.0})for(int mode=0;mode<3;mode++)run(mode,draw,0,s,true);
 for(double draw:{5.0,14.0,26.0})for(int mode=1;mode<3;mode++)run(mode,draw,3000000ULL,s,mode==2);
 /* scaler stops, comes back; then the panel gives no done for a while */
 for(int what=0;what<4;what++){
  calm();CHECK(!ios6leo_async_present(2));picture();calm();uint32_t rescued=show3Recovered;
  {std::lock_guard<std::recursive_mutex> g(hw);advance();(what&1?panelStops:scalerStops)=true;}
  std::thread back([&]{for(int n=0;n<3000&&show3Recovered==rescued;n++)IOSleep(1);std::lock_guard<std::recursive_mutex> g(hw);advance();panelStops=scalerStops=false;});
  for(int i=0;i<(what<2?6:1);i++)picture();
  back.join();idle();for(int i=0;i<6;i++)picture();calm();
  CHECK(show3Recovered>rescued);CHECK(!asyncDegraded);CHECK(!leo_graphics_faulted);
  {std::lock_guard<std::recursive_mutex> g(hw);CHECK(word_at(scanned)==number);}
  printf("%s gone for 100 ms%s: rescued, last picture on the panel, mode 2 goes on\n",what&1?"done of the panel":"scaler",what<2?"":", a single picture");fflush(stdout);
 }
 /* a surface that does not fit the buffer; light; modes changed while pictures come */
 bool stop=false;std::thread sw([&]{for(int i=0;!stop;i++){CHECK(!ios6leo_async_present(i%3));ios6leo_show3_settle();IOSleep(23);}});
 uint32_t fail=fpsStats[14];
 for(int i=0;i<150;i++){picture();IOSleep(3);if(i%50==20)CHECK(ios7lab_present_owned_scanout(77)==kIOReturnNotFound);}
 stop=true;sw.join();calm();
 {std::lock_guard<std::recursive_mutex> g(hw);CHECK(word_at(scanned)==number);}
 CHECK(fpsStats[14]==fail+3);CHECK(!scanoutInFlight&&!asyncBusy);CHECK(ios7leo_display_completed(scanoutSequence));
 CHECK(!ios6leo_async_present(2));picture();{std::lock_guard<std::recursive_mutex> g(hw);underEvery=2;}
 uint32_t show=asyncShown;picture();ios6leo_show3_settle();CHECK((int32_t)(asyncShown-show)>0);
 for(int i=0;i<30;i++)picture();calm();
 uint32_t o[18];CHECK(ios6leo_show3_stats(o));CHECK(o[WATCH_UNDER]+o[WATCH_UNDER_BETWEEN]>5&&o[WATCH_STARTS]>20);
 printf("modes changed while pictures come, unknown surface, light, underflow counter: OK\ncounters:");for(int i=0;i<18;i++)printf(" %u",o[i]);printf("\nALL OK\n");fflush(stdout);_exit(0);
}
'''
for name, part in (('PANEL', panel), ('SCALER', scaler), ('SURFACES', sur), ('BODY', body)):
    SRC = re.sub(r'^%s$' % name, lambda m: part, SRC, count=1, flags=re.M)
SRC = SRC.replace('TREE/leo_mdp_ppp.h', (T + r'\pexpert\arm\leo_mdp_ppp.h').replace('\\', '/'))
with open(out + r'\test.cpp', 'w', encoding='utf-8', newline='\n') as f:
    f.write(SRC)
env = dict(os.environ, PATH=MSYS + ';' + os.environ['PATH'])
r = subprocess.run([MSYS + r'\g++.exe', '-std=gnu++14', '-O1', '-w', '-fpermissive', '-I' + P, out + r'\test.cpp', '-o', out + r'\test.exe', '-lwinmm', '-static'],
                   capture_output=True, text=True, env=env, creationflags=0x40 | 0x08000000)
if r.returncode:
    sys.exit(r.stderr[:5000])
for extra in (['0'], ['1'], ['2'], []):
    r = subprocess.run([out + r'\test.exe', sys.argv[1] if len(sys.argv) > 1 else '3'] + extra, capture_output=True, text=True, env=env, creationflags=0x08000000, timeout=170)
    print(r.stdout[-4000:], end='')
    if r.returncode:
        sys.exit('TEST FAILED %d %s' % (r.returncode, r.stderr[-500:]))
