/* Runs only while it works. The word "yes" came with an order, so airplane mode is known too: leo-cell says that first. */
static void cell_auto_thread(void *,wait_result_t)
{
 while(now_ns()-cellBorn<50000ULL*MS)IOSleep(1000);               /* the phone itself starts first */
 IOSleep(5000);
 IOLockLock(cellLock);
 const bool wish=cellStartWish;if(wish)cellNets.start=LEO_START_RUNNING;else cellStartRuns=false;
 IOLockUnlock(cellLock);
 if(!wish){thread_terminate_self();return;}                       /* taken back: the AT channel stays shut */
 bool ok=atStep<=6U&&modem_bring_up(true);unsigned n=atStep+1U;
 stepWatch=3000;
 for(;ok&&n<=6U;n++){
  IOSleep(1500);                                                  /* GPS looks once a second whether the modem is free: here it gets in */
  if(!cell_auto_step(n)){ok=false;break;}
 }
 stepWatch=60000;
 ok=ok&&dsAllowed;const bool reset=modem_reset()||atStep==99U;
 IOLockLock(cellLock);
 const bool still=cellStartWish,plane=cellNow.plane!=0;cellStartRuns=false;
 if(still)cellNets.start=ok?LEO_START_DONE:reset?LEO_START_RESET:LEO_START_FAILED;
 if(ok&&still)cell_start_done();
 IOLockUnlock(cellLock);
 if(ok&&still)call_auto_watch();
 if(ok)IOLog("leo-cell: ready by itself, %s\n",!still?"switched off meanwhile: radio stays off":plane?"airplane mode: radio stays off":"radio goes on");
 else IOLog("leo-cell: automatic start ended before step %u, reset=%u\n",n,(unsigned)reset);
 thread_terminate_self();
}
/* cellLock is held */
static void cell_start_done(void)
{
 cellAutoDone=true;cellStartDone=now_ns();
 if(!cellNow.plane){if(!cellWant.every)cellWant.every=30;if(!cellNow.radio_allowed)cell_order_on();}
 cell_wake_locked();
}
/* The switch: 1 on, 0 off, 2 = on, but not after a start that ended in a reset. Without any word nothing is ever started. */
static int cell_start_order(unsigned value)
{
 if(!autoOn||value>2U)return -1;
 const bool reset=modem_reset()||atStep==99U;bool go=false,watch=false;int r=0;
 IOLockLock(cellLock);
 if(value==2U){if(cellNets.start==(unsigned)LEO_START_NONE)cellNets.start=LEO_START_HELD;else r=-1;}
 else if(!value){
  cellStartWish=cellAutoDone=false;cellNets.start=LEO_START_OFF;
  if(dsAllowed){cell_order_off();cell_wake_locked();}
 }else{
  cellStartWish=true;
  if(reset)cellNets.start=LEO_START_NEXT;
  else if(cellStartRuns)cellNets.start=LEO_START_RUNNING;
  else if(dsAllowed){cellNets.start=LEO_START_DONE;cell_start_done();watch=true;}
  else{cellNets.start=LEO_START_WAITING;go=cellStartRuns=true;}
 }
 IOLockUnlock(cellLock);
 if(watch)call_auto_watch();
 if(go){
  thread_t t=THREAD_NULL;
  if(kernel_thread_start_priority(cell_auto_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
  else{IOLockLock(cellLock);cellStartRuns=false;cellNets.start=LEO_START_FAILED;IOLockUnlock(cellLock);r=-1;}
 }
 return r;
}
