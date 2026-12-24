"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   "fps async 2": two staging buffers, three outputs, panel counters.
Goes on a tree with fps-switch\\apply.py (B8). Off by default twice:
  boot argument leo_show3=1  reserves 2,150,400 bytes at the start and switches the counters on; no memory = one log line, all as before
  serial "fps async 2"       uses it, until the next start or "fps async 0|1"; without the memory it answers result=-3 and changes nothing
Without leo_show3=1 nothing new is read, written or reserved. The key 7 of kern.leohd2 stays 0 or 1.
With leo_show3=1 "fps" prints the counters in every mode, and the light waits for the picture at screen on (modes 1 and 2 only).
IOS6LeoUSBSerial.cpp is changed in work\\usb-serial, kbuild.ps1 copies it. Three headers are added."""
import os
import sys

H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
PE, PPP, SHOW, LIGHT = X + r'\pexpert\arm\pe_qsd8250_leo.c', A + r'\IOS6LeoPPP.cpp', A + r'\IOS7LeoDisplay.cpp', A + r'\IOS7LeoBacklight.cpp'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
NEW = {X + r'\pexpert\arm\leo_show3_watch.h': 'leo_show3_watch.h', X + r'\pexpert\arm\leo_show3_panel.h': 'leo_show3_panel.h',
       A + r'\IOS6LeoShow3.h': 'IOS6LeoShow3.h'}
EDITS = [
    # panel
    (PE, 'static void leo_mdp_inc(volatile uint32_t *value)\n', '#include "leo_show3_watch.h"\nstatic void leo_mdp_inc(volatile uint32_t *value)\n'),
    (PE, '''  leo_sync();unsigned int status=leo_read(0x24);leo_sync();
  if(status&(1U<<14)){
   if(!leo_dma_ok()){leo_graphics_faulted=1;result=-8;}
''', '''  leo_sync();unsigned int status=leo_read(0x24);leo_sync();
  leo_watch_status(status,1);
  if(status&(1U<<14)){
   if(!leo_dma_ok()){leo_graphics_faulted=1;result=-8;}
'''),
    (PE, '     leo_refresh_pending=0;\n     ++leo_graphics_sequence;', '     leo_watch_done(1);\n     leo_refresh_pending=0;\n     ++leo_graphics_sequence;'),
    (PE, ' leo_write(0x44,0U);leo_sync();leo_refresh_pending=1;\n ++leo_obs_graphics_kicks;\n',
     ' leo_write(0x44,0U);leo_sync();leo_refresh_pending=1;\n if(leo_watch)leo_watch_kicked(direct?ios6leo_ppp_output_index(ppp_pixels):-1);\n ++leo_obs_graphics_kicks;\n'),
    (PE, 'int ios7leo_display_present(const uint8_t *pixels,uint32_t bytes,uint32_t row,\n',
     '#include "leo_show3_panel.h"\nint ios7leo_display_present(const uint8_t *pixels,uint32_t bytes,uint32_t row,\n'),
    (X + r'\pexpert\arm\leo_mdp_ppp.h', 'const uint8_t *ios6leo_ppp_stage_copy(const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);\n',
     '''const uint8_t *ios6leo_ppp_stage_copy(const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
/* "fps async 2", only after ios6leo_ppp_prepare3() returned 1. The callers know which buffers are free. */
int ios6leo_ppp_prepare3(void);
int ios6leo_ppp_show3(void);
int ios6leo_ppp_output_index(const uint8_t *);
const uint8_t *ios6leo_ppp_stage_slot(unsigned);
const uint8_t *ios6leo_ppp_stage_copy3(unsigned,const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
int ios6leo_ppp_scale3(unsigned,unsigned,uint32_t,const LeoPPPIO *,const uint8_t **);
'''),
    # scaler
    (PPP, 'static IOBufferMemoryDescriptor *stage,*scratch[2];\nstatic uint8_t *stageVA,*scratchVA[2];\nstatic uint32_t stagePA,scratchPA[2];\n',
     'static IOBufferMemoryDescriptor *stage,*scratch[3];                      /* scratch[2], stage2: only with leo_show3=1 */\n'
     'static uint8_t *stageVA,*scratchVA[3];\nstatic uint32_t stagePA,scratchPA[3];\n'
     'static IOBufferMemoryDescriptor *stage2;static uint8_t *stage2VA;static uint32_t stage2PA;\n'),
    (PPP, 'static void ppp_pause(void *){IOSleep(1);}\n', '''/* leo_show3=1: one more staging buffer and one more output. Without the memory everything stays as it is. */
extern "C" int ios6leo_ppp_prepare3(void)
{
 int want=0;(void)PE_parse_boot_argn("leo_show3",&want,sizeof(want));
 if(want!=1)return 0;
 if(stage2)return 1;
 if(!stage||!scratch[0]||!scratch[1]||state.quarantined)return 0;
 uint64_t reserve=(sane_size>>14)+(uint64_t)vm_page_free_reserved+vm_page_free_target;
 if((uint64_t)vm_page_free_count<reserve+(614400+1536000)/4096||!allocate_dma(&scratch[2],&scratchVA[2],&scratchPA[2],1536000,true)||!allocate_dma(&stage2,&stage2VA,&stage2PA,614400,false)){
  if(scratch[2])scratch[2]->release();
  scratch[2]=0;scratchVA[2]=0;scratchPA[2]=0;
  IOLog("IOS6LEO three outputs: no memory for them, two as before\\n");return 0;
 }
 IOLog("IOS6LEO three outputs reserved: stage=%x output=%x, used after fps async 2\\n",stage2PA,scratchPA[2]);
 return 1;
}
extern "C" int ios6leo_ppp_show3(void){return stage2&&attempted&&validated&&!state.quarantined;}
extern "C" int ios6leo_ppp_output_index(const uint8_t *p){for(int i=0;i<3;i++)if(p&&p==scratchVA[i])return i;return -1;}
extern "C" const uint8_t *ios6leo_ppp_stage_slot(unsigned slot){return slot==0?stageVA:slot==1?stage2VA:0;}
extern "C" const uint8_t *ios6leo_ppp_stage_copy3(unsigned slot,const uint8_t *pixels,uint32_t bytes,uint32_t row,uint32_t format,uint32_t width,uint32_t height)
{
 uint8_t *to=slot?stage2VA:stageVA;
 if(!ios6leo_ppp_show3()||slot>1U)return 0;
 if(!pixels||width!=320||height!=480||row<1280||row>16384||(row&3U)||(uint64_t)479*row+1280>bytes||!(format==0x42475241U||format==0x52474241U))return 0;
 if(row==1280)memcpy(to,pixels,614400);
 else for(unsigned y=0;y<480;y++)memcpy(to+y*1280,pixels+(uint64_t)y*row,1280);
 return to;
}
static void ppp_pause(void *){IOSleep(1);}
'''),
    (PPP, 'extern "C" int ios6leo_ppp_blit(const uint8_t *pixels,uint32_t bytes,', '''/* The staged picture into an output the panel does not read. io->pause stays the caller's. */
extern "C" int ios6leo_ppp_scale3(unsigned slot,unsigned out,uint32_t format,const LeoPPPIO *io,const uint8_t **output)
{
 for(unsigned i=0;i<3;i++)lastTiming[i]=0;
 if(!ios6leo_ppp_show3()||state.pending||slot>1U||out>2U||out==lastOutput||!io||!io->pause||!output||!ml_get_interrupts_enabled())return 0;
 LeoPPPIO effective=*io;effective.fir_valid=firOnce?&firValid:0;io=&effective;
 uint64_t t1=io->now_ns(io->context);
 clean_dcache_region((vm_offset_t)(slot?stage2VA:stageVA),614400);io->fence(io->context);
 uint64_t t2=io->now_ns(io->context);lastTiming[1]=t2-t1;
 LeoPPPJob job;
 if(!leo_ppp_job(&job,slot?stage2PA:stagePA,614400,scratchPA[out],1536000,320,480,480,800,format)||!leo_ppp_run(&state,io,&job)){
  state.quarantined=1;IOLog("IOS6LEO PPP failed/pending=%u with three outputs\\n",state.pending);return 0;
 }
 lastTiming[2]=io->now_ns(io->context)-t2;lastOutput=out;nextOutput=out?0U:1U;
 *output=scratchVA[out];return 1;
}
extern "C" int ios6leo_ppp_blit(const uint8_t *pixels,uint32_t bytes,'''),
    # iOS side
    (SHOW, 'static bool asyncEnabled;\n', 'static bool asyncEnabled;\nstatic int asyncMode;                            /* 0, 1 = one staging buffer, 2 = IOS6LeoShow3.h; changed under presentationLock, nothing on its way */\nstatic volatile uint32_t asyncGiven,asyncShown;  /* pictures handed over / on the panel or given up; written under asyncLock */\n'),
    (SHOW, '        while(!asyncBusy)IOLockSleep(asyncLock,&asyncPixels,THREAD_UNINT);\n', '        while(!asyncBusy||asyncMode!=1)IOLockSleep(asyncLock,&asyncPixels,THREAD_UNINT);\n'),
    (SHOW, '        if(!ok)asyncDegraded=true;\n        asyncBusy=false;\n', '        if(!ok)asyncDegraded=true;\n        asyncBusy=false;++asyncShown;\n'),
    (SHOW, 'static void ios7lab_async_present_init(void)\n', '#include "IOS6LeoShow3.h"\nstatic void ios7lab_async_present_init(void)\n'),
    (SHOW, '    asyncWorker=true;asyncEnabled=true;\n', '    asyncWorker=true;asyncEnabled=true;asyncMode=1;\n'),
    (SHOW, '/* Serial command "fps async 0|1" and kern.leohd2 key 7;', '/* Serial command "fps async 0|1|2" and kern.leohd2 key 7 (0|1);'),
    (SHOW, ' 0 = done */\n', ' 0 = done, -3 = no buffers for 2 */\n'),
    (SHOW, '    if(!presentationLock||!primaryLock||leoWidth!=320U)return -1;\n    IOLockLock(presentationLock); /* two callers: never a second worker */\n    if(on&&!asyncWorker){\n',
     '''    if(!presentationLock||!primaryLock||leoWidth!=320U)return -1;
    if(on==2&&!show3Reserved)return -3;
    IOLockLock(presentationLock); /* two callers: never a second worker */
    if(on==2&&!show3Worker){
        if(!asyncLock)asyncLock=IOLockAlloc();
        thread_t thread=THREAD_NULL;
        if(!asyncLock||kernel_thread_start_priority(ios7lab_show3_thread,0,81,&thread)!=KERN_SUCCESS){IOLockUnlock(presentationLock);return -2;}
        thread_deallocate(thread);
        show3Worker=true;
    }
    if(on&&on!=2&&!asyncWorker){
'''),
    (SHOW, '    if(!asyncWorker){IOLockUnlock(presentationLock);return 0;}\n', '    if(!asyncWorker&&!show3Worker){IOLockUnlock(presentationLock);return 0;}\n'),
    (SHOW, '    asyncDegraded=false;\n    IOLockUnlock(asyncLock);\n    asyncEnabled=on!=0;\n', '    asyncDegraded=false;asyncMode=on==2?2:on?1:0;\n    IOLockUnlock(asyncLock);\n    asyncEnabled=on!=0;\n'),
    (SHOW, 'static IOReturn ios7lab_present_owned_scanout(uint32_t id,bool again=false)\n{\n',
     '/* *plain set by the caller: the ordinary way, whatever "fps async" says. Set here: the buffer could not be filled, call again so. */\n'
     'static IOReturn ios7lab_present_one(uint32_t id,bool again,bool *plain)\n{\n'),
    (SHOW, '    bool tryAsync=false,staged=false;const uint8_t *stagedPixels=0;uint32_t stagedFormat=0;\n',
     '    bool tryAsync=false,staged=false,retry=false;const uint8_t *stagedPixels=0;uint32_t stagedFormat=0;int slot=-1;\n'),
    (SHOW, '''        if(asyncBusy){++fpsStats[13];while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);}
        tryAsync=!asyncDegraded;
''', '''        if(asyncMode==2&&!*plain)slot=ios7lab_show3_slot();
        if(slot<0){
            if(asyncBusy){++fpsStats[13];while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);}
            tryAsync=!asyncDegraded&&asyncMode==1;
        }
'''),
    (SHOW, '    if(bytes && tryAsync && (stagedPixels=', '''    if(slot>=0){
        if(bytes&&ios6leo_ppp_stage_copy3((unsigned)slot,bytes,length,row,format,leoWidth,leoHeight)){
            staged=true;stagedFormat=format;scanoutInFlight=true;result=kIOReturnSuccess;
        }else if(bytes){retry=true;result=kIOReturnNotReady;}
    }else if(bytes && tryAsync && (stagedPixels='''),
    (SHOW, '    if(asyncEnabled){\n        IOLockLock(asyncLock);\n        if(staged){asyncPixels=stagedPixels;asyncFormat=stagedFormat;asyncBeginAbs=callBegin;asyncBusy=true;',
     '    if(slot>=0)ios7lab_show3_give(slot,staged,stagedFormat,callBegin);\n    else if(asyncEnabled){\n        IOLockLock(asyncLock);\n        if(staged){asyncPixels=stagedPixels;asyncFormat=stagedFormat;asyncBeginAbs=callBegin;asyncBusy=true;++asyncGiven;'),
    (SHOW, '    ios7lab_fps_submit(callBegin,mach_absolute_time(),result==kIOReturnSuccess,staged);\n', '    if(!retry)ios7lab_fps_submit(callBegin,mach_absolute_time(),result==kIOReturnSuccess,staged);\n    *plain=retry;\n'),
    (SHOW, 'static IOReturn ios7lab_wait_owned_scanout(uint32_t id,unsigned maximumPolls=100)\n', '''static IOReturn ios7lab_present_owned_scanout(uint32_t id,bool again=false)
{
    bool plain=false;
    IOReturn result=ios7lab_present_one(id,again,&plain);
    if(plain)result=ios7lab_present_one(id,again,&plain);
    return result;
}
static IOReturn ios7lab_wait_owned_scanout(uint32_t id,unsigned maximumPolls=100)
'''),
    (SHOW, '    ios7lab_async_present_init();\n', '    ios7lab_show3_init(); /* nothing without leo_show3=1 */\n    ios7lab_async_present_init();\n'),
    # light
    (LIGHT, 'extern "C" void ios6leo_sb_awake(void);', 'extern "C" void ios6leo_show3_settle(void); /* IOS6LeoShow3.h: returns at once without leo_show3=1 */\nextern "C" void ios6leo_sb_awake(void);'),
    (LIGHT, '        ios6leo_ot_ask(0);if(requestedValue)ios6leo_sb_awake();\n', '        ios6leo_ot_ask(0);if(requestedValue)ios6leo_sb_awake();\n        if(requestedValue&&!appliedLevel)ios6leo_show3_settle();\n'),
    (LIGHT, ' /* full clock before the first picture */\n', ' /* full clock before the first picture */\n    if(state)ios6leo_show3_settle();\n'),
    # serial
    (SER, 'int ios6leo_async_present(int on);\n', 'int ios6leo_async_present(int on);\nint ios6leo_show3_stats(uint32_t out[18]);\n'),
    (SER, '''   if(*mode=='0'||*mode=='1')usb_printf("fps async %c result=%d\\n",*mode,ios6leo_async_present(*mode=='1'));
   else usb_printf("usage: fps async 0|1\\n");
''', '''   if(*mode>='0'&&*mode<='2')usb_printf("fps async %c result=%d\\n",*mode,ios6leo_async_present(*mode-'0'));
   else usb_printf("usage: fps async 0|1|2 (2 needs leo_show3=1)\\n");
'''),
    (SER, '''  usb_printf("present  <=10ms %u <=17 %u <=34 %u >34 %u longest=%u us swapend-longest=%u us\\n",b[7],b[8],b[9],b[10],b[11],b[12]);
''', '''  usb_printf("present  <=10ms %u <=17 %u <=34 %u >34 %u longest=%u us swapend-longest=%u us\\n",b[7],b[8],b[9],b[10],b[11],b[12]);
  uint32_t s[18];
  if(ios6leo_show3_stats(s)){
   usb_printf("panel: mode %u, done after the kick <=1ms %u <=3 %u <=8 %u <=17 %u later %u\\n",s[14],s[0],s[1],s[2],s[3],s[4]);
   usb_printf("panel: done first %u, frame start first %u, both in one look %u, frame starts %u, UNDERFLOW %u + %u between\\n",s[5],s[6],s[7],s[8],s[9],s[10]);
   usb_printf("panel: second done %u, waits for a free output %u longest %u us, rescued %u, light waited %u longest %u us\\n",s[11],s[12],s[13],s[15],s[16],s[17]);
  }
'''),
]


def build(undo=False, start=None):
    text = dict(start or {})
    for f in dict.fromkeys(e[0] for e in EDITS):
        if f not in text:
            with open(f, 'rb') as i:
                text[f] = i.read()
    for f, a, b in (reversed(EDITS) if undo else EDITS):
        if undo:
            a, b = b, a
        a, b = a.encode(), b.encode()
        ends = [e for e in (b'\r\n', b'\n') if a.replace(b'\n', e) in text[f]]
        if not ends:
            sys.exit('NOTHING WRITTEN: not in %s: %r' % (f, a[:90]))
        end = ends[0]
        if b'\n' not in a:                                                        # one piece of a line: the end of that line counts
            at = text[f].index(b'\n', text[f].index(a))
            end = b'\r\n' if text[f][at - 1:at] == b'\r' else b'\n'
        a, b = a.replace(b'\n', end), b.replace(b'\n', end)
        if text[f].count(a) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(a), f, a[:90]))
        text[f] = text[f].replace(a, b)
    return text


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    with open(SHOW, 'rb') as i:
        there = b'IOS6LeoShow3.h' in i.read()
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if mode != 'undo':
        for f, name in NEW.items():
            with open(os.path.join(H, name), 'rb') as i:
                text[f] = i.read()
    if mode == 'out':
        os.makedirs(sys.argv[2], exist_ok=True)
        text = {os.path.join(sys.argv[2], os.path.basename(f)): t for f, t in text.items()}
    elif os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    if mode == 'undo':
        for f in NEW:
            os.remove(f)
    print({'write': 'WRITTEN', 'undo': 'UNDONE', 'out': 'copy written'}[mode])


if __name__ == '__main__':
    main()
