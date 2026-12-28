/* 1 = the power goes, 2 = leo-respring asked. The first picture (black with the wheel) goes the usual way; then only the wheel's square is painted, every
 * 16 ms, into the picture that is shown. Priority 93: only from there on a thread gets its turn while the card's writer waits in a busy loop in the kernel. It
 * works 0.2 ms of 16. */
static volatile int wheelJob;
static void ios7lab_wheel_thread(void *kind,wait_result_t)
{
    const bool respring=kind!=0;
    unsigned shown=0,bad=0,tries=0,painted=0,last=99U;const char *why="told to";
    IOLog("IOS6LEO WHEEL thread runs\n");
    uint8_t *pixels=0;
    if(!respring){
        if(!ios7leo_memory_room(614400U+4096U)||!(pixels=(uint8_t *)IOMallocAligned(614400U,4096)))why="no memory for the black, wheel only";
        else for(uint32_t i=0;i<614400U/4U;i++)((uint32_t *)(void *)pixels)[i]=0xff000000U;
    }
    const uint64_t from=mach_absolute_time();                           /* ns in this kernel */
    uint64_t next=from;
    while((respring?wheelJob==2:!wheelEnd)&&!ios6leo_halting){
        const uint64_t now=mach_absolute_time();
        const unsigned step=(unsigned)((now-from)/(LEO_WHEEL_STEP_MS*1000000ULL));
        if(respring&&now-from>60000000000ULL){why="60 s";break;}
        if(!ios6leo_display_is_dark()){
            if(pixels&&!shown&&bad<3U&&tries<40U&&now>=next){
                ++tries;leo_wheel_draw(pixels,step);
                const int r=ios7lab_wheel_show(pixels);
                if(r>0){++shown;IOLog("IOS6LEO WHEEL first picture\n");}else if(r<0)++bad;
                next=mach_absolute_time()+100000000ULL;
            }
            ios6leo_wheel_paint(step);
            if(step!=last){last=step;++painted;}
        }
        IOSleep(16);
    }
    IOLog("IOS6LEO WHEEL ended: %s, black shown %u (tries %u, failed %u), %u positions in %u ms\n",why,shown,tries,bad,painted,(unsigned)((mach_absolute_time()-from)/1000000ULL));
    /* the memory stays: the power goes */
    if(respring)(void)OSCompareAndSwap(2,0,(volatile UInt32 *)&wheelJob);
    thread_terminate(current_thread());
}
static bool ios7lab_wheel_run(void *kind)
{
    int on=0;thread_t thread;
    if(!PE_parse_boot_argn("leo_wheel",&on,sizeof(on))||on!=1||!presentationLock||!primaryLock||leoWidth!=320U)return false;
    if(kernel_thread_start_priority(ios7lab_wheel_thread,kind,93,&thread)!=KERN_SUCCESS)return false;
    thread_deallocate(thread);return true;
}
extern "C" void ios6leo_wheel_start(void)
{
    static bool begun;
    if(begun)return;
    begun=true;wheelJob=1;                                              /* a respring's wheel ends */
    (void)ios7lab_wheel_run(0);
}
extern "C" void ios6leo_wheel_stop(void){wheelEnd=1U;}
extern "C" void ios6leo_wheel_respring(int on)
{
    if(!on){(void)OSCompareAndSwap(2,0,(volatile UInt32 *)&wheelJob);return;}
    if(OSCompareAndSwap(0,2,(volatile UInt32 *)&wheelJob)&&!ios7lab_wheel_run((void *)1))(void)OSCompareAndSwap(2,0,(volatile UInt32 *)&wheelJob);
}