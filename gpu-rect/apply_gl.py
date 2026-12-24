"""The step after apply.py: what work/gpu-gl/kernel/IOS6LeoGLDriver.cpp needs from the GPU and display drivers, and the driver itself.

  py -3 apply_gl.py          check only (works before and after apply.py has been written)
  py -3 apply_gl.py write    do it; apply.py must have been written before

Off without the boot argument leo_gl. NOT before `gpu rect` and `gpu tex` are right in the emulator.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
done = 'ios6leo_gpu_reserve' in open(A + 'IOS6LeoGPU.cpp', encoding='utf-8').read()
if sys.argv[1:2] == ['write'] and not done:
    sys.exit('apply.py write comes first')
if done:                                    # only the helpers of apply.py; its places are gone from the tree
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'apply.py'), encoding='utf-8').read()
    exec(src[:src.index('# ---- IOS6LeoGPU.cpp')])
else:
    from apply import W, G, new, load, swap

P = A + 'IOS6LeoGPU.cpp'
swap(P, '#include "hd2gl_pm4.h"\n', '#include "hd2gl_pm4.h"\n#include "hd2gl_driver.h"\n')
swap(P, ' R_MMU_CONFIG=0x040, R_MPU_BASE=0x046, R_MPU_END=0x047,\n',
     ' R_MMU_CONFIG=0x040, R_MMU_VA_RANGE=0x041, R_MMU_PT_BASE=0x042, R_MMU_PAGE_FAULT=0x043,\n'
     ' R_MMU_TRAN_ERROR=0x044, R_MMU_INVALIDATE=0x045, R_MPU_BASE=0x046, R_MPU_END=0x047,\n')
swap(P, ' R_MH_INT_STATUS=0xa43, R_MH_AXI_ERROR=0xa45,\n', ' R_MH_INT_STATUS=0xa43, R_MH_INT_CLEAR=0xa44, R_MH_AXI_ERROR=0xa45,\n')
swap(P, ' if(enabled==1&&!big)big=contiguous(BIG_BYTES,&bigVA,&bigPA);\n',
     ' if(enabled==1&&!gpuLock)gpuLock=IOLockAlloc();\n if(enabled==1&&!big)big=contiguous(BIG_BYTES,&bigVA,&bigPA);\n')
# after the first run of G1: "type 0 packet in a list" is printed, but nobody knows yet whether this chip calls it an error
swap(P, 'enum { CP_ERRORS=0x0f800000 }; /* T0 packet in a list, opcode, protection, reserved bit, list */\n',
     'enum { CP_ERRORS=0x0f000000 }; /* opcode, protection, reserved bit, list. Bit 23, type 0 packet in a list, is only printed */\n')
swap(P, '   pkt3(OP_INDIRECT,2);out(blockPA+0x6000U);out(3);\n',
     '   l[3]=R_SCRATCH0;l[4]=want;barrier();                                  /* a type 0 packet inside a list */\n'
     '   wr(R_SCRATCH0,0);pkt3(OP_INDIRECT,2);out(blockPA+0x6000U);out(5);\n')
swap(P, ' if(first)check_microcode();\n return first;\n',
     ' IOLog("IOS6LEO GPU type 0 packet in a list: scratch=%08x, bit 23 %s\\n",(unsigned)rd(R_SCRATCH0),rd(R_CP_INT_STATUS)>>23&1U?"SET":"clear");\n'
     ' if(first)check_microcode();\n return first;\n')
swap(P, 'static bool quarantined;static uint32_t lastStep',
     'static IOLock *gpuLock;static bool gpuHeld;   /* held: the GL driver has it, the serial command keeps out */\nstatic bool quarantined;static uint32_t lastStep')
# the serial command: one body, now called with the lock
swap(P, 'extern "C" int ios6leo_gpu_run(int stage,int keepRail)\n{\n', 'static int gpu_run_locked(int stage,int keepRail)\n{\n')
swap(P, 'extern "C" void ios6leo_gpu_status(uint32_t o[4])\n', '''extern "C" int ios6leo_gpu_run(int stage,int keepRail)
{
 int r=-4;
 if(!gpuLock){IOLog("IOS6LEO GPU off: needs boot argument leo_gpu=1\\n");return lastResult=-1;}
 IOLockLock(gpuLock);
 if(gpuHeld)IOLog("IOS6LEO GPU is in use by GL, test refused\\n");else r=gpu_run_locked(stage,keepRail);
 IOLockUnlock(gpuLock);
 return r;
}
/* ---- for IOS6LeoGLDriver.cpp, which lets in one caller at a time */
extern "C" int ios6leo_gpu_acquire(void)
{
 int r=-1;
 if(!gpuLock)return -1;
 IOLockLock(gpuLock);
 if(gpuHeld)r=quarantined?-2:0;
 else if(quarantined)r=-2;
 else if(!prepare())r=-3;
 else{
  r=power_on();
  if(r){if(r!=-10)(void)pcom(PCOM_RAIL_DISABLE,RAIL_GRP,0,0);}
  else{
   bool started=false;
   r=identify();
   if(!r){started=true;r=reset_core();}
   if(!r)r=load_ring();   /* the five small tests are for the serial command */
   if(r){if(r!=-20)dump("state at failure");(void)power_off(started,false);}
   else{gpuHeld=true;r=1;}
  }
 }
 IOLockUnlock(gpuLock);
 return r;
}
extern "C" void ios6leo_gpu_release(void)
{
 if(!gpuLock)return;
 IOLockLock(gpuLock);
 if(gpuHeld){(void)power_off(true,false);gpuHeld=false;}
 IOLockUnlock(gpuLock);
}
extern "C" int ios6leo_gpu_mmu(uint32_t config,uint32_t range,uint32_t table,uint32_t errorPage)
{
 if(!gpuHeld||quarantined||rd(R_RBBM_STATUS)!=IDLE_STATUS)return -1;
 wr(R_MMU_CONFIG,0);
 wr(R_MPU_BASE,0);wr(R_MPU_END,0xfffff000);
 wr(R_MMU_VA_RANGE,range);wr(R_MMU_PT_BASE,table);wr(R_MMU_TRAN_ERROR,errorPage);
 wr(R_MMU_CONFIG,config);wr(R_MMU_INVALIDATE,3);
 wr(R_MH_INT_CLEAR,0xffffffff);
 if(rd(R_MMU_CONFIG)==config&&rd(R_MMU_VA_RANGE)==range&&rd(R_MMU_PT_BASE)==table)return 0;
 IOLog("IOS6LEO GPU memory table registers do not hold: %08x %08x %08x\\n",(unsigned)rd(R_MMU_CONFIG),(unsigned)rd(R_MMU_VA_RANGE),(unsigned)rd(R_MMU_PT_BASE));
 wr(R_MMU_CONFIG,0);
 return -2;
}
extern "C" void ios6leo_gpu_mmu_invalidate(void){if(gpuHeld&&!quarantined)wr(R_MMU_INVALIDATE,3);}
extern "C" uint32_t ios6leo_gpu_fault(uint32_t *address)
{
 if(!gpuHeld||quarantined){if(address)*address=0;return 0;}
 uint32_t status=rd(R_MH_INT_STATUS);
 if(address)*address=status?rd(R_MMU_PAGE_FAULT):0;
 if(status)wr(R_MH_INT_CLEAR,status);
 return status;
}
/* 0 = the ring is read to its end and the GPU is idle. The caller compares its own fence word as well. */
extern "C" volatile int ios6leo_gl_break;       /* IOS6LeoGLSwitch.cpp, only with leo_gl=2 */
extern "C" int ios6leo_gpu_submit(uint32_t cmdAddress,uint32_t words,uint32_t fenceAddress,uint32_t fenceValue,uint32_t msLimit)
{
 uint32_t w[16],n;
 if(!gpuHeld||quarantined||!words||(cmdAddress&3U)||(fenceAddress&3U)||msLimit>5000U)return -1;
 /* everything before was waited for, so the rest of the ring may be filled with no-operations */
 if(wptr+32U>=RING_DW){while(wptr<RING_DW)ring[wptr++]=0x80000000U;wptr=0;}
 if(ios6leo_gl_break==1){ios6leo_gl_break=0;IOLog("IOS6LEO GPU hang on purpose\\n");pkt3(0x5f,1);out(0);} /* not in the microcode: seen on the phone */
 pkt3(0x37,2);out(cmdAddress);out(words);
 n=hd2gl_pm4_fence(w,16,fenceAddress,fenceValue);
 if(!n||overflow)return -2;
 for(uint32_t i=0;i<n;i++)out(w[i]);
 uint64_t begin=mach_absolute_time(),ns=0;wr(R_RB_WPTR,wptr);
 for(;;){
  if(rd(R_CP_INT_STATUS)&CP_ERRORS)break;
  if(rd(R_RB_RPTR)==wptr&&rd(R_RBBM_STATUS)==IDLE_STATUS){lastStatus=IDLE_STATUS;return 0;}
  uint64_t passed=mach_absolute_time()-begin;AbsoluteTime t;bcopy(&passed,&t,sizeof(t));absolutetime_to_nanoseconds(t,&ns);
  if(ns>(uint64_t)msLimit*1000000ULL)break;
  if(ns<300000ULL)IODelay(20);else IOSleep(1);   /* the processor belongs to iOS meanwhile */
 }
 dump("GL list");
 IOLog("IOS6LEO GPU stopped at page fault address %08x\\n",(unsigned)rd(R_MMU_PAGE_FAULT));
 /* halt, reset, power off. If the memory interface stays busy it is left alone until the next start */
 IOLockLock(gpuLock);
 IOLog("IOS6LEO GPU after the reset: %s\\n",power_off(true,false)?"off":"left powered");gpuHeld=false;
 IOLockUnlock(gpuLock);
 return -3;
}
extern "C" void ios6leo_gpu_status(uint32_t o[4])
''')

D = A + 'IOS7LeoDisplay.cpp'
swap(D, 'IOReturn IOS7LabSurfaceClient::importPortSurface(uint32_t id,IOExternalMethodArguments *args)\n{\n', '''/* For IOS6LeoGLDriver.cpp: a surface this task has mapped itself. The reference keeps its pages wired until the drop. */
extern "C" uint32_t ios7lab_surface_hold(task_t task,uint32_t id,IOMemoryDescriptor **pixels)
{
    if(!pixels)return 0;
    *pixels=0;
    IOS7LabSurfaceClient *client=IOS7LabSurfaceClient::copyClientForTask(task);
    if(!client)return 0;
    IOReturn pinned=client->pinPortSurface(id);client->release();
    if(pinned!=kIOReturnSuccess)return 0;
    uint32_t bytes=0;
    IOLockLock(primaryLock);
    if(id==primarySurfaceID){*pixels=primaryPixels;bytes=primaryBytes;}
    else for(unsigned i=0;i<IOS7LAB_MAX_OFFSCREEN;i++)
        if(offscreenSurfaces[i].id==id){*pixels=offscreenSurfaces[i].pixels;bytes=offscreenSurfaces[i].allocationSize;break;}
    IOLockUnlock(primaryLock);
    return bytes;
}
extern "C" void ios7lab_surface_drop(uint32_t id){if(id!=primarySurfaceID)ios7lab_delete_surface_reference(id);}
IOReturn IOS7LabSurfaceClient::importPortSurface(uint32_t id,IOExternalMethodArguments *args)
{
''')
swap(D, 'extern "C" void ios6leo_gpu_reserve(void);\n', 'extern "C" void ios6leo_gpu_reserve(void);\nvoid ios6leo_register_gl(IOService *platform);\n')
swap(D, '    surfaces->registerService();display->registerService();\n',
     '    surfaces->registerService();display->registerService();\n    ios6leo_register_gl(platform); /* nothing without leo_gl */\n')

for n in ('hd2gl_driver.h', 'IOS6LeoGLDriver.cpp'):
    new[A + n] = open(G + 'kernel\\' + n, encoding='utf-8', newline='').read()
F = W + r'\xnu-hd2\xnu\iokit\conf\files.arm'
swap(F, 'IOS6LeoGL.cpp optional iokitcpp\n', 'IOS6LeoGL.cpp optional iokitcpp\niokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoGLDriver.cpp optional iokitcpp\n')

if __name__ == '__main__':
    if sys.argv[1:2] == ['write']:
        if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
            sys.exit('BUILD.lock is there: nothing written (its owner: write my-lock)')
        for p, t in new.items():
            open(p, 'w', encoding='utf-8', newline='').write(t)
            print('written', os.path.basename(p))
    else:
        print('all places found; %d files' % len(new))
