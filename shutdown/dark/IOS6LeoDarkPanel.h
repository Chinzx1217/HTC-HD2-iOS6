/* leo_dark_panel=1: the glass sleeps while the screen is dark (display off 28, sleep in 10) and wakes before the light comes. Without the word nothing here runs.
 * Commands, words and delays: board-htcleo-panel.c and spi_qsd.c of the published htcleo kernel (AUO_DEINIT, AUO_WAKEUP_*, SHARP_INIT, SHARP_DEINIT).
 * Different from there: neither the panel's supply nor its reset nor its pins are touched. The scan goes on, unless leo_dark_scan=1 (leo_scan.h).
 * The modem is asked once at the start (clock of the SPI); waking needs nobody. leo_dark_panel=3: also with a CONFIG of 0, for the emulator only.
 * Part of IOS7LeoHIDTouch.cpp. */
extern "C" {int ios6leo_display_is_dark(void);int ios6leo_proc_comm(uint32_t,uint32_t *,uint32_t *,uint32_t *);extern volatile unsigned int ios6leo_halting;int ios6leo_scan_stop(void);void ios6leo_scan_start(uint32_t *);}
enum { DARK_ON, DARK_GOING, DARK_ASLEEP, DARK_WAKING };
static volatile unsigned darkState,darkWish;                           /* darkWish: somebody wants the panel */
static volatile bool darkRuns;
static IOLock *darkLock;                                               /* only for the sleep of the thread, held for a moment */
static volatile uint32_t *darkSpi;
static uint32_t darkType,darkBoard,darkSleeps,darkWakes,darkBad,darkWorstMs;
struct DarkWord {uint16_t id,data,ms;};
static int darkScan;static bool darkStands;
static const DarkWord darkAuoOff[]={{1,0x28,0},{0,0,0},{2,0,34},{1,0x10,0},{0,0,0},{2,0,100}};
static const DarkWord darkAuoOn4[]={{1,0x3a,0},{0,0,0},{2,0x50,0},{1,0x11,0},{0,0,0},{2,0,120},{1,0x29,0},{0,0,0},{2,0,0}};
static const DarkWord darkAuoOn3[]={{1,0x3a,0},{0,0,0},{2,0x50,0},{1,0x11,0},{0,0,0},{2,0,120},{1,0xc1,0},{0,0,0},{2,0x40,0},{1,0xc2,0},{0,0,0},{2,0x12,0},
 {1,0xc2,0},{0,2,0},{2,0x42,20},{1,0x29,0},{0,0,0},{2,0,0}};
static const DarkWord darkAuoOn2[]={{1,0x3a,0},{0,0,0},{2,0x50,0},{1,0x11,0},{0,0,0},{2,0,120},{1,0xc1,0},{0,0,0},{2,0x40,0},{1,0xc2,0},{0,0,0},{2,0x02,0},
 {1,0xc2,0},{0,2,0},{2,0x32,20},{1,0x29,0},{0,0,0},{2,0,0}};
