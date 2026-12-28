/* The key timer (pollButtons) can come to stand on a lock, for example when another thread keeps the bus of the backlight. Then neither Power nor Home + Power
 * work, and only the battery helps. This thread looks every 2 s whether the timer still runs. Has it stood for 10 s, the state and the stacks go into the
 * log in RAM (lastlog), and Home + Power held for 10 s is looked at here, without any lock, until the timer runs again. Part of IOS7LeoHIDTouch.cpp. */
#include "IOS6LeoBackgroundThread.h"
extern "C" {
extern volatile unsigned int ios6leo_halting;
int ios6leo_lastlog_on(void);
void ios6leo_lastlog_note(const char *);
}
static void leo_rec_stacks(void);
static volatile uint32_t leoGuardBeat;
static volatile bool leoGuardBegun;
static LeoButtonsState leoGuardLook;
static void leo_guard_thread(void *,wait_result_t)
{
 uint32_t seen=leoGuardBeat;unsigned still=0;
 while(!ios6leo_halting){
  IOSleep(2000);
  if(leoGuardBeat!=seen){seen=leoGuardBeat;still=0;continue;}
  if(++still<5U)continue;
  IOLog("IOS6LEO KEY-TIMER stands since 10 s: Home + Power is looked at without it\n");
  ios6leo_lastlog_note("REC KEY-TIMER-STANDS\n");leo_rec_stacks();
  while(leoGuardBeat==seen&&!ios6leo_halting){
   uint32_t keys=0;uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);
   if(leo_buttons_poll(&leoGuardLook,ns,&keys))leo_recorder(keys,ns);
   IOSleep(20);
  }
  IOLog("IOS6LEO KEY-TIMER runs again\n");ios6leo_lastlog_note("REC KEY-TIMER-RUNS\n");
  seen=leoGuardBeat;still=0;
 }
 thread_terminate(current_thread());
}
static void leo_guard_beat(const LeoButtonsState *s)
{
 ++leoGuardBeat;
 if(leoGuardBegun||!s->ready||!ios6leo_lastlog_on())return;
 leoGuardBegun=true;leoGuardLook=*s;thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(leo_guard_thread,0,93,&t)==KERN_SUCCESS)thread_deallocate(t);
}