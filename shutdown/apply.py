"""apply.py [write | undo]   the quick and clean power off. Without a word: look only. Every place must be found exactly once.
Cause of the red screen: boot() waits for the processes, writes the disks, takes the root volume away by force and only THEN puts HD2DATA.BIN
on the card. During that last part another thread of launchd woke up, its code page could not be read from the gone volume, and after 64 tries
the kernel stopped. Stock XNU stops launchd before the volume goes, but only when somebody else than launchd asked for the power off; in iOS 6 launchd asks."""
import os
import sys
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + '\\xnu-hd2\\xnu\\'
A = X + 'iokit\\Drivers\\KernelBuiltIn\\ARM\\AppleARMPlatform\\'
SHUT, TASK, TRAP = X + 'bsd\\kern\\kern_shutdown.c', X + 'osfmk\\kern\\task.c', X + 'osfmk\\arm\\trap.c'
FILE, PERSIST, CARD = A + 'IOS7LeoHFSFile.cpp', A + 'IOS6LeoPersist.h', A + 'IOS6LeoPersistCard.h'

EDITS = [
    # ---- the cause: nobody of launchd runs any more when the volume goes ----
    (TASK, '''kern_return_t
task_wait(
		task_t		task,
''', '''#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * Switching off, called by a thread of this very task (launchd): none of its other
 * threads comes back to user code, so none can ask for a page of a volume that is gone.
 */
void task_hold_others(task_t task);
void
task_hold_others(task_t task)
{
	thread_t	thread, self = current_thread();

	task_lock(task);
	queue_iterate(&task->threads, thread, thread_t, task_threads) {
		if (thread == self)
			continue;
		thread_mtx_lock(thread);
		thread_hold(thread);
		thread_mtx_unlock(thread);
	}
	queue_iterate(&task->threads, thread, thread_t, task_threads) {
		if (thread != self)
			thread_wait(thread, TRUE);
	}
	task_unlock(task);
}
#endif

kern_return_t
task_wait(
		task_t		task,
'''),
    (SHUT, '''		if (initproc && p != initproc)
			task_suspend(initproc->task);
''', '''		if (initproc && p != initproc)
			task_suspend(initproc->task);
#if defined(BOARD_CONFIG_QSD8250_LEO)
		else if (initproc)
			task_hold_others(initproc->task);	/* launchd itself is here: its other threads */
		leo_shut("launchd held");
#endif
'''),
    # ---- how long each part takes, and an end to it whatever hangs ----
    (SHUT, '''extern void IOSystemShutdownNotification(void);

''', '''extern void IOSystemShutdownNotification(void);

#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <kern/thread_call.h>
extern uint64_t mach_absolute_time(void);		/* ns in this kernel */
extern void task_hold_others(task_t);			/* osfmk/kern/task.c */
extern void halt_all_cpus(boolean_t);
extern volatile unsigned int ios6leo_halting;
enum { LEO_SHUT_LIMIT = 90 };				/* seconds: everything below is bounded to less */
static uint64_t leo_shut_begin, leo_shut_last;
static const char *leo_shut_at = "start";
static void
leo_shut(const char *done)
{
	uint64_t now = mach_absolute_time();
	printf("LEOSHUT %5u ms, +%u: %s\\n", (unsigned)((now - leo_shut_begin) / 1000000ULL),
	    (unsigned)((now - leo_shut_last) / 1000000ULL), done);
	leo_shut_last = now;
	leo_shut_at = done;
}
static void
leo_shut_late(thread_call_param_t reboot, __unused thread_call_param_t p)
{
	if (ios6leo_halting)
		return;		/* there already; the modem may refuse while it charges */
	printf("LEOSHUT %u s and still not off, last step done: %s; off now\\n", (unsigned)LEO_SHUT_LIMIT, leo_shut_at);
	halt_all_cpus(reboot != NULL);
}
static void
leo_shut_start(int howto)
{
	static thread_call_t late;
	uint64_t when;
	leo_shut_begin = leo_shut_last = mach_absolute_time();
	late = thread_call_allocate(leo_shut_late, (howto & (RB_HALT | RB_POWERDOWN)) ? NULL : (thread_call_param_t)1);
	if (late) {
		clock_interval_to_deadline(LEO_SHUT_LIMIT, NSEC_PER_SEC, &when);
		thread_call_enter_delayed(late, when);
	}
}
#endif

'''),
    (SHUT, '''	/*
	 * Temporary hack to notify the power management root domain
''', '''#if defined(BOARD_CONFIG_QSD8250_LEO)
	if (paniced != RB_PANIC)
		leo_shut_start(howto);
#endif
	/*
	 * Temporary hack to notify the power management root domain
'''),
    (SHUT, '''		proc_shutdown();

#if CONFIG_AUDIT
''', '''		proc_shutdown();
#if defined(BOARD_CONFIG_QSD8250_LEO)
		leo_shut("processes ended");
#endif

#if CONFIG_AUDIT
'''),
    (SHUT, '''		sync(p, (void *)NULL, (int *)NULL);

		/*
		 * Now that all processes have been terminated and system is
''', '''		sync(p, (void *)NULL, (int *)NULL);
#if defined(BOARD_CONFIG_QSD8250_LEO)
		leo_shut("disks written");
#endif

		/*
		 * Now that all processes have been terminated and system is
'''),
    (SHUT, '''		vfs_unmountall();

''', '''		vfs_unmountall();
#if defined(BOARD_CONFIG_QSD8250_LEO)
		leo_shut("volumes closed");
#endif

'''),
    (SHUT, '''		ios6leo_persist_flush();	/* leo_persist=1: last changes onto the card */
''', '''		ios6leo_persist_flush();	/* leo_persist=1: last changes onto the card */
		leo_shut("storage on the card");
'''),
    (SHUT, '''	if_down_all();
#endif /* NETWORKING */
''', '''	if_down_all();
#endif /* NETWORKING */
#if defined(BOARD_CONFIG_QSD8250_LEO)
	if (paniced != RB_PANIC)
		leo_shut("network down, power goes");
#endif
'''),
    # ---- the parked thread: only once the power is really about to go, as before 27 Dec ----
    (TRAP, '''                        extern uint32_t system_inshutdown;
                        static unsigned int launchd_faults;
                        
                        /* The process shutdown phase may still page launchd from HD2DATA.BIN. */
                        if (ios6leo_halting || system_inshutdown) {
''', '''                        static unsigned int launchd_faults;
                        if (ios6leo_halting) { /* power is about to go: wait, do not loop */
'''),
    # ---- one failed read of the card must not close the storage for the rest of the start ----
    (PERSIST, '''  if(result!=kIOReturnSuccess){faulted=true;break;}
  if(!run||''', '''  /* The card driver brings a card that dropped out back, every 3 s at most. Until 28 Dec one bad read closed the volume
   * for good: no page of any program, no write, until the next start. The RAM overlay never did that. */
  if(result!=kIOReturnSuccess){
   IOLog("Leo persist: read failed, sector %llu, result=%08x, try %u\\n",(unsigned long long)(block+index),(unsigned)result,tries+1U);
   if(tries++<2U){IOSleep(tries==1U?20U:3100U);result=kIOReturnSuccess;continue;}
   break;
  }
  if(!run||'''),
    (PERSIST, '''UInt64 index=0;IOReturn result=kIOReturnSuccess;UInt8 bytes[512];bool guarded=false;
''', '''UInt64 index=0;IOReturn result=kIOReturnSuccess;UInt8 bytes[512];bool guarded=false;unsigned tries=0;
'''),
    (PERSIST, '''int IOS7LeoHFSFile::persistCardRead(void *cookie,uint32_t sector,uint32_t count,void *out)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)cookie;UInt8 *to=(UInt8 *)out;uint64_t lba;uint32_t run;
 while(count){
  if(persistPlace(f->persist,sector,count,&lba,&run)||ios6leo_persist_read(lba,run,to))return 1;
''', '''/* A card that dropped out is tried again after the 3 s its driver asks for: one lost page would end the saving for this start. */
static int persistAgain(int result,unsigned *tries)
{if(!result||(*tries)++>=2U)return 0;IOLog("Leo persist: card result=%d, try again\\n",result);IOSleep(*tries==1U?20U:3100U);return 1;}
int IOS7LeoHFSFile::persistCardRead(void *cookie,uint32_t sector,uint32_t count,void *out)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)cookie;UInt8 *to=(UInt8 *)out;uint64_t lba;uint32_t run;
 while(count){
  if(persistPlace(f->persist,sector,count,&lba,&run))return 1;
  unsigned tries=0;int r;do r=ios6leo_persist_read(lba,run,to);while(persistAgain(r,&tries));
  if(r)return 1;
'''),
    (PERSIST, '''  if(persistPlace(s,sector,count,&lba,&run)||ios6leo_persist_write(lba,run,from))return 1;
''', '''  if(persistPlace(s,sector,count,&lba,&run))return 1;
  unsigned tries=0;int r;do r=ios6leo_persist_write(lba,run,from);while(persistAgain(r,&tries));
  if(r)return 1;
'''),
    (PERSIST, '''  if(ios6leo_persist_read(lba,run,to))return 1;
''', '''  unsigned tries=0;int r;do r=ios6leo_persist_read(lba,run,to);while(persistAgain(r,&tries));
  if(r)return 1;
'''),
    (CARD, '''int IOS7LeoSDCC2::persistRead(uint64_t lba,uint32_t count,uint8_t *bytes)
{
 int result;
 if(!bytes||!count||count>LEO_SD_MULTI_MAX||!chunk||lba>=card.sectors||count>card.sectors-lba)return LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain)result''', '''int IOS7LeoSDCC2::persistRead(uint64_t lba,uint32_t count,uint8_t *bytes)
{
 int result;
 if(!bytes||!count||count>LEO_SD_MULTI_MAX||!chunk||lba>=card.sectors||count>card.sectors-lba)return LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 if(!initialized||!alive()||card.rpc_uncertain)result'''),
    (CARD, '''  IOLockLock(mutex);
  if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
  else{
   if(aheadCount''', '''  IOLockLock(mutex);
  if(!initialized||!alive()||card.rpc_uncertain)result=LEO_SD_FAULTED;
  else{
   if(aheadCount'''),
]


def main():
    undo = sys.argv[1:2] == ['undo']
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        eol = b'\r\n' if texts[path].count(b'\r\n') * 2 > texts[path].count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        n = texts[path].count(a)
        if n != 1:
            bad = 1
            print('FOUND %d TIMES in %s: %r' % (n, os.path.basename(path), (new if undo else old)[:90]))
            continue
        texts[path] = texts[path].replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    print('all %d places found in %d files' % (len(EDITS), len(texts)))
    if undo or sys.argv[1:2] == ['write']:
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


main()