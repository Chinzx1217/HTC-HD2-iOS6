#ifndef IOS6_LEO_CAMERA_TEST_H
#define IOS6_LEO_CAMERA_TEST_H
/* The camera test of the settings page: kern.leocamtest (leo_camtest.h, bsd/kern/kern_exec.c). Included once by IOS7LeoHIDTouch.cpp
 * behind IOS6LeoCameraDevice.h. The steps are those of the serial command "camera", through the same ios6leo_camera_run.
 * Nothing runs at boot. The card is read when the state is asked for the first time. Own code. */
#include "leo_camtest.h"
extern "C" int ios6leo_save_io(unsigned op,uint32_t sector,uint8_t *bytes,uint32_t *sectors);

typedef char LeoCamTestSamePicture[LEO_CAMTEST_PART*LEO_CAMTEST_PARTS==CAM_ROW*CAM_H?1:-1];
typedef char LeoCamTestOneSector[sizeof(struct leo_camtest_record)<=512?1:-1];

static volatile UInt32 ctBusy;                                      /* a step runs, or somebody writes; not the readers of the state */
static volatile UInt32 ctCard;                                      /* LEO_CARD_..., 100 = just being asked */
static volatile bool ctLeave;
static unsigned ctStep,ctResult,ctWhy,ctPassed,ctGood,ctWhole,ctTried,ctEdge;static bool ctRestart;
static struct leo_camtest_record ctRecord;

static uint32_t ct_sum(const struct leo_camtest_record *r)
{const uint8_t *p=(const uint8_t *)r;uint32_t h=2166136261U;for(unsigned i=0;i<sizeof(*r)-sizeof(r->check);i++)h=(h^p[i])*16777619U;return h;}
/* where the record is; 0 = no place: no file, not readable, or the settings reach that far */
static uint32_t ct_place(uint8_t *sector)
{
 uint32_t sectors=0,head[3];
 if(ios6leo_save_io(0,0,sector,&sectors)||sectors<64U)return 0;
 const uint32_t half=1U+(sectors-1U)/2U;                            /* second half of the settings: magic, sequence, packed bytes */
 if(ios6leo_save_io(1,half,sector,&sectors))return 0;
 bcopy(sector,head,sizeof(head));
 if(head[0]==0x31564153U&&(head[2]>=sectors*512U||half+1U+(head[2]+511U)/512U>sectors-3U))return 0;
 return sectors-3U;
}
static bool ct_write(void)                                          /* true = it is on the card, read back by the driver */
{
 uint8_t *s=(uint8_t *)IOMalloc(512);if(!s)return false;
 uint32_t sectors=0,at=ct_place(s);bool ok=false;
 if(at){
  ctRecord.magic=LEO_CAMTEST_MAGIC;ctRecord.version=LEO_CAMTEST_VERSION;ctRecord.keep=LEO_CAMTEST_KEEP;ctRecord.check=ct_sum(&ctRecord);
  bzero(s,512);bcopy(&ctRecord,s,sizeof(ctRecord));ok=!ios6leo_save_io(2,at,s,&sectors);
 }
 IOFree(s,512);ctCard=ok?(UInt32)LEO_CARD_GOOD:(UInt32)LEO_CARD_NO;return ok;
}
static void ct_load(void)                                           /* once in a start */
{
 if(!OSCompareAndSwap(LEO_CARD_NOT_ASKED,100,&ctCard))return;
 uint8_t *s=(uint8_t *)IOMalloc(512);uint32_t sectors=0,at=s?ct_place(s):0;
 const bool read=at&&!ios6leo_save_io(1,at,s,&sectors);
 if(read){
  struct leo_camtest_record r;bcopy(s,&r,sizeof(r));
  if(r.magic==LEO_CAMTEST_MAGIC&&r.version==LEO_CAMTEST_VERSION&&r.check==ct_sum(&r)&&r.runs<LEO_CS_END&&r.stopped<LEO_CS_END&&r.edge<4U){
   if(r.runs){r.stopped=r.runs;r.passed=0;}                         /* it began and never ended */
   r.runs=0;ctRecord=r;
#if LEO_CAMTEST_KEEP
   if(r.passed&&r.keep&&!r.stopped&&camEdges<0){ctEdge=r.edge;camEdges=(int)r.edge;camFound=true;} /* only the permission; cam_session looks for the chip itself */
#endif
  }
 }
 if(s)IOFree(s,512);
 OSMemoryBarrier();ctCard=read?(UInt32)LEO_CARD_GOOD:(UInt32)LEO_CARD_NO;
}

