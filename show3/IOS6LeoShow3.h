/* "fps async 2": two staging buffers, three outputs. Part of IOS7LeoDisplay.cpp, needs the boot argument leo_show3=1.
 * SwapEnd copies into a free staging buffer and returns; the thread scales while the picture before still waits for the panel.
 * No picture is dropped or reordered. If anything fails, the newest picture is shown the ordinary way and the pictures after it
 * go the ordinary way until one worked there (asyncDegraded), as with "fps async 1".
 * asyncBusy = something is on its way. Order of the locks: presentationLock, primaryLock, asyncLock. */
extern "C" {
int ios6leo_ppp_prepare3(void);
const uint8_t *ios6leo_ppp_stage_slot(unsigned);
const uint8_t *ios6leo_ppp_stage_copy3(unsigned,const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
void ios6leo_show3_watch(void);
int ios6leo_show3_ready(void);
int ios6leo_show3_poll(void);
int ios6leo_show3_scale(unsigned,uint32_t,const uint8_t **);
int ios6leo_show3_wait(void);
int ios6leo_show3_kick(const uint8_t *);
uint32_t ios6leo_show3_dones(uint64_t *,uint64_t *);
void ios6leo_show3_counters(uint32_t [14]);
}
enum { SLOT_FREE, SLOT_COPYING, SLOT_WAITING, SLOT_SCALING };
static struct { uint32_t state,format,number; uint64_t begin; } slots[2];   /* asyncLock; the thread sleeps on slots[0], SwapEnd on slots[1] */
static uint32_t slotNumber,show3Recovered,show3Lit,show3LitLongest;
static bool show3Reserved,show3Worker;

static int ios7lab_show3_next(void)                                    /* under asyncLock: the older waiting picture or -1 */
{
    int s=-1;
    for(int i=0;i<2;i++)if(slots[i].state==SLOT_WAITING&&(s<0||(int32_t)(slots[i].number-slots[s].number)<0))s=i;
    return s;
}
static void ios7lab_show3_idle(void)
{
    IOLockLock(primaryLock);IOLockLock(asyncLock);
    if(asyncMode==2&&slots[0].state==SLOT_FREE&&slots[1].state==SLOT_FREE){ /* in mode 1 asyncBusy belongs to the other thread */
        scanoutInFlight=false;asyncBusy=false;IOLockWakeup(asyncLock,&asyncBusy,false);
    }
    IOLockUnlock(asyncLock);IOLockUnlock(primaryLock);
}
static void ios7lab_show3_recover(void)
{
    IOLockLock(asyncLock);
    asyncDegraded=true;++show3Recovered;
    IOLockWakeup(asyncLock,&slots[1],false);                            /* SwapEnd: do not wait for a buffer any more */
    while(slots[0].state==SLOT_COPYING||slots[1].state==SLOT_COPYING)IOLockSleep(asyncLock,&slots[0],THREAD_UNINT);
    int s=(int32_t)(slots[1].number-slots[0].number)>0?1:0;             /* the newest; its buffer was not written since */
    IOLockUnlock(asyncLock);
    const uint8_t *pixels=ios6leo_ppp_stage_slot((unsigned)s);uint64_t completed=0;bool ok=false;
    for(int i=0;i<2&&!ok;i++){
        IOSleep(50);completed=0;
        ok=ios7leo_display_present_with_source_release(pixels,614400U,1280U,slots[s].format,320U,480U,&completed,0,0)!=0;
    }
    if(ok){IOLockLock(primaryLock);scanoutSequence=completed;IOLockUnlock(primaryLock);}
    ios7lab_fps_present(mach_absolute_time()-slots[s].begin,ok);
    IOLockLock(asyncLock);
    slots[0].state=slots[1].state=SLOT_FREE;asyncShown=asyncGiven;
    IOLockUnlock(asyncLock);
}
static void ios7lab_show3_thread(void *,wait_result_t)
{
    bool panel=false;                                                   /* one is kicked and not yet seen on the panel */
    uint64_t panelBegin=0;uint32_t seen=ios6leo_show3_dones(0,0);
    for(;;){
        if(!panel)ios7lab_show3_idle();
        IOLockLock(asyncLock);
        int s=ios7lab_show3_next();
        if(s<0&&!panel){
            if(asyncMode!=2||!asyncBusy||slots[0].state==SLOT_COPYING||slots[1].state==SLOT_COPYING)IOLockSleep(asyncLock,&slots[0],THREAD_UNINT);
            IOLockUnlock(asyncLock);continue;
        }
        uint64_t begin=0;uint32_t format=0;
        if(s>=0){slots[s].state=SLOT_SCALING;begin=slots[s].begin;format=slots[s].format;}
        IOLockUnlock(asyncLock);
        const uint8_t *picture=0;bool ok;
        if(s<0)ok=ios6leo_show3_poll()>=0;
        else{
            ok=ios6leo_show3_scale((unsigned)s,format,&picture)!=0;
            if(ok){
                IOLockLock(asyncLock);slots[s].state=SLOT_FREE;IOLockWakeup(asyncLock,&slots[1],true);IOLockUnlock(asyncLock);
                ok=ios6leo_show3_wait()!=0;
            }
        }
        uint64_t at=0,number=0;uint32_t n=ios6leo_show3_dones(&at,&number);
        if(n!=seen&&panel){
            panel=false;
            IOLockLock(primaryLock);scanoutSequence=number;IOLockUnlock(primaryLock);
            ios7lab_fps_present(at-panelBegin,true);
            IOLockLock(asyncLock);++asyncShown;IOLockUnlock(asyncLock);
        }
        seen=n;
        if(ok&&picture){ok=ios6leo_show3_kick(picture)!=0;if(ok){panel=true;panelBegin=begin;}}
        if(!ok){ios7lab_show3_recover();panel=false;seen=ios6leo_show3_dones(0,0);}
        else if(panel&&s<0)IOSleep(1);
    }
}
/* SwapEnd, under presentationLock and asyncLock: a staging buffer to copy into, or -1 = take the ordinary way */
static int ios7lab_show3_slot(void)
{
    bool waited=false;
    for(;;){
        if(asyncDegraded||!ios6leo_show3_ready())return -1;
        for(int i=0;i<2;i++)if(slots[i].state==SLOT_FREE){slots[i].state=SLOT_COPYING;return i;}
        if(!waited){waited=true;++fpsStats[13];}
        IOLockSleep(asyncLock,&slots[1],THREAD_UNINT);
    }
}
static void ios7lab_show3_give(int s,bool filled,uint32_t format,uint64_t begin)
{
    IOLockLock(asyncLock);
    if(filled){slots[s].format=format;slots[s].begin=begin;slots[s].number=++slotNumber;slots[s].state=SLOT_WAITING;asyncBusy=true;++asyncGiven;}
    else slots[s].state=SLOT_FREE;
    IOLockWakeup(asyncLock,&slots[0],true);
    IOLockUnlock(asyncLock);
}
/* Before the light goes on: the pictures handed over up to now are on the panel, or 100 ms are over. */
extern "C" void ios6leo_show3_settle(void)
{
    if(!show3Reserved||!asyncEnabled)return;
    const uint32_t want=asyncGiven;const uint64_t begin=mach_absolute_time();
    if((int32_t)(asyncShown-want)>=0)return;
    uint32_t us;
    do{IOSleep(1);us=ios7lab_abs_us(mach_absolute_time()-begin);}while((int32_t)(asyncShown-want)<0&&us<100000U);
    ++show3Lit;if(us>show3LitLongest)show3LitLongest=us;
}
/* out[0..13] the counters of leo_show3_watch.h, 14 what "fps async" is set to, 15 pictures rescued by the ordinary way,
 * 16 times the light waited, 17 the longest of them in us. Returns 0 without leo_show3=1 */
extern "C" int ios6leo_show3_stats(uint32_t out[18])
{
    if(!show3Reserved)return 0;
    ios6leo_show3_counters(out);
    out[14]=(uint32_t)asyncMode;out[15]=show3Recovered;out[16]=show3Lit;out[17]=show3LitLongest;
    return 1;
}
static void ios7lab_show3_init(void)
{
    if(leoWidth!=320U||!ios6leo_ppp_prepare3())return;
    show3Reserved=true;ios6leo_show3_watch();
}
