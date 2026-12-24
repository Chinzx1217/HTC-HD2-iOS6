#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * "gpu ios on": iOS draws its screen through our GL engine, for this boot only.
 *
 * At every start QuartzCore asks for GL, but Apple's GLEngine finds no GPU it knows, so Apple's software renderer is used.
 * (backboardd's plist has CA_ENABLE_OGL=0, but launchd does not hand it over; without the variable GL is allowed.)
 * When the switch is on, the next start of /usr/libexec/backboardd gets HD2_GL=gpu and our engine as an inserted library, because
 * GLEngine.bundle itself always comes out of the dyld shared cache: read from a running system, 24 Dec 2026 (kern_exec.c asks
 * here); backboardd is then ended once, and launchd starts it again. Nothing is saved: after a restart everything is as before.
 *
 * The way back needs nobody. Any of these clears the switch first, prints the reason, and then ends backboardd once more, which
 * comes back with Apple's renderer:
 *   - no right picture FIRST_SECONDS after the start, or no full screen with something on it after SCREEN_SECONDS
 *   - backboardd ends while the switch is on, whatever the reason
 *   - the GPU driver has given up (ios6leo_gl_failed)
 *   - the engine found a wrong picture, or a drawing it does not know (ios6leo_gl_report)
 * Without the boot arguments leo_gl and leo_gpu the switch cannot be turned on. Own code.
 */
#include <IOKit/IOLib.h>
#include <pexpert/pexpert.h>
extern "C" {
#include <kern/thread_call.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/vnode.h>
extern int proc_iterate(int,int (*)(struct proc *,void *),void *,int (*)(struct proc *,void *),void *);
extern void psignal(struct proc *,int);
extern uint64_t mach_absolute_time(void);
extern int snprintf(char *,size_t,const char *,...);
/* from the GPU side: 1 = the driver is there and has not given up */
int ios6leo_gl_ready(void);
/* for kern_exec.c, kern_exit.c, the driver and the serial command */
void ios6leo_gl_exec(int pid,const char *path,char *env,const char *end);
const char *ios6leo_gl_env(int pid,unsigned n);
void ios6leo_gl_exit(int pid,int status);
void ios6leo_gl_failed(const char *why,uint32_t detail);
int ios6leo_gl_report(int pid,uint32_t kind,uint32_t a,uint32_t b);
int ios6leo_gl_switch_command(const char *words,char *text,unsigned size);
volatile int ios6leo_gl_break;                                     /* 1 = the driver shall let the next list hang (leo_gl=2 only) */
}

#define SERVER "/usr/libexec/backboardd"
#define ENGINE "/usr/lib/leo-gl"
enum {FIRST_SECONDS=20,SCREEN_SECONDS=45,KILL=9};
enum {OFF,WANTED,STARTED,DRAWS,GOOD};                              /* WANTED: waits for the start of backboardd */
static const char *const stateName[]={"off","waiting for backboardd to start","started, no picture yet","draws","good"};
enum {REPORT_GOOD=1,REPORT_WRONG,REPORT_UNKNOWN,REPORT_FAILED};    /* engine/hgl.h */
static const char *const breaks[]={"hang","crash","black","wrong","stuck"};

static IOLock *lock;static thread_call_t timer,killer;
static int state,runPid,killPid;static uint64_t started;static uint32_t runs,backs,pictures,worst;
static char variable[3][40];static char lastReason[128]="none";

static uint32_t since(uint64_t t)
{
 uint64_t passed=mach_absolute_time()-t,ns=0;AbsoluteTime a;
 bcopy(&passed,&a,sizeof(a));absolutetime_to_nanoseconds(a,&ns);
 return (uint32_t)(ns/1000000ULL);
}
static void later(uint32_t ms)
{
 AbsoluteTime when;clock_interval_to_deadline(ms,kMillisecondScale,&when);
 thread_call_enter_delayed(timer,when);                            /* replaces an earlier time */
}
static bool is_server(struct proc *p)
{
 char name[33];bzero(name,sizeof(name));proc_name(proc_pid(p),name,sizeof(name));
 return !strncmp(name,"backboardd",sizeof(name));
}
static int find_server(struct proc *p,void *out){if(is_server(p)){*(int *)out=proc_pid(p);return 1;}return 0;}      /* PROC_RETURNED_DONE, PROC_RETURNED */
static void end_server(int pid)
{
 struct proc *p=pid>1?proc_find(pid):0;
 if(!p)return;
 if(is_server(p))psignal(p,KILL);
 proc_rele(p);
}
/* in a thread of its own: the reason may come from backboardd itself or from the driver */
static void kill_now(thread_call_param_t,thread_call_param_t)
{
 int pid;
 IOLockLock(lock);pid=killPid;killPid=0;IOLockUnlock(lock);
 end_server(pid);
}
/* lock is held */
static void back(const char *why,uint32_t a,uint32_t b,bool alive)
{
 if(state==OFF)return;
 uint32_t ms=since(started);int was=state;
 state=OFF;ios6leo_gl_break=0;
 thread_call_cancel(timer);
 snprintf(lastReason,sizeof(lastReason),"%s (%u, %u) after %u ms, state was: %s",why,(unsigned)a,(unsigned)b,(unsigned)ms,stateName[was]);
 backs++;
 IOLog("IOS6LEO GL SWITCH back to Apple's renderer: %s\n",lastReason);
 if(alive&&runPid){killPid=runPid;thread_call_enter(killer);}
 runPid=0;
}
static void time_up(thread_call_param_t,thread_call_param_t)
{
 IOLockLock(lock);
 uint32_t ms=since(started);
 if(state==WANTED)back("backboardd was not started again",0,0,false);
 else if(state==STARTED)back("no right picture in time",pictures,0,true);
 else if(state==DRAWS){
  if(ms+200U>=SCREEN_SECONDS*1000U)back("nothing on the screen in time",pictures,0,true);
  else later(SCREEN_SECONDS*1000U-ms);
 }
 IOLockUnlock(lock);
}

/* ---- kern_exec.c: the strings of the new program are still in the kernel */
extern "C" void ios6leo_gl_exec(int pid,const char *path,char *env,const char *end)
{
 static const char name[]="CA_ENABLE_OGL=";const uint32_t n=sizeof(name)-1;
 if(!lock||state!=WANTED||strncmp(path,SERVER,sizeof(SERVER)))return;
 IOLockLock(lock);
 if(state==WANTED){
  for(char *s=env;s<end;s+=strlen(s)+1)if(!strncmp(s,name,n)&&s[n]=='0'&&!s[n+1])s[n]='1';        /* the first of two would win */
  state=STARTED;runPid=pid;started=mach_absolute_time();pictures=worst=0;later(FIRST_SECONDS*1000U);
  IOLog("IOS6LEO GL SWITCH backboardd %d starts with %s %s %s\n",pid,variable[0],variable[1],variable[2]);
 }
 IOLockUnlock(lock);
}
/* what is added to its variables; 0 = no more */
extern "C" const char *ios6leo_gl_env(int pid,unsigned n)
{
 return lock&&state==STARTED&&pid==runPid&&n<3U&&variable[n][0]?variable[n]:0;
}
extern "C" void ios6leo_gl_exit(int pid,int status)
{
 if(!lock||state==OFF||pid!=runPid||!pid)return;
 IOLockLock(lock);
 if(pid==runPid)back("backboardd ended",(uint32_t)status&0x7fU,(uint32_t)status>>8&0xffU,false);   /* signal, exit status */
 IOLockUnlock(lock);
}

/* for issetugid(): dyld shall keep the variable for the backboardd that the switch started, and for nothing else */
extern "C" int ios6leo_gl_owns(int pid)
{
 return lock&&state>=STARTED&&pid&&pid==runPid;
}

/* ---- the driver and the engine */
extern "C" void ios6leo_gl_failed(const char *why,uint32_t detail)
{
 if(!lock)return;
 IOLockLock(lock);if(state!=WANTED)back(why,detail,0,true);IOLockUnlock(lock);
}
extern "C" int ios6leo_gl_report(int pid,uint32_t kind,uint32_t a,uint32_t b)
{
 int r=-1;
 if(!lock)return r;
 IOLockLock(lock);
 if(state>=STARTED&&pid==runPid){
  r=0;
  switch(kind){
  case REPORT_GOOD:                                                /* a: something is on the full screen; b: pixels that differ from the CPU's, of a thousand */
   pictures++;if(b>worst)worst=b;
   if(a&&state!=GOOD){
    state=GOOD;thread_call_cancel(timer);
    IOLog("IOS6LEO GL SWITCH good: a full screen after %u ms, %u of 1000 pixels differ from the CPU's\n",(unsigned)since(started),(unsigned)b);
   }else if(state==STARTED){state=DRAWS;IOLog("IOS6LEO GL SWITCH first right picture after %u ms\n",(unsigned)since(started));}
   break;
  case REPORT_WRONG:back("wrong picture: of 1000 pixels differ, list",a,b,true);break;
  case REPORT_UNKNOWN:back("a drawing the engine does not know",a,b,true);break;
  case REPORT_FAILED:back("the engine does not get its lists drawn",a,b,true);break;
  default:r=-1;
  }
 }
 IOLockUnlock(lock);
 return r;
}

/* ---- serial: gpu ios on | soft | off | s; with leo_gl=2 also: on hang|crash|black|wrong|stuck, trace */
static bool take(const char *&s,const char *word)
{
 size_t n=strlen(word);while(*s==' ')s++;
 if(strncmp(s,word,n)||(s[n]&&s[n]!=' '))return false;
 s+=n;return true;
}
static bool file_there(const char *path)
{
 vnode_t v=0;
 if(vnode_lookup(path,0,&v,vfs_context_current()))return false;
 vnode_put(v);return true;
}
extern "C" int ios6leo_gl_switch_command(const char *s,char *text,unsigned size)
{
 int leo=0,pid=0,broken=0;bool trace=false,soft=false;
 (void)PE_parse_boot_argn("leo_gl",&leo,sizeof(leo));
 if(!lock&&(leo==1||leo==2)){                                      /* only the serial thread comes here first */
  if(!timer)timer=thread_call_allocate(time_up,0);
  if(!killer)killer=thread_call_allocate(kill_now,0);
  if(timer&&killer)lock=IOLockAlloc();
 }
 if(!lock){snprintf(text,size,"gpu ios: needs the boot arguments leo_gl=1 leo_gpu=1\n");return -1;}
 if(take(s,"off")){
  IOLockLock(lock);
  if(state==OFF)snprintf(text,size,"gpu ios is off already\n");
  else{back("asked for",0,0,true);snprintf(text,size,"gpu ios off: backboardd starts again with Apple's renderer\n");}
  IOLockUnlock(lock);return 0;
 }
 if(take(s,"on"))for(unsigned i=0;leo==2&&i<sizeof(breaks)/sizeof(*breaks);i++){if(take(s,breaks[i])){broken=(int)i+1;break;}}
 else if(take(s,"soft"))soft=true;
 else if(leo==2&&take(s,"trace"))soft=trace=true;
 else{
  IOLockLock(lock);
  snprintf(text,size,"gpu ios: %s; backboardd=%d on=%u back=%u right pictures=%u worst=%u of 1000; ready=%d\nlast way back: %s\nusage: gpu ios on|soft|off|s\n",
   stateName[state],runPid,(unsigned)runs,(unsigned)backs,(unsigned)pictures,(unsigned)worst,ios6leo_gl_ready(),lastReason);
  IOLockUnlock(lock);return 0;
 }
 while(*s==' ')s++;
 if(*s){snprintf(text,size,"usage: gpu ios on|soft|off|s\n");return -1;}
 if(!ios6leo_gl_ready()){snprintf(text,size,"gpu ios: the GPU driver is not there or has given up; nothing changed\n");return -1;}
 if(!file_there(ENGINE)){snprintf(text,size,"gpu ios: " ENGINE " is not on the card; nothing changed\n");return -1;}
 (void)proc_iterate(1,find_server,&pid,0,0);
 if(!pid){snprintf(text,size,"gpu ios: backboardd does not run; nothing changed\n");return -1;}
 IOLockLock(lock);
 if(state!=OFF){IOLockUnlock(lock);snprintf(text,size,"gpu ios is on already\n");return -1;}
 bzero(variable,sizeof(variable));
 snprintf(variable[0],sizeof(variable[0]),"HD2_GL=%s",soft?"soft":"gpu");
 snprintf(variable[1],sizeof(variable[1]),"DYLD_INSERT_LIBRARIES=" ENGINE);       /* no gaps: ios6leo_gl_env ends at the first empty one */
 if(trace)snprintf(variable[2],sizeof(variable[2]),"HD2_GL_INCOMPLETE=yes");
 if(broken>1)snprintf(variable[2],sizeof(variable[2]),"HD2_GL_BREAK=%s",breaks[broken-1]);
 ios6leo_gl_break=broken==1;
 state=WANTED;runPid=0;runs++;started=mach_absolute_time();later(FIRST_SECONDS*1000U);
 IOLockUnlock(lock);
 end_server(pid);
 snprintf(text,size,"gpu ios: backboardd %d ended, it starts again with %s; without a right picture in %u s it goes back by itself\n",pid,variable[0],(unsigned)FIRST_SECONDS);
 return 0;
}
#endif