static unsigned ct_quit(void *){return ctLeave?(unsigned)CAM_END_CLOSED:ios6leo_display_is_dark()?(unsigned)CAM_END_SCREEN_OFF:(unsigned)CAM_END_NONE;}
static const LeoCamTaker ctTaker={0,ct_quit,0,0,0};
static void ct_silent(const char *){}                               /* cam_say writes to the log by itself */

extern "C" int ios6leo_camtest_set(unsigned key,unsigned value);
static unsigned ct_reason(unsigned step)
{
 if(camStuck||camSeen.guard)return LEO_CW_RESTART;
 if(camSeen.nomemory)return LEO_CW_MEMORY;
 if(camSeen.at<1U)return LEO_CW_NO_CHIP;
 if(camSeen.at<2U)return LEO_CW_NO_CLOCK;
 if(camSeen.at<3U)return LEO_CW_NO_ANSWER;
 if(camSeen.at<4U)return LEO_CW_NO_SENSOR;
 return step==LEO_CS_COUNT?LEO_CW_NO_SIGNAL:camSeen.frames<3U?LEO_CW_NO_PICTURE:LEO_CW_BROKEN_PICTURE;
}
static void ct_thread(void *,wait_result_t)
{
 static const uint8_t stage[LEO_CS_APP]={0,1,5,2,3};                /* the numbers of ios6leo_camera_run */
 const unsigned step=ctStep;unsigned why=LEO_CW_NONE,result=LEO_CR_FAILED;
 int r=-1;
 for(unsigned i=0;i<50U&&r==-1&&!ctLeave;i++){                      /* -1: the app is just being switched off, 5 s at most */
  camTestTaker=&ctTaker;r=ios6leo_camera_run(stage[step],ctEdge,ct_silent);
  if(r==-1)IOSleep(100);
 }
 const bool left=ct_quit(0)!=0;
 if(ctLeave)(void)ios6leo_camtest_set(LEO_CK_FORGET,0);             /* the page is gone, nobody will ask for the picture */
 if(!r)result=LEO_CR_PASSED;
 else if(r==-1||(left&&!camStuck&&!camSeen.guard))result=LEO_CR_LEFT;
 else why=ct_reason(step);
 if(step==LEO_CS_COUNT){ctGood=r?0U:camSeen.good;ctWhole=r?0U:camSeen.whole;ctTried=0;}
 if(step==LEO_CS_RAW){ctTried|=1U<<ctEdge;if(result==LEO_CR_FAILED)camEdges=-1;}
 if(why==LEO_CW_RESTART){ctRestart=true;camEdges=-1;}               /* neither a test nor the app before a restart */
 if(result==LEO_CR_PASSED)ctPassed|=1U<<step;else ctPassed&=(1U<<step)-1U;
 ctRecord.runs=0;if(ctRecord.stopped==step||(ctRecord.stopped==LEO_CS_APP&&step==LEO_CS_RAW))ctRecord.stopped=0; /* it has ended, so the phone does not stand still there */
 if(step==LEO_CS_RAW){ctRecord.passed=result==LEO_CR_PASSED?1U:0U;ctRecord.edge=ctEdge;}
 if(!ct_write())IOLog("IOS6LEO CAMERA test: step %u has ended, but the card does not know it\n",step);
 IOLog("IOS6LEO CAMERA test: step %u result %u reason %u\n",step,result,why);
 ctWhy=why;OSMemoryBarrier();ctResult=result;ctBusy=0;
 thread_terminate_self();
}
static int ct_start(unsigned value)
{
 const unsigned step=value&15U,edge=value>>4&15U;const bool again=(value&LEO_CK_AGAIN)!=0;
 int allowed=0;
 if(value>=512U||step<LEO_CS_ID||step>LEO_CS_RAW||edge>3U||(edge&&step!=LEO_CS_RAW))return -1;
 if(!PE_parse_boot_argn("leo_camera",&allowed,sizeof(allowed))||allowed<=0||!leoAuxBusOwner)return -1;
 ct_load();
 if(!OSCompareAndSwap(0,1,&ctBusy))return -1;
 if(ctCard==100U||ctRestart||camStuck||(step>LEO_CS_ID&&!(ctPassed>>(step-1U)&1U))||(step==LEO_CS_RAW&&!(ctGood>>edge&1U))||
  (ctRecord.stopped==step&&!again)){ctBusy=0;return -1;}
 const struct leo_camtest_record before=ctRecord;
 ctRecord.runs=step;ctRecord.passed=0;
 if(!ct_write()){ctRecord=before;ctBusy=0;return -1;}                /* cannot be written down: it does not begin */
 ctPassed&=(1U<<step)-1U;                                           /* what comes behind it has to be done again too */
 ctStep=step;ctEdge=edge;ctWhy=LEO_CW_NONE;ctLeave=false;OSMemoryBarrier();ctResult=LEO_CR_RUNS;
 thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(ct_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS){thread_deallocate(t);return 0;}
 ctRecord=before;(void)ct_write();ctResult=LEO_CR_FAILED;ctWhy=LEO_CW_MEMORY;ctBusy=0;return -1;
}
extern "C" int ios6leo_camtest_set(unsigned key,unsigned value)
{
 switch(key){
 case LEO_CK_START:return ct_start(value);
 case LEO_CK_STOP:ctLeave=true;return 0;
 case LEO_CK_FORGET:
  if(!OSCompareAndSwap(0,1,&camBusy))return -1;
  if(camKeep){bzero(camKeep,CAM_ROW*CAM_H);IOFree(camKeep,CAM_ROW*CAM_H);camKeep=0;}
  if(camThumb){bzero(camThumb,CAM_TW*CAM_TH);IOFree(camThumb,CAM_TW*CAM_TH);camThumb=0;}
  camKept=false;OSMemoryBarrier();camBusy=0;return 0;
 }
 return -1;
}
extern "C" int ios6leo_camtest_picture(unsigned part,uint8_t *out)   /* LEO_CAMTEST_PART bytes */
{
 if(part>=LEO_CAMTEST_PARTS||!out||!OSCompareAndSwap(0,1,&camBusy))return -1;
 const bool there=camKept&&camKeep;
 if(there)bcopy(camKeep+part*LEO_CAMTEST_PART,out,LEO_CAMTEST_PART);
 OSMemoryBarrier();camBusy=0;return there?0:-1;
}
extern "C" void ios6leo_camtest_state(struct leo_camtest_state *s)
{
 int allowed=0;
 bzero(s,sizeof(*s));s->version=LEO_CAMTEST_VERSION;s->keeps=LEO_CAMTEST_KEEP;
 if(!PE_parse_boot_argn("leo_camera",&allowed,sizeof(allowed))||allowed<=0||!leoAuxBusOwner)return;
 ct_load();
 s->have=1;s->result=ctResult;OSMemoryBarrier();s->step=ctStep;s->why=s->result==(unsigned)LEO_CR_FAILED?ctWhy:(unsigned)LEO_CW_NONE;
 s->passed=ctPassed;s->good=ctGood;s->whole=ctWhole;s->tried=ctTried;
 s->open=camFound&&camEdges>=0&&!camStuck?1U:0U;s->restart=ctRestart||camStuck?1U:0U;
 s->card=ctCard==100U?(unsigned)LEO_CARD_NOT_ASKED:(unsigned)ctCard;s->stopped=ctRecord.stopped;s->sum=camKept?camKeepSum:0U;
}
#if LEO_CAMTEST_KEEP
/* The app's own use is written down as well: if the phone stands still in it, the next start does not open the camera again. */
static bool ct_app_begins(void){ct_load();if(!OSCompareAndSwap(0,1,&ctBusy))return false;ctRecord.runs=LEO_CS_APP;if(ct_write())return true;ctRecord.runs=0;ctBusy=0;return false;}
static void ct_app_ended(void){ctRecord.runs=0;(void)ct_write();ctBusy=0;}
#endif
#endif
