/* leo_wheel=1: a white wheel in the middle of a black screen from boot() (kern_shutdown.c) until the power goes, so that one sees that the
 * saving still runs. SpringBoard of 10B500 leaves the screen black there. Part of IOS7LeoDisplay.cpp. Own drawing.
 * Nothing waits for it: boot() only starts the thread and sets a flag at the end. The writer of the card (31) waits for the
 * card in a busy loop: at 30 the wheel never had a turn (run 3, 28 Dec). So it is at 32, but sleeps four times as long as its picture took:
 * the saving loses a fifth of the time at most. It takes its memory without waiting, never waits for a lock and ends after three pictures in a row that were not shown. */
extern "C" {
#include "leo_wheel_draw.h"
extern volatile unsigned int ios6leo_halting;                          /* osfmk/arm/model_dep.c */
int ios6leo_display_is_dark(void);
void ios6leo_wheel_start(void);
void ios6leo_wheel_stop(void);
}
static volatile unsigned wheelEnd;
/* 1 = shown, 0 = somebody else has the display now, -1 = failed */
static int ios7lab_wheel_show(const uint8_t *pixels)
{
    int result=0;
    if(!IOLockTryLock(presentationLock))return 0;
    bool busy=false;
    if(asyncEnabled){if(!IOLockTryLock(asyncLock))busy=true;else{busy=asyncBusy;IOLockUnlock(asyncLock);}}
    if(!busy&&IOLockTryLock(primaryLock)){
        const bool flight=scanoutInFlight;if(!flight)scanoutInFlight=true;
        IOLockUnlock(primaryLock);
        if(!flight){
            uint64_t completed=0;
            const bool ok=ios7leo_display_present_with_source_release(pixels,614400U,1280U,0x42475241U,320U,480U,&completed,0,0)!=0;
            IOLockLock(primaryLock);if(ok)scanoutSequence=completed;scanoutInFlight=false;IOLockUnlock(primaryLock);
            result=ok?1:-1;
        }
    }
    IOLockUnlock(presentationLock);
    return result;
}
static void ios7lab_wheel_thread(void *,wait_result_t)
{
    unsigned shown=0,bad=0,dark=0,busy=0;const char *why="told to";
    IOLog("IOS6LEO WHEEL thread runs\n");
    uint8_t *pixels=0;
    if(!ios7leo_memory_room(614400U+4096U)||!(pixels=(uint8_t *)IOMallocAligned(614400U,4096)))why="no memory";
    else{
        for(uint32_t i=0;i<614400U/4U;i++)((uint32_t *)(void *)pixels)[i]=0xff000000U;
        for(unsigned step=0;!wheelEnd&&!ios6leo_halting;step++){
            const uint64_t from=mach_absolute_time();                   /* ns in this kernel */
            if(ios6leo_display_is_dark())++dark;
            else{
                leo_wheel_draw(pixels,step);
                const int r=ios7lab_wheel_show(pixels);
                if(r>0){if(!shown++)IOLog("IOS6LEO WHEEL first picture\n");bad=0;}
                else if(!r)++busy;
                else if(r<0&&++bad>=3U){why="not shown three times";break;}
            }
            uint32_t ms=(uint32_t)((mach_absolute_time()-from)/1000000ULL)*4U;
            IOSleep(ms<LEO_WHEEL_STEP_MS?LEO_WHEEL_STEP_MS:ms>1000U?1000U:ms);
        }
    }
    IOLog("IOS6LEO WHEEL ended: %s, %u pictures, %u times dark, %u times busy\n",why,shown,dark,busy);
    /* the memory stays: the power goes */
    thread_terminate(current_thread());
}
extern "C" void ios6leo_wheel_start(void)
{
    static bool begun;int on=0;thread_t thread;
    if(begun||!PE_parse_boot_argn("leo_wheel",&on,sizeof(on))||on!=1||!presentationLock||!primaryLock||leoWidth!=320U)return;
    begun=true;
    if(kernel_thread_start_priority(ios7lab_wheel_thread,0,32,&thread)==KERN_SUCCESS)thread_deallocate(thread);
}
extern "C" void ios6leo_wheel_stop(void){wheelEnd=1U;}