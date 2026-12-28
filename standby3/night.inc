/* ---- the night report, LEONIGHT. The key timer only wakes the thread; the thread does the work and sleeps for good otherwise. */
extern "C" {
struct leo_task_run {int pid;uint32_t switches;uint64_t ns;};
unsigned int leo_task_runs(struct leo_task_run *out,unsigned int max); /* task.c */
void proc_name(int pid,char *buf,int size);
}
enum {LEO_NIGHT_TASKS=96,LEO_NIGHT_KEPT=12,LEO_NIGHT_TOP=10};
#define LEO_NIGHT_MIN (300ULL*LEO_SB_S)
struct LeoNightPoint {uint64_t ns,idle[4],gaugeNs;uint32_t irqs,polls[LEO_SB_POLLERS],acr,mv;};
struct LeoNightTop {char name[17];uint32_t switches,ms;};
struct LeoNight {LeoNightPoint from,to;uint32_t mask,slow;bool cable;LeoNightTop top[LEO_NIGHT_TOP];};
static LeoNightPoint leoNightBegin,leoNightEnd;
static struct leo_task_run leoNightRuns[2][LEO_NIGHT_TASKS];static unsigned leoNightRunCount;
static LeoNight leoNights[LEO_NIGHT_KEPT];static volatile unsigned leoNightCount;
static uint32_t leoNightWork,leoNightMask,leoNightSlow,leoNightSlowSeen;   /* leoSbLock */
static volatile uint32_t leoNightMv,leoNightAcr,leoNightDark;static volatile uint64_t leoNightGaugeNs;
static volatile bool leoNightCable,leoNightReady,leoNightBusy;
static uint32_t leo_sb_used(uint32_t from,uint32_t to);static unsigned leo_sb_ma(uint32_t counts,uint32_t seconds); /* below */
static void leo_night_point(LeoNightPoint *p,uint64_t now)
{
 uint32_t timer[16];bzero(p,sizeof(*p));p->ns=now;ios6leo_sb_idle_stats(p->idle);Leo_timer_stats(timer);p->irqs=timer[10];
 for(unsigned i=0;i<LEO_SB_POLLERS;i++)p->polls[i]=leoSbPolls[i];
 p->gaugeNs=leoNightGaugeNs;p->acr=leoNightAcr;p->mv=leoNightMv;
}
static void leo_night_say(const LeoNight *n,unsigned number,void (*emit)(const char *))
{
 static const char *const who[7]={"usb","keys","touch","wifi","log","photo-import","storage"};
 char text[320];
 const uint64_t ns=n->to.ns-n->from.ns,asleep=n->to.idle[1]-n->from.idle[1];
 const uint32_t s=(uint32_t)(ns/LEO_SB_S)?(uint32_t)(ns/LEO_SB_S):1U,wakes=(uint32_t)(n->to.idle[0]-n->from.idle[0]);
 const uint32_t part=ns?(uint32_t)(asleep*1000ULL/ns):0U,awake=ns>asleep?(uint32_t)((ns-asleep)/LEO_SB_S):0U;
 snprintf(text,sizeof(text),"LEONIGHT %u: screen off %u h %u min %u s; processor asleep %u.%u%%, awake %u s in all, %u wake-ups (%u a second), %u timer irqs\n",
  number,(unsigned)(s/3600U),(unsigned)(s/60U%60U),(unsigned)(s%60U),(unsigned)(part/10U),(unsigned)(part%10U),(unsigned)awake,
  (unsigned)wakes,(unsigned)(wakes/s),(unsigned)(n->to.irqs-n->from.irqs));
 emit(text);
 snprintf(text,sizeof(text),"LEONIGHT %u: saving switches=%u, slow clock used %u times, cable %s\n",number,(unsigned)n->mask,(unsigned)n->slow,n->cable?"was in":"out");
 emit(text);
 if(n->from.gaugeNs&&n->to.gaugeNs>n->from.gaugeNs){
  const uint32_t used=leo_sb_used(n->from.acr,n->to.acr),gs=(uint32_t)((n->to.gaugeNs-n->from.gaugeNs)/LEO_SB_S);
  snprintf(text,sizeof(text),"LEONIGHT %u: battery %u mV -> %u mV, used %u mAh in %u min, %u mA on average%s\n",number,(unsigned)n->from.mv,(unsigned)n->to.mv,
   (unsigned)((uint64_t)used*3956ULL/10000ULL),(unsigned)(gs/60U),leo_sb_ma(used,gs),n->cable?" (means nothing, the cable was in)":"");
 }else snprintf(text,sizeof(text),"LEONIGHT %u: battery: no two readings\n",number);
 emit(text);
 int at=snprintf(text,sizeof(text),"LEONIGHT %u: looks of our drivers:",number);
 for(unsigned i=0;i<LEO_SB_POLLERS&&i<7U&&at>0&&at<(int)sizeof(text)-40;i++)
  at+=snprintf(text+at,sizeof(text)-(size_t)at," %s %u",who[i],(unsigned)(n->to.polls[i]-n->from.polls[i]));
 if(at>0&&at<(int)sizeof(text)-2){text[at]='\n';text[at+1]=0;}
 emit(text);
 for(unsigned i=0;i<LEO_NIGHT_TOP&&n->top[i].name[0];i++){
  snprintf(text,sizeof(text),"LEONIGHT %u: %-16s switched to %u times, ran %u ms\n",number,n->top[i].name,(unsigned)n->top[i].switches,(unsigned)n->top[i].ms);
  emit(text);
 }
}
static void leo_night_log(const char *text){IOLog("%s",text);}
static void leo_night_end(uint32_t mask,uint32_t slow)
{
 struct leo_task_run *runs=leoNightRuns[1];
 const unsigned count=leo_task_runs(runs,LEO_NIGHT_TASKS);LeoNight *n=&leoNights[leoNightCount%LEO_NIGHT_KEPT];
 bzero(n,sizeof(*n));n->from=leoNightBegin;n->to=leoNightEnd;n->mask=mask;n->slow=slow;n->cable=leoNightCable;
 for(unsigned i=0;i<count;i++)for(unsigned k=0;k<leoNightRunCount;k++){     /* a program that began later counts from its own start */
  const struct leo_task_run *b=&leoNightRuns[0][k];
  if(b->pid!=runs[i].pid)continue;
  if(b->switches<=runs[i].switches&&b->ns<=runs[i].ns){runs[i].switches-=b->switches;runs[i].ns-=b->ns;}
  break;
 }
 for(unsigned t=0;t<LEO_NIGHT_TOP;t++){
  struct leo_task_run *best=0;LeoNightTop *to=&n->top[t];
  for(unsigned i=0;i<count;i++)if(runs[i].switches&&(!best||runs[i].ns>best->ns))best=&runs[i];
  if(!best)break;
  if(best->pid)proc_name(best->pid,to->name,(int)sizeof(to->name));else strlcpy(to->name,"kernel",sizeof(to->name));
  to->name[sizeof(to->name)-1U]=0;if(!to->name[0])strlcpy(to->name,"?",sizeof(to->name));
  to->switches=best->switches;to->ms=(uint32_t)(best->ns/1000000ULL);best->switches=0;
 }
 OSMemoryBarrier();++leoNightCount;
 leo_night_say(n,leoNightCount,leo_night_log);
}
static void leo_night_thread(void *,wait_result_t)
{
 IOLockLock(leoSbLock);
 for(;;){
  leoNightBusy=false;
  while(!leoNightWork)(void)IOLockSleep(leoSbLock,(void *)&leoNightWork,THREAD_UNINT);
  const uint32_t work=leoNightWork,mask=leoNightMask,slow=leoNightSlow;leoNightWork=0;leoNightBusy=true;
  IOLockUnlock(leoSbLock);
  if(work==2U)leo_night_end(mask,slow);else leoNightRunCount=leo_task_runs(leoNightRuns[0],LEO_NIGHT_TASKS);
  IOLockLock(leoSbLock);
 }
}
/* From the key timer: a look at two words, unless the screen has just changed. */
static void leo_night_tick(void)
{
 const uint32_t dark=ios6leo_display_is_dark()!=0?1U:0U;
 if(dark&&leoSbCable!=0U)leoNightCable=true;
 if(dark==leoNightDark||!leoNightReady)return;
 const uint64_t now=mach_absolute_time();
 leoNightDark=dark;ios6leo_sb_active=dark;                    /* the counters of the idle loop run at every level */
 IOLockLock(leoSbLock);
 if(leoNightWork||leoNightBusy){if(dark)leoNightBegin.ns=0;}  /* the last report is still being made: this darkness is not counted */
 else if(dark){
  leoNightMask=leoSbMask;leoNightCable=leoSbCable!=0U;leoNightSlowSeen=leoSbClockDown;leo_night_point(&leoNightBegin,now);
  leoNightWork=1U;IOLockWakeup(leoSbLock,(void *)&leoNightWork,true);
 }else if(leoNightBegin.ns&&now-leoNightBegin.ns>=LEO_NIGHT_MIN){
  leo_night_point(&leoNightEnd,now);leoNightSlow=leoSbClockDown-leoNightSlowSeen;
  leoNightWork=2U;IOLockWakeup(leoSbLock,(void *)&leoNightWork,true);
 }
 IOLockUnlock(leoSbLock);
}
static void leo_night_start(void)
{
 thread_t t=THREAD_NULL;
 if(leoSbLock&&kernel_thread_start(leo_night_thread,0,&t)==KERN_SUCCESS){thread_deallocate(t);leoNightReady=true;}
}