static const DarkWord darkSharpOff[]={{0,0x28,0},{0,0x10,60}};
static const DarkWord darkSharpOn[]={{0,0x11,110},{0,0xb9,0},{1,0xff,0},{0,0xb9,0},{1,0x83,0},{0,0xb9,0},{1,0x63,0},{0,0x3a,0},{1,0x50,0},{0,0x29,0}};
#define DARK_COUNT(x) (unsigned)(sizeof(x)/sizeof((x)[0]))
static uint32_t dark_read(unsigned at){__asm__ __volatile__("dsb sy":::"memory");const uint32_t v=darkSpi[at/4U];__asm__ __volatile__("dsb sy":::"memory");return v;}
/* false = the SPI does not take words: nothing of this is tried again */
static bool dark_send(const DarkWord *w,unsigned n)
{
 for(unsigned i=0;i<n;i++){
  unsigned looks=0;
  while(dark_read(0x30)&(1U<<5)){if(dark_read(0x34)||++looks>20U)return false;IOSleep(1);}
  const uint32_t v=darkType==1U?((uint32_t)w[i].id<<13|w[i].data)<<16:((uint32_t)w[i].id<<8|w[i].data)<<23;
  __asm__ __volatile__("dsb sy":::"memory");darkSpi[0x100U/4U]=v;__asm__ __volatile__("dsb sy":::"memory");
  IODelay(1000);
  if(w[i].ms)IOSleep(w[i].ms);
 }
 return true;
}
static bool dark_wake(void)
{
 if(darkType!=1U)return dark_send(darkSharpOn,DARK_COUNT(darkSharpOn));
 return darkBoard>=4U?dark_send(darkAuoOn4,DARK_COUNT(darkAuoOn4)):darkBoard==3U?dark_send(darkAuoOn3,DARK_COUNT(darkAuoOn3)):dark_send(darkAuoOn2,DARK_COUNT(darkAuoOn2));
}
static bool dark_begin(int word)
{
 IOMemoryDescriptor *m=IOMemoryDescriptor::withPhysicalAddress(0x00081000U,4096,kIODirectionIn);
 IOMemoryMap *map=m?m->map(kIOMapInhibitCache):0;                      /* what the boot loader found out about the panel */
 if(map){volatile uint32_t *p=(volatile uint32_t *)map->getAddress();darkBoard=p[0x30U/4U];darkType=p[0x34U/4U];map->release();}
 if(m)m->release();
 if(darkType!=1U&&darkType!=10U){IOLog("IOS6LEO DARK-PANEL off: panel type %x not known\n",(unsigned)darkType);return false;}
 uint32_t a=95,b=0,status=0;const int r=ios6leo_proc_comm(50U,&a,&b,&status); /* the SPI's clock; it stays on */
 if(r){IOLog("IOS6LEO DARK-PANEL off: no clock, result %d status %u\n",r,(unsigned)status);return false;}
 m=IOMemoryDescriptor::withPhysicalAddress(0xa1200000U,4096,kIODirectionInOut);map=m?m->map(kIOMapInhibitCache):0;
 if(!map)return false;
 darkSpi=(volatile uint32_t *)map->getAddress();                       /* both stay for the whole start */
 const uint32_t config=dark_read(0),io=dark_read(4),state=dark_read(0x30),errors=dark_read(0x34);
 const bool good=(config||word==3)&&!errors&&!(state&(1U<<5));
 IOLog("IOS6LEO DARK-PANEL %s: type %u board %u SPI config=%x io=%x state=%x errors=%x\n",good?"ready":"off",(unsigned)darkType,(unsigned)darkBoard,(unsigned)config,
  (unsigned)io,(unsigned)state,(unsigned)errors);
 return good;
}
/* asleep and dark: at most 40 looks 2 ms apart, a wish ends it. Then again after the next pause of 2 s. */
static void dark_scan_stop(void)
{
 bool stands=false;
 for(unsigned i=0;i<40U&&!stands&&!darkWish&&!ios6leo_halting;i++){stands=ios6leo_scan_stop()!=0;if(!stands)IOSleep(2);}
 if(stands&&!darkStands)IOLog("IOS6LEO DARK-SCAN stands\n");
 darkStands=stands;
}
static void dark_scan_start(void)
{
 if(!darkScan)return;
 uint32_t n[3];ios6leo_scan_start(n);darkStands=false;
 IOLog("IOS6LEO DARK-SCAN runs: stopped %u started %u not yet %u\n",(unsigned)n[0],(unsigned)n[1],(unsigned)n[2]);
}
static void dark_thread(void *word,wait_result_t)
{
 IOSleep(30000);                                                        /* the start itself is left alone */
 unsigned still=0;
 if(dark_begin((int)(intptr_t)word)){
  darkRuns=true;OSMemoryBarrier();
  while(!ios6leo_halting){
   if(darkState==DARK_ON){
    still=ios6leo_display_is_dark()&&!darkWish?still+1U:0U;darkWish=0;
    if(still<20U){IOSleep(250);continue;}                               /* dark for 5 s */
    still=0;darkState=DARK_GOING;OSMemoryBarrier();
    if(darkWish){darkState=DARK_ON;continue;}
    const bool sent=darkType==1U?dark_send(darkAuoOff,DARK_COUNT(darkAuoOff)):dark_send(darkSharpOff,DARK_COUNT(darkSharpOff));
    darkState=DARK_ASLEEP;++darkSleeps;
    if(!sent){++darkBad;darkWish=1;}
    IOLog("IOS6LEO DARK-PANEL sleeps %u, sent=%d\n",(unsigned)darkSleeps,sent?1:0);
   }
   if(!darkWish&&ios6leo_display_is_dark()){                            /* asleep: one look every 2 s, a wish wakes it at once */
    if(darkScan)dark_scan_stop();
    AbsoluteTime until;clock_interval_to_deadline(2000,kMillisecondScale,&until);
    IOLockLock(darkLock);if(!darkWish)(void)IOLockSleepDeadline(darkLock,(void *)&darkWish,until,THREAD_UNINT);IOLockUnlock(darkLock);
    continue;
   }
   darkState=DARK_WAKING;const uint64_t from=mach_absolute_time();bool ok=false;
   dark_scan_start();                                                   /* the scan before the glass */
   for(unsigned t=0;t<3U&&!ok;t++)ok=dark_wake();
   const uint32_t ms=(uint32_t)((mach_absolute_time()-from)/1000000ULL);if(ms>darkWorstMs)darkWorstMs=ms;
   ++darkWakes;darkWish=0;darkState=DARK_ON;
   IOLog("IOS6LEO DARK-PANEL awake %u in %u ms, sent=%d\n",(unsigned)darkWakes,(unsigned)ms,ok?1:0);
   if(!ok||darkBad){IOLog("IOS6LEO DARK-PANEL ended for this start: the SPI did not take the words\n");break;}
  }
 }
 if(darkState!=DARK_ON){dark_scan_start();(void)dark_wake();darkState=DARK_ON;} /* the phone switches off while the glass sleeps: the wheel is to be seen */
 darkRuns=false;thread_terminate(current_thread());
}
static void dark_start(void)
{
 int word=0;thread_t t=THREAD_NULL;
 if(!PE_parse_boot_argn("leo_dark_panel",&word,sizeof(word))||(word!=1&&word!=3)||!(darkLock=IOLockAlloc()))return;
 (void)PE_parse_boot_argn("leo_dark_scan",&darkScan,sizeof(darkScan));
 if(kernel_thread_start_priority(dark_thread,(void *)(intptr_t)word,81,&t)==KERN_SUCCESS)thread_deallocate(t);
}
/* a key: begin to wake, do not wait */
static void dark_want(void)
{if(darkRuns&&darkState!=DARK_ON){IOLockLock(darkLock);darkWish=1;IOLockWakeup(darkLock,(void *)&darkWish,true);IOLockUnlock(darkLock);}}
/* before the light: at most 0.8 s, then the light comes anyway */
static void dark_wait(void)
{
 if(!darkRuns)return;
 dark_want();
 for(unsigned i=0;i<160U&&darkRuns&&darkState!=DARK_ON;i++){darkWish=1;IOSleep(5);}
}