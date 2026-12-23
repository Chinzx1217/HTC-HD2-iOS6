#if defined(BOARD_CONFIG_QSD8250_LEO)
/* HTC Leo (QSD8250) speaker PCM playback self-test: ios6leo_audio_beep().
 *
 * Polled, self-contained port of the playback path of the HTC Leo Android
 * kernel (tytung/android_kernel_htcleo-2.6.32 @52a4109e, arch/arm/mach-msm):
 *   smd.c / smd_private.h          SMEM items, SMD half channels, SMSM state
 *   qdsp6_1550/dal.c               DAL framing on the SMD stream channels
 *   qdsp6_1550/q6audio.c, dal_audio.h, dal_adie.h, dal_acdb.h
 *                                  AudioQdsp sessions, ADIE codec path, ACDB
 *   smd_rpcrouter.c, pmic.c        ONCRPC router + pm_lib speaker amplifier
 *   board-htcleo-audio.c           speaker enable sequence (PMIC, no I2C amp)
 *   clock-wince.c                  icodec RX clock through proc_comm
 * Reference copies: research/ios6-run45-audio-20261019/hardware/linux-reference.
 *
 * Nothing runs at boot and no interrupt is registered: the M2A interrupts
 * stay masked and every wait is a bounded 1 ms poll. Not an IOService and
 * not an iOS audio device. UNTESTED on the phone; QEMU exercises the
 * protocol only (with a synthetic SMEM image, work/tools/mk_qemu_smem.py).
 */
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <pexpert/pexpert.h>
#include <mach/vm_param.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include "IOS6LeoProcComm.h"
#include "IOS6LeoBackgroundThread.h"
#include "IOS6LeoAudio.h"
extern "C" void thread_terminate_self(void);

#define ALOG(fmt,args...) IOLog("IOS6LEO AUDIO " fmt "\n",##args)
#define SMEM_BYTES 0x100000U
#define MS 1000000ULL
/* smd_private.h */
enum{SMEM_CHANNEL_TABLE=13,SMEM_SMD_BASE=14,SMEM_SMSM_STATE=85,SMEM_SMD_FIFO_BASE=338};
enum{SS_CLOSED=0,SS_OPENING=1,SS_OPENED=2,SS_FLUSHING=3,SS_CLOSING=4};
enum{HC_STATE=0,HC_DSR=4,HC_CTS=5,HC_CD=6,HC_FHEAD=8,HC_FTAIL=9,HC_FSTATE=10,HC_TAIL=12,HC_HEAD=16};
enum{SMSM_INIT=1,SMSM_SMDINIT=8,SMSM_RPCINIT=0x20,SMSM_RESET=0x40,SMSM_RUN=0x100};
/* dal.c, dal.h, dal_audio.h, dal_adie.h, dal_acdb.h */
enum{DAL_DDI=0,DAL_ATTACH=1,DAL_DETACH=2,DAL_REPLY=0x80,DAL_ASYNC=0xc0,DAL_MAX=528};
enum{DAL_OP_OPEN=4,DAL_OP_CLOSE=5,DAL_OP_INFO=6};
enum{AUDIO_OP_OPEN=9,AUDIO_OP_WRITE=10,AUDIO_OP_READ=11,AUDIO_OP_IOCTL=12,AUDIO_OP_INIT=13,AUDIO_OP_CLOSE=14};
enum{ADIE_OP_SET_PATH=11,ADIE_OP_SET_FREQ_PLAN=14,ADIE_OP_PROCEED=15,ACDB_OP_IOCTL=9};
#define AUDIO_DAL_DEVICE 0x02000028U
#define ADIE_DAL_DEVICE 0x02000029U
#define ACDB_DAL_DEVICE 0x02000069U
#define CB_EVENT_COOKIE 0xC00CE13EU
#define EVT_OPEN 0x0108c0d6U
#define EVT_BUF_DONE 0x0108c0d8U
#define IOCTL_SWITCH_PREPARE 0x010815c4U
#define IOCTL_SWITCH_STANDBY 0x010815c5U
#define IOCTL_SWITCH_COMMIT 0x01075ee7U
#define IOCTL_SET_DEVICE_VOL 0x0107605cU
#define IOCTL_SET_CONFIG_TABLE 0x0108b6bfU
#define IOCTL_SESSION_START 0x010815c6U
#define IOCTL_STREAM_STOP 0x01075c54U
#define DEVICE_DEFAULT 0x01081679U
#define DEVICE_SPKR_MONO 0x01081513U
#define FORMAT_PCM 0x0103d2fdU
/* capture: dal_audio.h:348,625,667, dal_adie.h:51,102, q6audio_devices.h:177-185 */
#define IOCTL_SET_DEVICE_MUTE 0x0107605fU
#define DEVICE_HANDSET_MIC 0x0107ac8dU
#define ADIE_PATH_HANDSET_TX 0x010740f6U
enum{MIC_RATE=8000,MIC_BUFFER=1024,MIC_FILL=0x5a5a};
#define ADIE_PATH_SPEAKER_RX 0x010740fdU
/* headphones: dal_audio.h:639, dal_adie.h:56, q6audio_devices.h CAD 5 */
#define DEVICE_HEADSET_STEREO 0x0107ac8aU
#define ADIE_PATH_HEADSET_RX 0x010740fbU
/* earpiece: dal_audio.h:637, dal_adie.h:52; CAD 2, so ACDB table 602 */
#define DEVICE_HANDSET_SPKR 0x0107ac88U
#define ADIE_PATH_HANDSET_RX 0x010740f7U
#define ACDB_GET_DEVICE_TABLE 0x0108bb97U
/* smd_rpcrouter.h, pmic.c */
enum{RR_DATA=1,RR_HELLO=2,RR_BYE=3,RR_NEW_SERVER=4,RR_RESUME_TX=7};
#define RR_ROUTER 0xfffffffeU
#define RR_LOCAL_CID 0x4c454f01U
#define PMIC_PROG 0x30000061U
#define PMIC_VERS 0x00010001U
enum{PM_SPKR_EN_RIGHT_CHAN=32,PM_SPKR_EN_LEFT_CHAN=34,PM_SET_SPKR_CONFIGURATION=36,PM_SPKR_EN_MUTE=40,
     PM_SPKR_SET_MUX_HPF_CORNER_FREQ=47,PM_SPKR_EN_STEREO=50,PM_SPKR_SELECT_USB_WITH_HPF_20HZ=52,
     PM_SPKR_BYPASS_MUX=54,PM_SPKR_EN_HPF=56,PM_SPKR_EN_SINK_CURR=58,PM_SPKR_ADD_RIGHT_LEFT_CHAN=60,
     PM_SPKR_SET_GAIN=61,PM_SPKR_EN=62,PM_MIC_SET_VOLT=30};
enum{LEFT_SPKR=0,RIGHT_SPKR=1,SPKR_GAIN_PLUS12DB=7,SPKR_FREQ_0_76KHZ=10,MIC_VOLT_1_80V=2};
/* proc_comm.h / clock-wince.c: icodec_rx_clk is clock 50, 12.288 MHz = speed 9 */
enum{PCOM_CLK_REGIME_SEC_ENABLE=50,PCOM_CLK_REGIME_SEC_DISABLE=51,PCOM_CLK_REGIME_SEC_SEL_SPEED=58};
enum{PCM_RATE=44100,PCM_BUFFER=4096,ENG_QUEUE=4,DMA_BYTES=8192+4096*ENG_QUEUE,DMA_ACDB=0,DMA_PARAMS=4096,DMA_PCM=8192};

struct LeoChan{
 const char *name;uint32_t tx,rx,txd,rxd,size,edge,cid,pktLeft,accLen;
 bool packet,ready;uint8_t acc[2048];
};
struct LeoDal{LeoChan *ch;uint32_t local,remote,want,replyLen;bool waiting,got;uint8_t reply[512];};
struct LeoSession{LeoDal dal;uint32_t session,openStatus,bufDone;bool active,openDone;};

static IOLock *audioLock;
static IOMemoryDescriptor *smemDevice,*csrDevice,*gpioDevice;static IOMemoryMap *smemMap,*csrMap,*gpioMap;
static volatile uint8_t *smem;static volatile uint32_t *csr,*gpio1;
static IOBufferMemoryDescriptor *dmaMemory;static uint8_t *dmaVA;static uint32_t dmaPA;
static LeoChan chDsp,chModem,chRpc;
static LeoSession sDummy,sControl,sStream;static LeoDal dAcdb,dAdie;
static LeoDal *const dalClients[5]={&sDummy.dal,&sControl.dal,&sStream.dal,&dAcdb,&dAdie};
static LeoSession *const sessions[3]={&sDummy,&sControl,&sStream};
static bool q6Ready,acdbReady,rrHello,pmicFound,rpcGot;
static uint32_t tokenSeed,pmicPid,pmicCid,pmicVers,rrTx,rpcXid,rpcWant,rpcStatus;
static uint64_t rrLastControl;
static uint32_t last[8];

static inline void fence(void){__asm__ __volatile__("dsb sy":::"memory");}
static uint32_t sr32(uint32_t off){fence();uint32_t v=*(volatile uint32_t *)(smem+off);fence();return v;}
static void sw32(uint32_t off,uint32_t v){*(volatile uint32_t *)(smem+off)=v;fence();}
static uint8_t sr8(uint32_t off){fence();return smem[off];}
static void sw8(uint32_t off,uint8_t v){smem[off]=v;fence();}
static uint64_t now_ns(void){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint32_t getbe(const uint8_t *p){return (uint32_t)p[3]|(uint32_t)p[2]<<8|(uint32_t)p[1]<<16|(uint32_t)p[0]<<24;}
static void putbe(uint8_t *p,uint32_t v){p[3]=(uint8_t)v;p[2]=(uint8_t)(v>>8);p[1]=(uint8_t)(v>>16);p[0]=(uint8_t)(v>>24);}
static void fail_status(int v){last[1]=(uint32_t)v;}

/* ---- SMEM / SMD (smd.c:176-207,317-322,427-485,724-768,1005-1021) ---- */
static uint32_t smem_item(uint32_t id,uint32_t *size)
{
 *size=0;if(id>=512U)return 0;
 uint32_t e=0xd0U+id*16U;if(!sr32(e))return 0;
 uint32_t off=sr32(e+4),n=sr32(e+8);
 if(off<0x20d0U||off>=SMEM_BYTES||n>SMEM_BYTES-off||(off&3U))return 0;
 *size=n;return off;
}
static void chan_kick(LeoChan *c){csr[(0x400U+(c->edge?8U:0U)*4U)/4U]=1;fence();}
static bool chan_find(LeoChan *c,const char *name,uint32_t edge)
{
 uint32_t tsize=0,table=smem_item(SMEM_CHANNEL_TABLE,&tsize);
 if(!table||tsize<64U*32U)return false;
 for(uint32_t n=0;n<64;n++){
  uint32_t e=table+n*32U,ctype=sr32(e+24),i=0;
  if(!sr32(e+28)||(ctype&0xffU)!=edge)continue;
  for(;i<20;i++){uint8_t b=sr8(e+i);if(b!=(uint8_t)name[i])break;if(!b){i=20;break;}}
  if(i!=20)continue;
  uint32_t cid=sr32(e+20),ssz=0,fsz=0;if(cid>=64)return false;
  uint32_t st=smem_item(SMEM_SMD_BASE+cid,&ssz),fifo=smem_item(SMEM_SMD_FIFO_BASE+cid,&fsz);
  if(st&&ssz==40U&&fifo&&fsz>=64U&&!(fsz&(fsz-1U))){c->tx=st;c->rx=st+20U;c->txd=fifo;c->rxd=fifo+fsz/2U;c->size=fsz/2U;}
  else if(st&&ssz==16424U){c->tx=st;c->txd=st+20U;c->rx=st+8212U;c->rxd=st+8232U;c->size=8192U;last[2]|=LEO_AUDIO_F_V1_FIFO;}
  else{ALOG("channel %s cid=%u has no usable state/fifo state=%u fifo=%u",name,cid,ssz,fsz);return false;}
  uint32_t kind=ctype&0xf00U;
  c->packet=(name[0]=='D'&&name[1]=='A'&&name[2]=='L')?false:(kind==0x200U||(kind==0U&&(cid>4U||cid==1U)));
  c->name=name;c->edge=edge;c->cid=cid;c->pktLeft=0;c->accLen=0;c->ready=false;
  ALOG("channel %s edge=%u cid=%u fifo=%u packet=%u local=%u remote=%u",name,edge,cid,c->size,c->packet?1:0,sr32(c->tx),sr32(c->rx));
  return true;
 }
 ALOG("channel %s edge=%u not in the SMD allocation table",name,edge);
 return false;
}
static void chan_set_state(LeoChan *c,uint32_t state)
{
 uint8_t on=state==SS_OPENED?1:0;
 sw8(c->tx+HC_DSR,on);sw8(c->tx+HC_CTS,on);sw8(c->tx+HC_CD,on);
 sw32(c->tx+HC_STATE,state);sw8(c->tx+HC_FSTATE,1);chan_kick(c);
}
static bool chan_is_open(LeoChan *c)
{
 uint32_t r=sr32(c->rx+HC_STATE);
 return (r==SS_OPENED||r==SS_FLUSHING)&&sr32(c->tx+HC_STATE)==SS_OPENED;
}
static bool chan_open(LeoChan *c,const char *name,uint32_t edge,uint32_t timeoutMs)
{
 if(c->ready&&chan_is_open(c))return true;
 c->ready=false;
 if(!c->size&&!chan_find(c,name,edge))return false;
 uint32_t local=sr32(c->tx+HC_STATE);uint64_t start=now_ns();unsigned n=0;
 if(local!=SS_CLOSED&&local!=SS_CLOSING){
  /* Left open by an earlier owner in this boot: close first (smd_close). */
  chan_set_state(c,SS_CLOSED);
  while(sr32(c->rx+HC_STATE)==SS_OPENED&&now_ns()-start<200ULL*MS)IOSleep(1);
  start=now_ns();
 }
 sw32(c->rx+HC_TAIL,0);sw32(c->tx+HC_HEAD,0);
 chan_set_state(c,SS_OPENING);
 for(;;){
  uint32_t r=sr32(c->rx+HC_STATE);
  if(r==SS_OPENED||r==SS_FLUSHING)break;
  if(now_ns()-start>=(uint64_t)timeoutMs*MS){ALOG("channel %s did not open remote=%u",c->name,r);chan_set_state(c,SS_CLOSED);return false;}
  IOSleep(1);if((++n&31U)==0)chan_kick(c);
 }
 chan_set_state(c,SS_OPENED);c->pktLeft=0;c->accLen=0;c->ready=true;
 return true;
}
/* Drain the receive ring into the software accumulator (packet headers
 * removed). Returns true when bytes moved. */
static bool chan_pump(LeoChan *c)
{
 if(!c->ready)return false;
 uint32_t mask=c->size-1U;bool moved=false;
 for(unsigned pass=0;pass<64;pass++){
  uint32_t head=sr32(c->rx+HC_HEAD),tail=sr32(c->rx+HC_TAIL);
  if(head>=c->size||tail>=c->size){ALOG("channel %s bad ring index head=%u tail=%u",c->name,head,tail);c->ready=false;return false;}
  uint32_t avail=(head-tail)&mask;if(!avail)break;
  if(c->packet&&!c->pktLeft){
   if(avail<20U)break;
   uint8_t h[20];for(uint32_t i=0;i<20;i++)h[i]=smem[c->rxd+((tail+i)&mask)];
   c->pktLeft=get32(h);sw32(c->rx+HC_TAIL,(tail+20U)&mask);moved=true;continue;
  }
  uint32_t n=avail,room=(uint32_t)sizeof(c->acc)-c->accLen;
  if(c->packet&&n>c->pktLeft)n=c->pktLeft;
  if(n>room)n=room;
  if(!n)break;
  for(uint32_t i=0;i<n;i++)c->acc[c->accLen+i]=smem[c->rxd+((tail+i)&mask)];
  fence();c->accLen+=n;if(c->packet)c->pktLeft-=n;
  sw32(c->rx+HC_TAIL,(tail+n)&mask);moved=true;
 }
 if(sr8(c->rx+HC_FHEAD))sw8(c->rx+HC_FHEAD,0);
 if(sr8(c->rx+HC_FTAIL))sw8(c->rx+HC_FTAIL,0);
 if(sr8(c->rx+HC_FSTATE))sw8(c->rx+HC_FSTATE,0);
 if(moved){sw8(c->tx+HC_FTAIL,1);chan_kick(c);}
 return moved;
}
/* Whole message or nothing; the head is published once. */
static bool chan_send(LeoChan *c,const uint8_t *p,uint32_t n)
{
 if(!c->ready)return false;
 uint32_t mask=c->size-1U,total=n+(c->packet?20U:0U),head=0,tail=0;uint64_t start=now_ns();
 if(total>=c->size)return false;
 for(;;){
  if(!chan_is_open(c)){ALOG("channel %s closed by the remote side",c->name);c->ready=false;return false;}
  head=sr32(c->tx+HC_HEAD);tail=sr32(c->tx+HC_TAIL);
  if(head>=c->size||tail>=c->size){c->ready=false;return false;}
  if(mask-((head-tail)&mask)>=total)break;
  if(now_ns()-start>=250ULL*MS){ALOG("channel %s transmit ring full",c->name);return false;}
  chan_kick(c);IOSleep(1);
 }
 if(c->packet){
  uint8_t h[20];for(unsigned i=0;i<20;i++)h[i]=0;put32(h,n);
  for(uint32_t i=0;i<20;i++)smem[c->txd+((head+i)&mask)]=h[i];
  head=(head+20U)&mask;
 }
 for(uint32_t i=0;i<n;i++)smem[c->txd+((head+i)&mask)]=p[i];
 fence();sw32(c->tx+HC_HEAD,(head+n)&mask);sw8(c->tx+HC_FHEAD,1);chan_kick(c);
 return true;
}
static void acc_drop(LeoChan *c,uint32_t n)
{
 for(uint32_t i=n;i<c->accLen;i++)c->acc[i-n]=c->acc[i];
 c->accLen-=n;
}

/* ---- DAL (dal.c:33-65,194-286,333-405; events q6audio.c:1078-1159) ---- */
static void audio_event(const uint8_t *b,uint32_t n)
{
 if(n<32U||get32(b)!=CB_EVENT_COOKIE){ALOG("event ignored bytes=%u cookie=%x",n,n>=4U?get32(b):0U);return;}
 uint32_t session=get32(b+20),id=get32(b+24),status=get32(b+28);
 for(unsigned i=0;i<3;i++){
  LeoSession *s=sessions[i];if(!s->active||s->session!=session)continue;
  if(id==EVT_OPEN){s->openStatus=status;s->openDone=true;}
  else if(id==EVT_BUF_DONE){s->bufDone++;if(status)ALOG("buffer done status=%x",status);}
  else if(status)ALOG("event session=%u id=%x status=%x",session,id,status);
  return;
 }
 ALOG("event for unknown session=%u id=%x",session,id);
}
static void dal_dispatch(LeoChan *c)
{
 while(c->accLen>=16U){
  uint32_t w0=get32(c->acc),len=w0&0xffffU;
  if(len<16U||len>DAL_MAX){ALOG("DAL %s lost framing word=%x",c->name,w0);c->accLen=0;c->ready=false;return;}
  if(c->accLen<len)return;
  uint32_t msgid=get32(c->acc+4)>>24,from=get32(c->acc+8),to=get32(c->acc+12),blen=len-16U;
  LeoDal *d=0;
  for(unsigned i=0;i<5;i++)if(dalClients[i]->ch==c&&dalClients[i]->local&&dalClients[i]->local==to)d=dalClients[i];
  if(!d)ALOG("DAL %s message for unknown client %x msgid=%x",c->name,to,msgid);
  else if(msgid==DAL_ASYNC)audio_event(c->acc+16,blen);
  else if(d->waiting&&msgid==d->want){
   if(!d->remote)d->remote=from;
   for(uint32_t i=0;i<blen;i++)d->reply[i]=c->acc[16U+i];
   d->replyLen=blen;d->got=true;d->waiting=false;
  }
  acc_drop(c,len);
 }
}
static void rr_dispatch(LeoChan *c);
static void service(void)
{
 for(unsigned pass=0;pass<8;pass++){
  bool moved=chan_pump(&chDsp);dal_dispatch(&chDsp);
  moved|=chan_pump(&chModem);dal_dispatch(&chModem);
  moved|=chan_pump(&chRpc);rr_dispatch(&chRpc);
  if(!moved)break;
 }
}
static bool wait_flag(const bool *flag,uint32_t timeoutMs)
{
 uint64_t start=now_ns();
 for(;;){service();if(*flag)return true;if(now_ns()-start>=(uint64_t)timeoutMs*MS)return false;IOSleep(1);}
}
/* Returns reply body length, or negative on send failure (-1) / timeout (-2). */
static int dal_raw(LeoDal *d,uint32_t msgid,uint32_t ddi,uint32_t proto,const uint8_t *body,uint32_t n)
{
 uint8_t frame[DAL_MAX];
 if(!d->ch||!d->ch->ready||!d->local||n>512U)return -1;
 put32(frame,(16U+n)|0x110000U);put32(frame+4,(ddi&0xffffU)|(proto&0xffU)<<16|msgid<<24);
 put32(frame+8,d->local);put32(frame+12,d->remote);
 for(uint32_t i=0;i<n;i++)frame[16U+i]=body[i];
 d->want=msgid|DAL_REPLY;d->got=false;d->replyLen=0;d->waiting=true;
 if(!chan_send(d->ch,frame,16U+n)){d->waiting=false;return -1;}
 if(!wait_flag(&d->got,2000)){d->waiting=false;ALOG("DAL %s call timed out msgid=%u ddi=%u proto=%u",d->ch->name,msgid,ddi,proto);return -2;}
 return (int)d->replyLen;
}
/* Returns the DDI status word (0 = success), or a negative transport code. */
static int dal_call(LeoDal *d,uint32_t ddi,uint32_t proto,const uint32_t *words,uint32_t bytes)
{
 int r=dal_raw(d,DAL_DDI,ddi,proto,(const uint8_t *)words,bytes);
 if(r<0)return r;if(r<4)return -3;
 return (int)get32(d->reply);
}
static int dal_f0(LeoDal *d,uint32_t ddi,uint32_t a){return dal_call(d,ddi,0,&a,4);}
static int dal_f1(LeoDal *d,uint32_t ddi,uint32_t a,uint32_t b){uint32_t w[2]={a,b};return dal_call(d,ddi,1,w,8);}
static int dal_f5(LeoDal *d,uint32_t ddi,const uint32_t *in,uint32_t bytes)
{
 uint32_t w[32],n=(bytes+3U)/4U;if(n>31U)return -1;
 w[0]=bytes;for(uint32_t i=0;i<n;i++)w[1U+i]=in[i];
 return dal_call(d,ddi,5,w,(1U+n)*4U);
}
static int dal_f6(LeoDal *d,uint32_t ddi,uint32_t cmd,const uint32_t *in,uint32_t bytes)
{
 uint32_t w[32],n=(bytes+3U)/4U;if(n>30U)return -1;
 w[0]=cmd;w[1]=bytes;for(uint32_t i=0;i<n;i++)w[2U+i]=in[i];
 return dal_call(d,ddi,6,w,(2U+n)*4U);
}
static bool dal_attach(LeoDal *d,LeoChan *c,uint32_t device,const char *name)
{
 uint8_t body[100];for(unsigned i=0;i<100;i++)body[i]=0;
 put32(body,device);
 if(name)for(unsigned i=0;i<63&&name[i];i++)body[4U+i]=(uint8_t)name[i];
 d->ch=c;d->remote=0;d->waiting=false;d->local=0x4c450000U+(++tokenSeed<<4);
 int r=dal_raw(d,DAL_ATTACH,0,0,body,100);
 if(r!=68||get32(d->reply)!=0||!d->remote){ALOG("DAL attach device=%x failed r=%d status=%x",device,r,r>=4?get32(d->reply):0U);fail_status(r);d->local=0;return false;}
 return true;
}
static void dal_detach(LeoDal *d)
{
 if(!d->local||!d->remote){d->local=0;return;}
 uint8_t body[4];put32(body,d->local);
 (void)dal_raw(d,DAL_DETACH,0,0,body,4);
 d->local=0;d->remote=0;
}
static int audio_ioctl(LeoSession *s,uint32_t cmd,const uint32_t *in,uint32_t bytes){return dal_f6(&s->dal,AUDIO_OP_IOCTL,cmd,in,bytes);}
/* audio_client_alloc(): attach "AudioQdsp", INIT {cookie,loc_evt,session,AARM}, INFO. */
static bool session_begin(LeoSession *s,uint32_t session)
{
 s->active=false;s->openDone=false;s->openStatus=0;s->bufDone=0;s->session=session;
 if(!dal_attach(&s->dal,&chDsp,AUDIO_DAL_DEVICE,"AudioQdsp"))return false;
 s->active=true;
 uint32_t info[4]={CB_EVENT_COOKIE,(session+1U)<<16,session,1U},olen=40;
 int r=dal_f5(&s->dal,AUDIO_OP_INIT,info,16);
 if(r){ALOG("session %u INIT failed %d",session,r);fail_status(r);dal_detach(&s->dal);s->active=false;return false;}
 (void)dal_call(&s->dal,DAL_OP_INFO,9,&olen,4);
 return true;
}
static void session_end(LeoSession *s){dal_detach(&s->dal);s->active=false;}

/* ---- ONCRPC router + pm_lib (smd_rpcrouter.c:143-182,395-537,621-742,826-950; pmic.c:167-301) ---- */
static unsigned rpcMissed;              /* pm_lib calls in a row without an answer */
static uint32_t rrLogged,rrCid=RR_LOCAL_CID;
/* Every router packet as hex: header words type,src,confirm,size,dst, then the
 * payload. The first 96 packets of a boot; server announcements are short. */
static void rr_log(const char *way,const uint8_t *m,uint32_t size)
{
 if(rrLogged>=96U)return;
 rrLogged++;
 char t[13*9+1];unsigned at=0;uint32_t words=(size+3U)/4U;if(words>13U)words=13U;
 for(uint32_t i=0;i<words;i++){
  uint32_t v=get32(m+32U+4U*i);
  t[at++]=' ';for(unsigned k=0;k<8;k++)t[at++]="0123456789abcdef"[(v>>(28U-4U*k))&15U];
 }
 t[at]=0;
 ALOG("rr%s t=%u %u:%x c=%u n=%u to %u:%x%s",way,get32(m+4),get32(m+8),get32(m+12),get32(m+16),size,get32(m+24),get32(m+28),t);
}
static bool rr_send(uint32_t type,uint32_t srcCid,uint32_t dstPid,uint32_t dstCid,uint32_t confirm,const uint8_t *payload,uint32_t n)
{
 uint8_t m[32+512];if(n>512U)return false;
 put32(m,1);put32(m+4,type);put32(m+8,1);put32(m+12,srcCid);put32(m+16,confirm);put32(m+20,n);put32(m+24,dstPid);put32(m+28,dstCid);
 for(uint32_t i=0;i<n;i++)m[32U+i]=payload[i];
 for(uint32_t i=n;i<512U&&(i&3U);i++)m[32U+i]=0;
 rr_log(">",m,n);
 return chan_send(&chRpc,m,32U+n);
}
static bool rr_control(uint32_t cmd,uint32_t a,uint32_t b)
{
 uint8_t p[20];for(unsigned i=0;i<20;i++)p[i]=0;
 put32(p,cmd);put32(p+4,a);put32(p+8,b);
 return rr_send(cmd,RR_ROUTER,0,RR_ROUTER,0,p,20);
}
static void rr_dispatch(LeoChan *c)
{
 while(c->accLen>=32U){
  uint32_t wire=get32(c->acc),size=get32(c->acc+20);
  if(wire!=1U||size>512U){ALOG("RPC router lost framing version=%x size=%u",wire,size);c->accLen=0;c->ready=false;return;}
  if(c->accLen<32U+size)return;
  uint8_t m[32+512];for(uint32_t i=0;i<32U+size;i++)m[i]=c->acc[i];
  for(uint32_t i=size;i<512U&&(i&3U);i++)m[32U+i]=0;
  acc_drop(c,32U+size);rr_log("<",m,size);
  uint32_t confirm=get32(m+16),dstPid=get32(m+24),dstCid=get32(m+28);const uint8_t *p=m+32;
  if(dstCid==RR_ROUTER){
   uint32_t cmd=size>=4U?get32(p):0U;rrLastControl=now_ns();
   if(cmd==RR_HELLO){
    last[2]|=LEO_AUDIO_F_HELLO_RX;
    if(!rrHello){rrHello=true;(void)rr_control(RR_HELLO,0,0);}
   }else if(cmd==RR_NEW_SERVER&&size>=20U){
    uint32_t prog=get32(p+4),vers=get32(p+8);
    /* Exact pmic.c version wins; otherwise the same major version. */
    if(prog==PMIC_PROG&&pmicVers!=PMIC_VERS&&(vers==PMIC_VERS||(vers&0xffff0000U)==(PMIC_VERS&0xffff0000U)||!pmicFound)){
     pmicVers=vers;pmicPid=get32(p+12);pmicCid=get32(p+16);pmicFound=true;
    }
   }else if(cmd==RR_RESUME_TX)rrTx=0;
  }else if(dstCid==rrCid&&size>=4U+24U){
   uint32_t pm=get32(p),flen=pm&0xffffU;const uint8_t *f=p+4;
   if(flen>size-4U)flen=size-4U;
   /* Only single-fragment replies are produced by pm_lib set calls. */
   if((pm&0xc0000000U)==0xc0000000U&&flen>=24U&&getbe(f+4)==1U&&getbe(f)==rpcWant&&!rpcGot){
    rpcStatus=(getbe(f+8)||getbe(f+20)||flen<28U)?0xffffffffU:getbe(f+24);rpcGot=true;
   }
  }
  if(confirm)(void)rr_control(RR_RESUME_TX,dstPid,dstCid);
 }
}
/* MAGLDR is a NAND-style boot: AMSS says HELLO after the channel opens, the
 * apps side answers HELLO and the modem then lists its servers. */
static void rr_restart(void);
static void rr_start(void)
{
 if(pmicFound&&chRpc.ready&&chan_is_open(&chRpc))return;
 pmicFound=false;pmicVers=0;rrHello=false;rrTx=0;
 if(!chan_open(&chRpc,"RPCCALL",0,1000))return;
 uint64_t start=now_ns();bool sent=false;rrLastControl=start;
 while(now_ns()-start<2000ULL*MS){
  service();
  if(pmicFound&&(pmicVers==PMIC_VERS||now_ns()-rrLastControl>100ULL*MS))break;
  if(!rrHello&&!sent&&now_ns()-start>500ULL*MS){sent=true;ALOG("no HELLO from the modem router; sending HELLO");(void)rr_control(RR_HELLO,0,0);}
  IOSleep(1);
 }
 if(pmicFound){last[2]|=LEO_AUDIO_F_PMIC_SERVER;last[6]=pmicPid<<16|(pmicCid&0xffffU);}
 if(pmicFound)rr_restart();
 ALOG("RPC router hello=%u pm_lib=%u vers=%x at %u:%x",rrHello?1:0,pmicFound?1:0,pmicVers,pmicPid,pmicCid);
}
/* Test only, leo_rr_bye=1. smd_rpcrouter.c:1355-1369: when MAGLDR starts the
 * system from the SD card (htcleo_is_nand_boot()==0) Linux ends the router
 * session the boot loader left behind with BYE and opens its own with HELLO. */
static void rr_restart(void)
{
 int enabled=0;(void)PE_parse_boot_argn("leo_rr_bye",&enabled,sizeof(enabled));
 if(!enabled)return;
 ALOG("RPC router: BYE + HELLO");
 rrTx=0;rrHello=true;(void)rr_control(RR_BYE,0,0);
 uint64_t start=now_ns();while(now_ns()-start<50ULL*MS){service();IOSleep(1);}
 (void)rr_control(RR_HELLO,0,0);
 start=now_ns();while(now_ns()-start<200ULL*MS){service();IOSleep(1);}
}
/* On the phone (23 Dec 2026) no pm_lib call was answered, yet the amplifier
 * played: the requests arrive, the replies do not. So: wait 80 ms for the first
 * two, then send the rest without waiting. An answer turns waiting on again. */
/* pmic_rpc_set_only()/set_struct(): big-endian arguments, reply status word. */
static int pmic_call(uint32_t proc,const uint32_t *args,uint32_t count)
{
 uint8_t m[4+40+4*12];
 if(!pmicFound||!chRpc.ready||count>12U){last[7]++;return -1;}
 uint32_t len=40U+4U*count,xid=++rpcXid;
 put32(m,(len&0xffffU)|((xid&0xffU)<<16)|0xc0000000U);
 uint8_t *q=m+4;
 putbe(q,xid);putbe(q+4,0);putbe(q+8,2);putbe(q+12,PMIC_PROG);putbe(q+16,pmicVers);putbe(q+20,proc);
 putbe(q+24,0);putbe(q+28,0);putbe(q+32,0);putbe(q+36,0);
 for(uint32_t i=0;i<count;i++)putbe(q+40U+4U*i,args[i]);
 if(rpcMissed>=2U){if(rrTx>=5U)rrTx=0;}
 else if(rrTx>=5U){
  /* RPCROUTER_DEFAULT_RX_QUOTA: wait for RESUME_TX, bounded. */
  uint64_t start=now_ns();
  while(rrTx>=5U&&now_ns()-start<80ULL*MS){service();IOSleep(1);}
  rrTx=0;
 }
 rrTx++;rpcWant=xid;rpcGot=false;
 if(!rr_send(RR_DATA,rrCid,pmicPid,pmicCid,rrTx==5U?1U:0U,m,4U+len)){last[7]++;return -1;}
 if(rpcMissed>=2U){service();if(rpcGot)rpcMissed=0;return 0;}
 if(!wait_flag(&rpcGot,80)){
  rpcMissed++;
  /* tail==head: the modem took the packet out of the ring and did not answer */
  ALOG("pm_lib proc %u timed out; tx head=%u tail=%u state=%u rx head=%u tail=%u state=%u",proc,sr32(chRpc.tx+HC_HEAD),sr32(chRpc.tx+HC_TAIL),
       sr32(chRpc.tx+HC_STATE),sr32(chRpc.rx+HC_HEAD),sr32(chRpc.rx+HC_TAIL),sr32(chRpc.rx+HC_STATE));
  last[7]++;fail_status(-2);return -2;
 }
 rpcMissed=0;
 if(rpcStatus){ALOG("pm_lib proc %u status=%x",proc,rpcStatus);last[7]++;fail_status((int)rpcStatus);}
 return (int)rpcStatus;
}
static int pmic1(uint32_t proc,uint32_t a){return pmic_call(proc,&a,1);}
static int pmic2(uint32_t proc,uint32_t a,uint32_t b){uint32_t w[2]={a,b};return pmic_call(proc,w,2);}
static int pmic_config(uint32_t right,uint32_t left,uint32_t hpf)
{
 /* struct spkr_config_mode behind a "pointer present" word */
 uint32_t w[9]={1,right,left,0,0,0,0,hpf,0};
 return pmic_call(PM_SET_SPKR_CONFIGURATION,w,9);
}
/* htcleo_analog_init(), speaker part only. */
static void analog_init(void)
{
 (void)pmic2(PM_SPKR_SET_GAIN,LEFT_SPKR,SPKR_GAIN_PLUS12DB);(void)pmic2(PM_SPKR_SET_GAIN,RIGHT_SPKR,SPKR_GAIN_PLUS12DB);
 (void)pmic1(PM_SPKR_EN_RIGHT_CHAN,0);(void)pmic1(PM_SPKR_EN_LEFT_CHAN,0);
 (void)pmic1(PM_SPKR_ADD_RIGHT_LEFT_CHAN,0);(void)pmic1(PM_SPKR_EN_STEREO,0);
 (void)pmic1(PM_SPKR_SELECT_USB_WITH_HPF_20HZ,0);(void)pmic1(PM_SPKR_BYPASS_MUX,0);
 (void)pmic1(PM_SPKR_EN_HPF,0);(void)pmic1(PM_SPKR_EN_SINK_CURR,0);
 (void)pmic1(PM_SPKR_SET_MUX_HPF_CORNER_FREQ,SPKR_FREQ_0_76KHZ);
 (void)pmic1(PM_MIC_SET_VOLT,MIC_VOLT_1_80V);
}
/* htcleo_speaker_enable() */
static void speaker_enable(bool on,bool settle=true)
{
 uint32_t before=last[7];
 if(on){
  (void)pmic2(PM_SPKR_EN_MUTE,LEFT_SPKR,0);(void)pmic2(PM_SPKR_EN_MUTE,RIGHT_SPKR,0);
  (void)pmic_config(0,1,0);(void)pmic1(PM_SPKR_SET_MUX_HPF_CORNER_FREQ,SPKR_FREQ_0_76KHZ);
  (void)pmic2(PM_SPKR_EN,LEFT_SPKR,1);(void)pmic2(PM_SPKR_EN,RIGHT_SPKR,0);
  (void)pmic1(PM_SPKR_EN_HPF,1);
  (void)pmic2(PM_SPKR_EN_MUTE,LEFT_SPKR,1);if(settle)IOSleep(40);
  if(last[7]==before)last[2]|=LEO_AUDIO_F_SPEAKER;
 }else{
  (void)pmic2(PM_SPKR_EN_MUTE,LEFT_SPKR,0);(void)pmic1(PM_SPKR_EN_HPF,0);
  (void)pmic2(PM_SPKR_EN,LEFT_SPKR,0);(void)pmic2(PM_SPKR_EN,RIGHT_SPKR,0);
  (void)pmic_config(0,0,0);
 }
}

/* ---- mapping, shared state, DMA ---- */
static bool map_hardware(void)
{
 if(smem&&csr&&dmaVA)return true;
 if(!smemDevice){
  smemDevice=IOMemoryDescriptor::withPhysicalAddress(0x00100000U,SMEM_BYTES,kIODirectionInOut);
  smemMap=smemDevice?smemDevice->map(kIOMapInhibitCache):0;
  smem=smemMap?(volatile uint8_t *)smemMap->getAddress():0;
 }
 if(!csrDevice){
  csrDevice=IOMemoryDescriptor::withPhysicalAddress(0xac100000U,4096,kIODirectionInOut);
  csrMap=csrDevice?csrDevice->map(kIOMapInhibitCache):0;
  csr=csrMap?(volatile uint32_t *)csrMap->getAddress():0;
 }
 if(!smem||!csr){ALOG("SMEM/CSR mapping failed");return false;}
 if(!dmaMemory){
  /* One uncached, physically contiguous block the DSP and modem read by
   * physical address: ACDB scratch page, format page, two PCM buffers. */
  IOOptionBits options=kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache;
  IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(options,DMA_BYTES,4096);
  if(!m){ALOG("DMA allocation failed");return false;}
  uint8_t *va=(uint8_t *)m->getBytesNoCopy();uint32_t covered=0;uint64_t base=0;
  while(va&&covered<DMA_BYTES){
   IOByteCount length=0;uint64_t physical=m->getPhysicalSegment(covered,&length,kIOMemoryMapperNone);
   if(!covered)base=physical;
   if(!length||!physical||physical!=base+covered||(base&4095U)||base>0xffffffffULL-DMA_BYTES)break;
   covered+=(uint32_t)length;
  }
  if(!va||covered<DMA_BYTES){ALOG("DMA block rejected pa=%llx covered=%u",(unsigned long long)base,covered);m->release();return false;}
  flush_dcache((vm_offset_t)va,DMA_BYTES,0);
  for(unsigned i=0;i<DMA_BYTES;i++)va[i]=0;
  dmaMemory=m;dmaVA=va;dmaPA=(uint32_t)base;
  ALOG("DMA block pa=%x",dmaPA);
 }
 return true;
}
/* smd_core_init(): announce the apps processor. Skipped with leo_audio_smsm=0. */
static bool smsm_announce(void)
{
 uint32_t size=0,state=smem_item(SMEM_SMSM_STATE,&size);
 if(!state||size!=32U){ALOG("SMSM shared state missing size=%u; continuing without the announce",size);return true;}
 uint32_t apps=sr32(state),modem=sr32(state+4),q6=sr32(state+8),want=SMSM_INIT|SMSM_SMDINIT|SMSM_RPCINIT|SMSM_RUN;
 ALOG("SMSM apps=%x modem=%x q6=%x",apps,modem,q6);
 if(modem&SMSM_RESET){ALOG("modem is in RESET");return false;}
 int enabled=1;(void)PE_parse_boot_argn("leo_audio_smsm",&enabled,sizeof(enabled));
 if(enabled&&(apps&want)!=want){
  sw32(state,want);sw32(state+12,0);
  csr[0x414/4]=1;fence();csr[0x420/4]=1;fence();
  last[2]|=LEO_AUDIO_F_SMSM_SET;IOSleep(20);
 }
 return true;
}

/* ---- q6audio.c ---- */
static bool q6_init(void)
{
 if(q6Ready&&chDsp.ready&&chModem.ready)return true;
 q6Ready=false;acdbReady=false;
 /* "first run, init dummy control" (session 0), then the control session. */
 if(!session_begin(&sDummy,0)||!session_begin(&sControl,1)){last[0]=(uint32_t)LEO_AUDIO_E_ATTACH;return false;}
 uint32_t request[20];for(unsigned i=0;i<20;i++)request[i]=0;
 request[2]=4; /* ADSP_AUDIO_OPCODE_OPEN_DEV */
 int r=dal_f5(&sControl.dal,AUDIO_OP_OPEN,request,80);
 if(r||!wait_flag(&sControl.openDone,3000)||sControl.openStatus){
  ALOG("control OPEN_DEV failed r=%d done=%u status=%x",r,sControl.openDone?1:0,sControl.openStatus);
  fail_status(r?r:(int)sControl.openStatus);last[0]=(uint32_t)LEO_AUDIO_E_CONTROL;return false;
 }
 acdbReady=dal_attach(&dAcdb,&chModem,ACDB_DAL_DEVICE,0);
 if(!acdbReady)ALOG("ACDB attach failed; playing without calibration");
 if(!dal_attach(&dAdie,&chModem,ADIE_DAL_DEVICE,0)){last[0]=(uint32_t)LEO_AUDIO_E_CODEC;return false;}
 analog_init();
 /* q6audio_init_rx_volumes(), speaker only. 0 mB: inside the Leo table
  * range -1500..500 (board-htcleo-audio.c), below its level-100 value. */
 uint32_t volume[5]={0,0,DEVICE_SPKR_MONO,0,0};
 r=audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,volume,20);
 if(r)ALOG("SET_DEVICE_VOL status=%d",r);
 /* headphones: -6 dB, inside the Leo range -2000..600 mB */
 uint32_t quieter[5]={0,0,DEVICE_HEADSET_STEREO,(uint32_t)-600,0};
 r=audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,quieter,20);
 if(r)ALOG("SET_DEVICE_VOL headphones status=%d",r);
 q6Ready=true;
 return true;
}
/* acdb_get_config_table() over RPC + audio_set_table(); CAD device 7 maps to 607. */
/* TX tables carry tx_clk_freq in hdr.data (audio_set_table); CAD 1 (handset mic) maps to 507. */
static void acdb_update(uint32_t acdbDevice,uint32_t rate,uint32_t device,uint32_t headerData)
{
 if(!acdbReady)return;
 for(unsigned i=0;i<4096;i++)dmaVA[DMA_ACDB+i]=0;
 uint32_t rpc[8]={24,ACDB_GET_DEVICE_TABLE,acdbDevice,0,rate,4096,dmaPA+DMA_ACDB,12};
 int r=dal_raw(&dAcdb,DAL_DDI,ACDB_OP_IOCTL,8,(const uint8_t *)rpc,32);
 uint32_t used=r>=20?get32(dAcdb.reply+12):0U,result=r>=20?get32(dAcdb.reply+16):0xffffffffU;
 if(r!=20||result||!used||used>4096U){ALOG("ACDB table unavailable r=%d result=%x used=%u",r,result,used);return;}
 uint32_t table[6]={0,headerData,device,dmaPA+DMA_ACDB,used,used};
 r=audio_ioctl(&sControl,IOCTL_SET_CONFIG_TABLE,table,24);
 last[5]=used;
 if(r)ALOG("SET_DEVICE_CONFIG_TABLE status=%d",r);else last[2]|=LEO_AUDIO_F_ACDB;
}
static int clock_call(uint32_t cmd,uint32_t a,uint32_t b)
{
 uint32_t status=0;int r=ios6leo_proc_comm(cmd,&a,&b,&status);
 if(r)ALOG("proc_comm %u failed r=%d status=%u",cmd,r,status);
 return r;
}
/* Fixed-point sine, 0..1024, Bhaskara approximation; no floating point and
 * no 64-bit division in the kernel. phase: 0..65535 per period. */
static int sine1024(uint32_t phase)
{
 uint32_t h=phase&0x7fffU,t=(h*(0x8000U-h))>>12;
 int v=(int)((16U*t*1024U)/(5U*262144U-4U*t));
 return (phase&0x8000U)?-v:v;
}
struct LeoRun{bool clockOn,adieOn,speakerOn,streamOpen,streamAttached,micOn;uint32_t clock,adiePath;bool headset,ear;};
static bool gpio_map(void)
{
 if(!gpioDevice){
  gpioDevice=IOMemoryDescriptor::withPhysicalAddress(0xa9000000U,4096,kIODirectionInOut);
  gpioMap=gpioDevice?gpioDevice->map(kIOMapInhibitCache):0;
  gpio1=gpioMap?(volatile uint32_t *)gpioMap->getAddress():0;
 }
 return gpio1!=0;
}
/* 3.5 mm jack: HTCLEO_GPIO_HDS_DET = GPIO 145, low while a plug is in
 * (board-htcleo.h, htc_headset_gpio.c); bank 122..152 input at GPIO1+0x64.
 * leo_jack=0: always the speaker, 2: always the headphones. */
static bool jack_in(void)
{
 static int mode=-1;
 if(mode<0){
  mode=1;(void)PE_parse_boot_argn("leo_jack",&mode,sizeof(mode));
  if(mode==1){ /* GPIO_CFG(145, 0, input, pull-up, 2 mA) */
   uint32_t cfg=(145U<<4)|(3U<<15),off=0,status=0;
   int r=ios6leo_proc_comm(37U /* GPIO_TLMM_CONFIG_EX */,&cfg,&off,&status);
   if(r)ALOG("jack GPIO145 configuration failed r=%d status=%u",r,status);
   IOSleep(5);
  }
 }
 if(mode!=1)return mode==2;
 return gpio_map()&&!(gpio1[0x864/4]&(1U<<(145U-122U)));
}
/* htcleo_headset_enable(): HTCLEO_AUD_JACKHP_EN = GPIO 157 */
static void headset_enable(bool on,bool settle)
{
 if(!gpio_map())return;
 const uint32_t bit=1U<<(157U-153U);
 if(on&&settle)IOSleep(60);
 boolean_t state=ml_set_interrupts_enabled(FALSE);
 uint32_t out=gpio1[0x818/4];gpio1[0x818/4]=on?(out|bit):(out&~bit);fence();
 if(on){gpio1[0x838/4]|=bit;fence();}
 (void)ml_set_interrupts_enabled(state);
 if(on&&(gpio1[0x818/4]&bit))last[2]|=LEO_AUDIO_F_SPEAKER;
}
/* htcleo_receiver_enable(): the earpiece hangs on the PMIC's right speaker
 * channel; the loudspeaker (left channel) stays off. */
static void receiver_enable(bool on)
{
 uint32_t before=last[7];
 if(on){
  (void)pmic2(PM_SPKR_EN_MUTE,LEFT_SPKR,0);(void)pmic2(PM_SPKR_EN,LEFT_SPKR,0);
  (void)pmic2(PM_SPKR_EN_MUTE,RIGHT_SPKR,0);(void)pmic_config(1,0,1);
  (void)pmic2(PM_SPKR_EN,RIGHT_SPKR,1);(void)pmic2(PM_SPKR_EN_MUTE,RIGHT_SPKR,1);
  if(last[7]==before)last[2]|=LEO_AUDIO_F_SPEAKER;
 }else{
  (void)pmic2(PM_SPKR_EN_MUTE,RIGHT_SPKR,0);(void)pmic2(PM_SPKR_EN,RIGHT_SPKR,0);
  (void)pmic_config(0,0,0);
 }
}
static void amp_enable(const LeoRun *run,bool on,bool settle=true)
{
 if(run->ear)receiver_enable(on);else if(run->headset)headset_enable(on,settle);else speaker_enable(on,settle);
}
/* htcleo_mic_enable(): internal mic bias is HTCLEO_AUD_2V5_EN = GPIO 158
 * (board-htcleo.h:99), GPIO_OUT_7 bit 5 at GPIO1+0x18, OE at +0x20 more
 * (gpio_hw.h QSD8X50, 153..164). Linux only writes the output latch; the
 * output enable is set here too in case the boot loader left the pin an input. */
static void mic_bias(bool on)
{
 if(!gpio_map()){ALOG("GPIO1 mapping failed; mic bias not switched");return;}
 const uint32_t bit=1U<<(158U-153U);
 boolean_t state=ml_set_interrupts_enabled(FALSE);
 uint32_t out=gpio1[0x818/4];out=on?(out|bit):(out&~bit);gpio1[0x818/4]=out;fence();
 if(on){gpio1[0x838/4]|=bit;fence();}
 (void)ml_set_interrupts_enabled(state);
 if(on){IOSleep(60);if(gpio1[0x818/4]&bit)last[2]|=LEO_AUDIO_F_MIC_BIAS;}
}
static void teardown(LeoRun *run)
{
 if(run->streamOpen){
  (void)audio_ioctl(&sStream,IOCTL_STREAM_STOP,0,0);
  (void)dal_f0(&sStream.dal,AUDIO_OP_CLOSE,sStream.session);
 }
 if(run->speakerOn)amp_enable(run,false);
 if(run->micOn)mic_bias(false);
 if(run->adieOn){
  (void)dal_f1(&dAdie,ADIE_OP_PROCEED,run->adiePath,0x0750); /* ANALOG_OFF */
  (void)dal_f1(&dAdie,ADIE_OP_PROCEED,run->adiePath,0x0600); /* DIGITAL_OFF */
  (void)dal_f0(&dAdie,DAL_OP_CLOSE,0);
 }
 if(run->clockOn)(void)clock_call(PCOM_CLK_REGIME_SEC_DISABLE,run->clock,0);
 if(run->streamAttached)session_end(&sStream);
}
/* Stages 1-4, shared by playback and capture. */
static int bring_up(void)
{
 last[0]=1;
 if(!ios6leo_proc_comm_init()||!map_hardware())return LEO_AUDIO_E_MAP;
 last[0]=2;
 if(!smsm_announce())return LEO_AUDIO_E_SMSM;
 last[0]=3;
 if(!chan_open(&chDsp,"DAL_AQ_AUD",1,1000)||!chan_open(&chModem,"DAL00",0,1000))return LEO_AUDIO_E_CHANNEL;
 rr_start();
 last[0]=4;
 if(!q6_init()){int e=(int)last[0];last[0]=4;return e;}
 return 0;
}
/* Stages 5-10: speaker route, codec, PCM stream (s16 stereo at rate) and
 * SESSION_START. Shared by the beep and the playback engine. */
static int play_open(uint32_t rate,LeoRun *run)
{
 int r=bring_up();if(r)return r;
 /* q6audio_open_pcm(), CONFIG_QSD_AUDIO_CALLREC order (htcleo_defconfig). */
 last[0]=5;
 if(clock_call(PCOM_CLK_REGIME_SEC_SEL_SPEED,50,9)||clock_call(PCOM_CLK_REGIME_SEC_ENABLE,50,0))return LEO_AUDIO_E_CLOCK;
 run->clockOn=true;run->clock=50;
 last[0]=6;
 run->headset=!run->ear&&jack_in();
 const uint32_t device=run->ear?DEVICE_HANDSET_SPKR:run->headset?DEVICE_HEADSET_STEREO:DEVICE_SPKR_MONO;
 if(run->ear){ /* -20 dB, the lowest step of the Leo range: it is held at the ear */
  uint32_t quiet[5]={0,0,DEVICE_HANDSET_SPKR,(uint32_t)-2000,0};
  if((r=audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,quiet,20))){ALOG("SET_DEVICE_VOL earpiece status=%d",r);fail_status(r);return LEO_AUDIO_E_ROUTE;}
 }
 acdb_update(run->ear?602:run->headset?605:607,48000,device,0);
 uint32_t change[5]={0,0,device,device,0};
 if((r=audio_ioctl(&sControl,IOCTL_SWITCH_PREPARE,change,18))||(r=audio_ioctl(&sControl,IOCTL_SWITCH_STANDBY,0,0))||
    (r=audio_ioctl(&sControl,IOCTL_SWITCH_COMMIT,0,0))){ALOG("device switch failed %d",r);fail_status(r);return LEO_AUDIO_E_ROUTE;}
 last[0]=7;
 r=dal_f0(&dAdie,DAL_OP_OPEN,0);run->adieOn=true;run->adiePath=0;
 int a1=dal_f1(&dAdie,ADIE_OP_SET_PATH,run->ear?ADIE_PATH_HANDSET_RX:run->headset?ADIE_PATH_HEADSET_RX:ADIE_PATH_SPEAKER_RX,0),a2=dal_f1(&dAdie,ADIE_OP_SET_FREQ_PLAN,0,48000);
 int a3=dal_f1(&dAdie,ADIE_OP_PROCEED,0,0x0100),a4=dal_f1(&dAdie,ADIE_OP_PROCEED,0,0x1000);
 if(r||a1||a2||a3||a4){ALOG("ADIE open=%d path=%d plan=%d digital=%d analog=%d",r,a1,a2,a3,a4);fail_status(a4?a4:(a3?a3:(a2?a2:(a1?a1:r))));}
 else last[2]|=LEO_AUDIO_F_ADIE;
 last[0]=8;
 if(!session_begin(&sStream,2))return LEO_AUDIO_E_ATTACH;
 run->streamAttached=true;
 for(unsigned i=0;i<4096;i++)dmaVA[DMA_PARAMS+i]=0;
 /* struct adsp_audio_standard_format: u16 channels,u16 bits,u32 rate,u8 signed,u8 interleaved */
 dmaVA[DMA_PARAMS]=2;dmaVA[DMA_PARAMS+2]=16;put32(dmaVA+DMA_PARAMS+4,rate);dmaVA[DMA_PARAMS+8]=1;dmaVA[DMA_PARAMS+9]=1;
 uint32_t request[20];for(unsigned i=0;i<20;i++)request[i]=0;
 request[2]=2; /* ADSP_AUDIO_OPCODE_OPEN_WRITE */
 request[3]=1;request[4]=DEVICE_DEFAULT;request[8]=2; /* CONTEXT_PLAYBACK */
 request[9]=FORMAT_PCM;request[10]=dmaPA+DMA_PARAMS;request[11]=10;request[12]=PCM_BUFFER;
 r=dal_f5(&sStream.dal,AUDIO_OP_OPEN,request,80);
 if(r||!wait_flag(&sStream.openDone,3000)||sStream.openStatus){
  ALOG("stream OPEN_WRITE failed r=%d done=%u status=%x",r,sStream.openDone?1:0,sStream.openStatus);
  fail_status(r?r:(int)sStream.openStatus);return LEO_AUDIO_E_OPEN;
 }
 run->streamOpen=true;
 last[0]=9;
 run->speakerOn=true;amp_enable(run,true);
 last[0]=10;
 if((r=audio_ioctl(&sStream,IOCTL_SESSION_START,0,0))){ALOG("SESSION_START failed %d",r);fail_status(r);return LEO_AUDIO_E_START;}
 return 0;
}
static int play(unsigned hz,unsigned ms,LeoRun *run)
{
 int r=play_open(PCM_RATE,run);if(r)return r;
 last[0]=11;
 uint32_t total=ms*(PCM_RATE/100U)/10U,sent=0,written=0,slot=0,phase=0,step=hz*97391U; /* 2^32/44100 */
 while(sent<total){
  while((int)(written-sStream.bufDone)>=2){
   uint32_t seen=sStream.bufDone;uint64_t start=now_ns();
   while(sStream.bufDone==seen){
    service();
    if(sStream.bufDone!=seen)break;
    if(now_ns()-start>=2000ULL*MS){ALOG("no BUF_DONE written=%u done=%u",written,sStream.bufDone);last[3]=written;last[4]=sStream.bufDone;return LEO_AUDIO_E_WRITE;}
    IOSleep(1);
   }
  }
  uint32_t frames=total-sent;if(frames>PCM_BUFFER/4U)frames=PCM_BUFFER/4U;
  uint8_t *pcm=dmaVA+DMA_PCM+slot*PCM_BUFFER;
  for(uint32_t i=0;i<frames;i++){
   /* -15 dBFS, 256-frame linear fade at both ends */
   uint32_t position=sent+i,edge=position<total-1U-position?position:total-1U-position;
   int v=sine1024(phase>>16)*(edge<256U?(int)edge:256)*(run->ear?1500:6000)/(1024*256);
   phase+=step;
   pcm[4U*i]=pcm[4U*i+2U]=(uint8_t)v;pcm[4U*i+1U]=pcm[4U*i+3U]=(uint8_t)((uint32_t)v>>8);
  }
  fence();
  /* struct adsp_buffer_command: context=session, opaque token, physical
   * buffer, start=INT64_MIN, flags PHYS_ADDR|START_SET (q6audio_write). */
  uint32_t buffer[13]={sStream.session,slot+1U,dmaPA+DMA_PCM+slot*PCM_BUFFER,PCM_BUFFER,frames*4U,0,0x0cU,0,0x80000000U,0,0,0,0};
  r=dal_f5(&sStream.dal,AUDIO_OP_WRITE,buffer,52);
  if(r<0){ALOG("WRITE failed %d",r);fail_status(r);last[3]=written;last[4]=sStream.bufDone;return LEO_AUDIO_E_WRITE;}
  if(r)ALOG("WRITE status=%d",r);
  written++;sent+=frames;slot^=1U;
 }
 uint64_t start=now_ns();
 while(sStream.bufDone<written&&now_ns()-start<2000ULL*MS){service();IOSleep(1);}
 last[3]=written;last[4]=sStream.bufDone;
 if(sStream.bufDone<written)return LEO_AUDIO_E_WRITE;
 last[0]=12;
 return 0;
}
static void last_reset(void)
{
 uint32_t sticky=last[2]&(LEO_AUDIO_F_SMSM_SET|LEO_AUDIO_F_HELLO_RX|LEO_AUDIO_F_PMIC_SERVER|LEO_AUDIO_F_V1_FIFO),server=last[6];
 for(unsigned i=0;i<8;i++)last[i]=0;
 last[2]=sticky;last[6]=server;
}
static int beep_on(unsigned hz,unsigned ms,bool ear)
{
 if(!ml_get_interrupts_enabled())return LEO_AUDIO_E_CONTEXT;
 if(hz<20U||hz>20000U||ms<10U||ms>5000U)return LEO_AUDIO_E_ARGS;
 /* Single debug caller expected for the very first call (lock creation). */
 if(!audioLock)audioLock=IOLockAlloc();
 if(!audioLock)return LEO_AUDIO_E_MAP;
 /* The playback engine holds this lock for as long as it runs. */
 if(!IOLockTryLock(audioLock))return LEO_AUDIO_E_BUSY;
 last_reset();rrLogged=0;
 LeoRun run={false,false,false,false,false,false,0,0,false,ear};
 int result=play(hz,ms,&run);
 teardown(&run);
 ALOG("%s %u Hz %u ms result=%d stage=%u status=%x flags=%x written=%u done=%u acdb=%u pmic-failures=%u",ear?"earpiece":"beep",hz,ms,result,last[0],last[1],last[2],last[3],last[4],last[5],last[7]);
 IOLockUnlock(audioLock);
 return result;
}
extern "C" int ios6leo_audio_beep(unsigned hz,unsigned ms){return beep_on(hz,ms,false);}
extern "C" int ios6leo_audio_ear(unsigned hz,unsigned ms){return beep_on(hz,ms,true);}
/* Capture self-test: q6audio_open_pcm(AUDIO_FLAG_READ) as pcm_in.c uses it
 * (8 kHz mono s16, handset mic), q6audio.c:604-657,918-937,1719-1743,
 * 1812-1826,2408-2428,2511-2517; clock-wince.c:465-476 (icodec_tx = clock 52,
 * 256 x 8000 Hz = speed 1). Two buffers stay queued at the DSP; each
 * BUF_DONE is taken as one full buffer, in queue order, like pcm_in.c. */
static int record(unsigned ms,LeoRun *run,int *lo,int *hi,uint32_t *sumAbs,uint32_t *samples,uint32_t *buffers)
{
 int r=bring_up();if(r)return r;
 last[0]=5;
 if(clock_call(PCOM_CLK_REGIME_SEC_SEL_SPEED,52,1)||clock_call(PCOM_CLK_REGIME_SEC_ENABLE,52,0))return LEO_AUDIO_E_CLOCK;
 run->clockOn=true;run->clock=52;
 last[0]=6;
 run->micOn=true;mic_bias(true);
 r=dal_f0(&dAdie,DAL_OP_OPEN,0);run->adieOn=true;run->adiePath=1;
 int a1=dal_f1(&dAdie,ADIE_OP_SET_PATH,ADIE_PATH_HANDSET_TX,1),a2=dal_f1(&dAdie,ADIE_OP_SET_FREQ_PLAN,1,8000);
 int a3=dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x0100),a4=dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x1000);
 if(r||a1||a2||a3||a4){ALOG("ADIE TX open=%d path=%d plan=%d digital=%d analog=%d",r,a1,a2,a3,a4);fail_status(a4?a4:(a3?a3:(a2?a2:(a1?a1:r))));}
 else last[2]|=LEO_AUDIO_F_ADIE;
 last[0]=7;
 acdb_update(507,MIC_RATE,DEVICE_HANDSET_MIC,MIC_RATE);
 /* adsp_device_switch_command: device_class 0, device_type 1 = TX */
 uint32_t change[5]={0,0,DEVICE_HANDSET_MIC,DEVICE_HANDSET_MIC,0x100U};
 if((r=audio_ioctl(&sControl,IOCTL_SWITCH_PREPARE,change,18))||(r=audio_ioctl(&sControl,IOCTL_SWITCH_STANDBY,0,0))||
    (r=audio_ioctl(&sControl,IOCTL_SWITCH_COMMIT,0,0))){ALOG("TX device switch failed %d",r);fail_status(r);return LEO_AUDIO_E_ROUTE;}
 uint32_t unmute[5]={0,0,DEVICE_HANDSET_MIC,1,0};
 if((r=audio_ioctl(&sControl,IOCTL_SET_DEVICE_MUTE,unmute,20)))ALOG("TX unmute status=%d",r);
 last[0]=8;
 if(!session_begin(&sStream,2))return LEO_AUDIO_E_ATTACH;
 run->streamAttached=true;
 for(unsigned i=0;i<4096;i++)dmaVA[DMA_PARAMS+i]=0;
 dmaVA[DMA_PARAMS]=1;dmaVA[DMA_PARAMS+2]=16;put32(dmaVA+DMA_PARAMS+4,MIC_RATE);dmaVA[DMA_PARAMS+8]=1;dmaVA[DMA_PARAMS+9]=1;
 uint32_t request[20];for(unsigned i=0;i<20;i++)request[i]=0;
 request[2]=1; /* ADSP_AUDIO_OPCODE_OPEN_READ */
 request[3]=1;request[4]=DEVICE_DEFAULT;request[8]=0x20; /* CONTEXT_RECORD */
 request[9]=FORMAT_PCM;request[10]=dmaPA+DMA_PARAMS;request[11]=10;request[12]=MIC_BUFFER;
 r=dal_f5(&sStream.dal,AUDIO_OP_OPEN,request,80);
 if(r||!wait_flag(&sStream.openDone,3000)||sStream.openStatus){
  ALOG("stream OPEN_READ failed r=%d done=%u status=%x",r,sStream.openDone?1:0,sStream.openStatus);
  fail_status(r?r:(int)sStream.openStatus);return LEO_AUDIO_E_OPEN;
 }
 run->streamOpen=true;
 last[0]=9;
 if((r=audio_ioctl(&sStream,IOCTL_SESSION_START,0,0))){ALOG("SESSION_START failed %d",r);fail_status(r);return LEO_AUDIO_E_START;}
 last[0]=10;
 uint32_t target=ms*(MIC_RATE/1000U),slot=0,queued=0;
 for(unsigned i=0;i<2U*PCM_BUFFER;i+=2){dmaVA[DMA_PCM+i]=(uint8_t)MIC_FILL;dmaVA[DMA_PCM+i+1U]=(uint8_t)(MIC_FILL>>8);}
 fence();
 for(;;){
  /* Keep two buffers at the DSP while more samples are wanted. */
  while(queued-*buffers<2U&&queued*(MIC_BUFFER/2U)<target+MIC_BUFFER/2U){
   uint32_t at=queued&1U;
   /* q6audio_read(): actual_size = ab->used = 1, flags PHYS_ADDR|START_SET, start 0 */
   uint32_t buffer[13]={sStream.session,at+1U,dmaPA+DMA_PCM+at*PCM_BUFFER,MIC_BUFFER,1,0,0x0cU,0,0,0,0,0,0};
   r=dal_f5(&sStream.dal,AUDIO_OP_READ,buffer,52);
   if(r<0){ALOG("READ failed %d",r);fail_status(r);return LEO_AUDIO_E_READ;}
   if(r)ALOG("READ status=%d",r);
   queued++;
  }
  if(*samples>=target)break;
  uint64_t start=now_ns();
  while(sStream.bufDone==*buffers){
   service();
   if(sStream.bufDone!=*buffers)break;
   if(now_ns()-start>=2000ULL*MS){ALOG("no BUF_DONE for a read queued=%u done=%u",queued,sStream.bufDone);return LEO_AUDIO_E_READ;}
   IOSleep(1);
  }
  uint8_t *pcm=dmaVA+DMA_PCM+slot*PCM_BUFFER;bool untouched=true;
  fence();
  for(uint32_t i=0;i<MIC_BUFFER;i+=2){
   int v=(int16_t)((uint16_t)pcm[i]|(uint16_t)pcm[i+1U]<<8);
   if(v!=(int16_t)MIC_FILL)untouched=false;
   if(v<*lo)*lo=v;if(v>*hi)*hi=v;*sumAbs+=(uint32_t)(v<0?-v:v);
   pcm[i]=(uint8_t)MIC_FILL;pcm[i+1U]=(uint8_t)(MIC_FILL>>8);
  }
  fence();
  if(untouched)last[2]|=LEO_AUDIO_F_MIC_UNTOUCHED;
  *samples+=MIC_BUFFER/2U;(*buffers)++;slot^=1U;
 }
 last[0]=11;
 return 0;
}
extern "C" int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8])
{
 if(out)for(unsigned i=0;i<8;i++)out[i]=0;
 if(!ml_get_interrupts_enabled())return LEO_AUDIO_E_CONTEXT;
 if(ms<100U||ms>3000U||!out)return LEO_AUDIO_E_ARGS;
 if(!audioLock)audioLock=IOLockAlloc();
 if(!audioLock)return LEO_AUDIO_E_MAP;
 if(!IOLockTryLock(audioLock))return LEO_AUDIO_E_BUSY;
 last_reset();
 LeoRun run={false,false,false,false,false,false,0,0,false};
 int lo=32767,hi=-32768;uint32_t sumAbs=0,samples=0,buffers=0;
 int result=record(ms,&run,&lo,&hi,&sumAbs,&samples,&buffers);
 teardown(&run);
 if(!samples){lo=0;hi=0;}
 out[0]=last[0];out[1]=last[1];out[2]=buffers;out[3]=samples;out[4]=(uint32_t)lo;out[5]=(uint32_t)hi;
 out[6]=samples?sumAbs/samples:0U;out[7]=last[2];
 last[3]=buffers;last[4]=sStream.bufDone;
 ALOG("mic %u ms result=%d stage=%u status=%x flags=%x buffers=%u samples=%u min=%d max=%d mean-abs=%u acdb=%u",ms,result,last[0],last[1],last[2],buffers,samples,lo,hi,out[6],last[5]);
 IOLockUnlock(audioLock);
 return result;
}

/* ---- persistent playback engine: only registered with leo_audio=1 ----
 * One exclusive user client writes s16 stereo PCM into a shared ring as a
 * FIFO (frame number F at ring index F mod size) and advances header word
 * LEO_AUDIO_SHM_WRITE_END; it starts a burst a little ahead of word FED.
 * A kernel thread (alive only between start and stop + linger) keeps four
 * 1024-frame buffers (93 ms) queued at the DSP, and counts
 * every BUF_DONE as 1024 frames played. Frames the client has not written
 * are silence. The thread holds audioLock while it lives, so the beep and
 * mic self-tests return LEO_AUDIO_E_BUSY meanwhile. Every wait is bounded;
 * a DSP failure ends the thread with state ERROR and the service stays.
 * The header is client-writable: the kernel only ever READS word WRITE_END
 * from it, everything else comes from the private variables below. */
enum{ENG_PERIOD=PCM_BUFFER/4,ENG_LINGER_MS=5000,ENG_AMP_IDLE_MS=3000,ENG_RETRY_MS=5000,ENG_PRIORITY=81 /* BASEPRI_KERNEL */};
static IOLock *engineLock;
static IOBufferMemoryDescriptor *engShared;static volatile uint32_t *engHeader;static const uint8_t *engRing;
static void *engOwner;static bool engAlive,engWant,engHadData;
static uint32_t engState,engRate=PCM_RATE,engGain=32768,engUnderruns,engFed,engDone,engSeq,engStarts,engRegistered,engLastEnd;
static int engError;static uint64_t engStopAt,engErrorAt,engZeroHost;
/* counters, see ios6leo_audio_engine_counters() */
static uint32_t engGaps,engWaits,engMinQueue,engMaxLookUs,engRateDone;static uint64_t engRateHost,engSoundAt;
static void eng_counters_clear(void) /* engineLock held */
{
 engGaps=engWaits=engMaxLookUs=0;engMinQueue=ENG_QUEUE;engRateDone=engDone;engRateHost=engZeroHost;
 if(engHeader)engHeader[LEO_AUDIO_SHM_CLEAR]++;
}
static uint32_t span_us(uint64_t from,uint64_t to,uint32_t *seconds)
{
 clock_sec_t s=0;clock_usec_t us=0;
 if(to>from)absolutetime_to_microtime(to-from,&s,&us);
 if(seconds)*seconds=(uint32_t)s;
 return seconds?(uint32_t)us:(s>2000U?2000000000U:(uint32_t)s*1000000U+(uint32_t)us);
}
/* A late client: it has less than a period ready but is in the middle of a
 * sound. Then the feed waits while two buffers are still queued. */
static bool eng_should_wait(uint32_t queued)
{
 int32_t ahead=(int32_t)(engHeader[LEO_AUDIO_SHM_WRITE_END]-engFed);
 return engWant&&queued>=2U&&ahead<(int32_t)ENG_PERIOD&&engSoundAt&&now_ns()-engSoundAt<500ULL*MS;
}

/* engineLock held */
static void eng_publish(void)
{
 volatile uint32_t *h=engHeader;if(!h)return;
 h[LEO_AUDIO_SHM_ERROR]=(uint32_t)engError;h[LEO_AUDIO_SHM_STAGE]=last[0];
 h[LEO_AUDIO_SHM_UNDERRUNS]=engUnderruns;h[LEO_AUDIO_SHM_STARTS]=engStarts;h[LEO_AUDIO_SHM_GAIN]=engGain;
 h[LEO_AUDIO_SHM_RATE]=engRate;
 h[LEO_AUDIO_SHM_SEQ]=++engSeq; /* odd: the four words below are changing */
 h[LEO_AUDIO_SHM_DONE]=engDone;h[LEO_AUDIO_SHM_HOST_LO]=(uint32_t)engZeroHost;h[LEO_AUDIO_SHM_HOST_HI]=(uint32_t)(engZeroHost>>32);
 h[LEO_AUDIO_SHM_FED]=engFed;
 h[LEO_AUDIO_SHM_SEQ]=++engSeq;
 fence();h[LEO_AUDIO_SHM_STATE]=engState; /* last: RUNNING means STARTS and FED are those of this run */
}
/* One DSP buffer from the ring at engFed (the client writes a plain FIFO),
 * software gain, silence when the client has nothing. A partial period is
 * only taken once the client has stopped adding to it, so a writer that is
 * merely late does not get silence spliced into its stream. Returns whether
 * anything audible (a non-zero sample) went out. */
static bool eng_fill(uint32_t slot)
{
 uint8_t *pcm=dmaVA+DMA_PCM+slot*PCM_BUFFER;
 uint32_t end=engHeader[LEO_AUDIO_SHM_WRITE_END],gain=engGain,n=0,at=(engFed&(LEO_AUDIO_RING_FRAMES-1U))*4U,any=0;
 int32_t ahead=(int32_t)(end-engFed);
 if(ahead>(int32_t)LEO_AUDIO_RING_FRAMES){engFed=end-LEO_AUDIO_RING_FRAMES/2U;ahead=LEO_AUDIO_RING_FRAMES/2;at=(engFed&(LEO_AUDIO_RING_FRAMES-1U))*4U;}
 if(ahead>=(int32_t)ENG_PERIOD)n=ENG_PERIOD;
 else if(ahead>0&&end==engLastEnd)n=(uint32_t)ahead;
 engLastEnd=end;
 for(uint32_t i=0;i<n*2U;i++){
  int v=(int16_t)((uint16_t)engRing[at]|(uint16_t)engRing[at+1U]<<8);
  v=(v*(int)gain)>>15;any|=(uint32_t)v;
  pcm[2U*i]=(uint8_t)v;pcm[2U*i+1U]=(uint8_t)((uint32_t)v>>8);
  at=(at+2U)&(LEO_AUDIO_RING_FRAMES*4U-1U);
 }
 for(uint32_t i=n*4U;i<(uint32_t)PCM_BUFFER;i++)pcm[i]=0;
 fence();
 if(n<(uint32_t)ENG_PERIOD&&engHadData)engUnderruns++;
 if(engWant&&n<(uint32_t)ENG_PERIOD&&engSoundAt&&now_ns()-engSoundAt<500ULL*MS)engGaps++;
 if(any)engSoundAt=now_ns();
 engHadData=n==(uint32_t)ENG_PERIOD;
 engFed+=n;
 return any!=0;
}
static void eng_thread(void *,wait_result_t)
{
 for(;;){
  IOLockLock(audioLock); /* a running self-test ends within its own bounds */
  last_reset();
  LeoRun run={false,false,false,false,false,false,0,0,false};
  uint32_t rate=engRate,written=0,slot=0;
  int result=play_open(rate,&run);
  if(!result){
   last[0]=11;
   IOLockLock(engineLock);
   engFed=0;engDone=0;engUnderruns=0;engHadData=false;engLastEnd=0;engStarts++;engZeroHost=mach_absolute_time();engState=LEO_AUDIO_STATE_RUNNING;
   engSoundAt=0;eng_counters_clear();
   eng_publish();
   IOLockUnlock(engineLock);
   uint64_t lastData=now_ns(),looked=mach_absolute_time();unsigned moved=0;bool waited=false;
   engHeader[LEO_AUDIO_SHM_JACK]=run.headset?1U:0U;
   for(;;){
    /* Plug in or out for eight buffers (0.2 s): end this run; the next one
     * opens the other output. */
    moved=jack_in()!=run.headset?moved+1U:0U;
    if(moved>=8U){ALOG("jack: %s",run.headset?"headphones out, speaker":"headphones in");break;}
    IOLockLock(engineLock);
    bool leave=!engWant&&(!engOwner||now_ns()>=engStopAt);
    IOLockUnlock(engineLock);
    if(leave)break;
    while((int)(written-sStream.bufDone)<(int)ENG_QUEUE){
     uint32_t queued=written-sStream.bufDone;
     if(written>=(uint32_t)ENG_QUEUE&&queued<engMinQueue)engMinQueue=queued;
     if(eng_should_wait(queued)){if(!waited)engWaits++;waited=true;break;}
     waited=false;
     bool audible=eng_fill(slot);
     uint32_t buffer[13]={sStream.session,slot+1U,dmaPA+DMA_PCM+slot*PCM_BUFFER,PCM_BUFFER,PCM_BUFFER,0,0x0cU,0,0x80000000U,0,0,0,0};
     int r=dal_f5(&sStream.dal,AUDIO_OP_WRITE,buffer,52);
     if(r<0){ALOG("engine WRITE failed %d",r);fail_status(r);result=LEO_AUDIO_E_WRITE;break;}
     written++;slot=(slot+1U)%ENG_QUEUE;
     if(audible){
      lastData=now_ns();
      /* Amplifier back on after an idle switch-off: both DSP buffers are
       * queued first and the 40 ms settle is skipped, so the stream is
       * normally not starved; if it is, the FIFO just runs a little longer. */
      if(!run.speakerOn){run.speakerOn=true;amp_enable(&run,true,false);}
     }
    }
    if(result)break;
    IOLockLock(engineLock);
    eng_publish(); /* FED moved */
    IOLockUnlock(engineLock);
    if(run.speakerOn&&now_ns()-lastData>=(uint64_t)ENG_AMP_IDLE_MS*MS){amp_enable(&run,false);run.speakerOn=false;}
    uint32_t seen=sStream.bufDone;uint64_t start=now_ns();bool first=true;
    while(sStream.bufDone==seen){
     service();
     uint64_t look=mach_absolute_time();uint32_t us=span_us(looked,look,0);looked=look;
     if(us>engMaxLookUs)engMaxLookUs=us;
     if(sStream.bufDone!=seen)break;
     if(waited&&!eng_should_wait(written-sStream.bufDone))break; /* the client caught up */
     if(now_ns()-start>=2000ULL*MS){ALOG("engine: no BUF_DONE written=%u done=%u",written,sStream.bufDone);result=LEO_AUDIO_E_WRITE;break;}
     /* Up to four buffers (93 ms) are queued: one longer nap, then 2 ms polls. */
     IOSleep(first&&!waited?10:2);first=false;
    }
    if(result)break;
    if(sStream.bufDone==seen)continue; /* nothing played yet, but there is something to feed */
    uint64_t host=mach_absolute_time();
    IOLockLock(engineLock);
    engDone=sStream.bufDone*(uint32_t)ENG_PERIOD;engZeroHost=host;
    eng_publish();
    IOLockUnlock(engineLock);
   }
  }
  last[3]=written;last[4]=sStream.bufDone;
  teardown(&run);
  ALOG("engine run ended result=%d stage=%u status=%x flags=%x written=%u done=%u underruns=%u",result,last[0],last[1],last[2],written,sStream.bufDone,engUnderruns);
  IOLockUnlock(audioLock);
  IOLockLock(engineLock);
  if(result){engError=result;engErrorAt=now_ns();engState=LEO_AUDIO_STATE_ERROR;engWant=false;}
  else if(engWant&&engOwner){engState=LEO_AUDIO_STATE_STARTING;eng_publish();IOLockUnlock(engineLock);continue;}
  else engState=LEO_AUDIO_STATE_IDLE;
  engAlive=false;
  eng_publish();
  IOLockUnlock(engineLock);
  break;
 }
 thread_terminate_self();
}
static bool eng_claim(void *owner)
{
 IOLockLock(engineLock);
 bool ok=!engOwner;if(ok)engOwner=owner;
 IOLockUnlock(engineLock);
 return ok;
}
static void eng_release(void *owner)
{
 if(!engineLock)return;
 IOLockLock(engineLock);
 if(engOwner==owner){engOwner=0;engWant=false;engStopAt=0;}
 IOLockUnlock(engineLock);
}
static IOReturn eng_open(void *owner,uint32_t rate,uint64_t *out)
{
 if(rate!=44100U&&rate!=48000U)return kIOReturnBadArgument;
 IOReturn result=kIOReturnSuccess;
 IOLockLock(engineLock);
 if(engOwner!=owner)result=kIOReturnNotOpen;
 else if(engAlive&&rate!=engRate)result=kIOReturnBusy;
 else{
  if(!engShared){
   IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryKernelUserShared,LEO_AUDIO_SHM_BYTES,4096);
   uint8_t *va=m?(uint8_t *)m->getBytesNoCopy():0;
   if(!va){if(m)m->release();result=kIOReturnNoMemory;}
   else{engShared=m;engHeader=(volatile uint32_t *)va;engRing=va+LEO_AUDIO_SHM_HEADER_BYTES;}
  }
  if(engShared){
   uint8_t *va=(uint8_t *)engHeader;
   for(uint32_t i=0;i<(uint32_t)LEO_AUDIO_SHM_BYTES;i++)va[i]=0;
   engRate=rate;
   engHeader[LEO_AUDIO_SHM_MAGIC]=LEO_AUDIO_SHM_MAGIC_VALUE;engHeader[LEO_AUDIO_SHM_VERSION]=1;
   engHeader[LEO_AUDIO_SHM_RING_FRAMES]=LEO_AUDIO_RING_FRAMES;engHeader[LEO_AUDIO_SHM_PERIOD]=ENG_PERIOD;
   engHeader[LEO_AUDIO_SHM_HEADER]=LEO_AUDIO_SHM_HEADER_BYTES;
   /* A lingering run keeps its frame clock: start the write end there. */
   engHeader[LEO_AUDIO_SHM_WRITE_END]=engFed;
   eng_publish();
   out[0]=1;out[1]=LEO_AUDIO_RING_FRAMES;out[2]=ENG_PERIOD;out[3]=rate;
  }
 }
 IOLockUnlock(engineLock);
 return result;
}
static IOReturn eng_start(void *owner)
{
 IOReturn result=kIOReturnSuccess;thread_t thread;
 IOLockLock(engineLock);
 if(engOwner!=owner||!engShared)result=kIOReturnNotOpen;
 else if(engAlive)engWant=true;
 else if(engState==LEO_AUDIO_STATE_ERROR&&now_ns()-engErrorAt<(uint64_t)ENG_RETRY_MS*MS)result=kIOReturnNotReady;
 else{
  engWant=true;engAlive=true;engError=0;engState=LEO_AUDIO_STATE_STARTING;eng_publish();
  if(kernel_thread_start_priority(eng_thread,0,ENG_PRIORITY,&thread)==KERN_SUCCESS)thread_deallocate(thread);
  else{engWant=false;engAlive=false;engError=LEO_AUDIO_E_MAP;engErrorAt=now_ns();engState=LEO_AUDIO_STATE_ERROR;eng_publish();result=kIOReturnNoResources;}
 }
 IOLockUnlock(engineLock);
 return result;
}
static IOReturn eng_stop(void *owner)
{
 IOLockLock(engineLock);
 bool mine=engOwner==owner;
 if(mine){engStopAt=now_ns()+(uint64_t)ENG_LINGER_MS*MS;engWant=false;}
 IOLockUnlock(engineLock);
 return mine?kIOReturnSuccess:kIOReturnNotOpen;
}

class IOS6LeoAudio : public IOService {
 OSDeclareDefaultStructors(IOS6LeoAudio)
public:
 virtual IOReturn newUserClient(task_t,void *,UInt32,OSDictionary *,IOUserClient **);
};
/* The class name is deliberate: mediaserverd's seatbelt profile (compiled into
 * /usr/libexec/sandboxd) only allows iokit-open for a fixed list of user client
 * classes. IOAudio2DeviceUserClient is on that list and no such class exists in
 * this kernel, so the stock profile lets mediaserverd open this client and no
 * sandbox profile or MAC policy has to change. */
class IOAudio2DeviceUserClient : public IOUserClient {
 OSDeclareDefaultStructors(IOAudio2DeviceUserClient)
 bool claimed;
public:
 virtual bool initWithTask(task_t,void *,UInt32,OSDictionary *);
 virtual void free();
 virtual IOReturn clientClose();
 virtual IOReturn clientMemoryForType(UInt32,IOOptionBits *,IOMemoryDescriptor **);
 virtual IOReturn externalMethod(uint32_t,IOExternalMethodArguments *,IOExternalMethodDispatch *,OSObject *,void *);
};
OSDefineMetaClassAndStructors(IOS6LeoAudio,IOService)
OSDefineMetaClassAndStructors(IOAudio2DeviceUserClient,IOUserClient)

IOReturn IOS6LeoAudio::newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler)
{
 if(!handler)return kIOReturnBadArgument;
 *handler=0;
 if(type!=0)return kIOReturnUnsupported;
 IOAudio2DeviceUserClient *client=new IOAudio2DeviceUserClient;
 if(!client)return kIOReturnNoMemory;
 if(!client->initWithTask(task,security,type,properties)){client->release();return kIOReturnExclusiveAccess;}
 if(!client->attach(this)){client->release();return kIOReturnError;}
 if(!client->start(this)){client->detach(this);client->release();return kIOReturnError;}
 *handler=client;
 return kIOReturnSuccess;
}
bool IOAudio2DeviceUserClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 claimed=false;
 if(type!=0||!IOUserClient::initWithTask(task,security,type,properties))return false;
 claimed=eng_claim(this); /* one client at a time */
 return claimed;
}
void IOAudio2DeviceUserClient::free()
{
 if(claimed)eng_release(this);
 IOUserClient::free();
}
IOReturn IOAudio2DeviceUserClient::clientClose()
{
 /* Also the path for a client that died: the engine stops without linger. */
 if(claimed)eng_release(this);
 terminate();
 return kIOReturnSuccess;
}
IOReturn IOAudio2DeviceUserClient::clientMemoryForType(UInt32 type,IOOptionBits *options,IOMemoryDescriptor **memory)
{
 if(type!=0||!memory)return kIOReturnBadArgument;
 IOReturn result=kIOReturnNotOpen;
 IOLockLock(engineLock);
 if(engOwner==(void *)this&&engShared){engShared->retain();*memory=engShared;if(options)*options=0;result=kIOReturnSuccess;}
 IOLockUnlock(engineLock);
 return result;
}
IOReturn IOAudio2DeviceUserClient::externalMethod(uint32_t selector,IOExternalMethodArguments *args,IOExternalMethodDispatch *,OSObject *,void *)
{
 if(!args||args->structureInputSize||args->structureInputDescriptor||args->structureOutputDescriptor)return kIOReturnBadArgument;
 const uint64_t *in=args->scalarInput;uint64_t *out=args->scalarOutput;uint32_t inCount=args->scalarInputCount,outCount=args->scalarOutputCount;
 args->structureOutputSize=0;
 switch(selector){
 case LEO_AUDIO_CALL_OPEN:{ /* in: rate; out: version, ring frames, period frames, rate */
  if(inCount!=1U||outCount<4U||!in||!out)return kIOReturnBadArgument;
  IOReturn r=eng_open(this,(uint32_t)in[0],out);
  args->scalarOutputCount=r==kIOReturnSuccess?4U:0U;return r;}
 case LEO_AUDIO_CALL_START:
  if(inCount||outCount)return kIOReturnBadArgument;
  return eng_start(this);
 case LEO_AUDIO_CALL_STOP:
  if(inCount||outCount)return kIOReturnBadArgument;
  return eng_stop(this);
 case LEO_AUDIO_CALL_POSITION:{ /* out: state, error, frames done, host time of that count, underruns, stage, starts, frames fed */
  if(inCount||outCount<8U||!out)return kIOReturnBadArgument;
  IOLockLock(engineLock);
  out[0]=engState;out[1]=(uint64_t)(int64_t)engError;out[2]=engDone;out[3]=engZeroHost;out[4]=engUnderruns;out[5]=last[0];out[6]=engStarts;out[7]=engFed;
  IOLockUnlock(engineLock);
  args->scalarOutputCount=8U;return kIOReturnSuccess;}
 case LEO_AUDIO_CALL_VOLUME:{ /* in: linear gain, 0..32768 (Q15) */
  if(inCount!=1U||outCount||!in||in[0]>32768ULL)return kIOReturnBadArgument;
  IOLockLock(engineLock);
  engGain=(uint32_t)in[0];if(engHeader)engHeader[LEO_AUDIO_SHM_GAIN]=engGain;
  IOLockUnlock(engineLock);
  return kIOReturnSuccess;}
 default:return kIOReturnUnsupported;
 }
}
extern "C" void ios6leo_audio_engine_counters(uint32_t out[8+LEO_AUDIO_C_COUNT],int clear)
{
 if(!out)return;
 for(unsigned i=0;i<8U+LEO_AUDIO_C_COUNT;i++)out[i]=0;
 if(!engineLock)return;
 IOLockLock(engineLock);
 out[0]=engGaps;out[1]=engWaits;out[2]=engMinQueue;out[3]=engMaxLookUs;out[4]=engDone-engRateDone;
 out[6]=span_us(engRateHost,engZeroHost,&out[5]);out[7]=ENG_QUEUE;
 if(engHeader)for(unsigned i=0;i<LEO_AUDIO_C_COUNT;i++)out[8+i]=engHeader[LEO_AUDIO_SHM_CLIENT+i];
 if(clear)eng_counters_clear();
 IOLockUnlock(engineLock);
}
extern "C" void ios6leo_audio_engine_status(uint32_t out[8])
{
 if(!out)return;
 for(unsigned i=0;i<8;i++)out[i]=0;
 if(!engineLock)return;
 IOLockLock(engineLock);
 out[0]=engRegistered|(engOwner?2U:0U)|(engAlive?4U:0U)|(engWant?8U:0U);out[1]=engState;out[2]=(uint32_t)engError;out[3]=engRate;
 out[4]=engFed;out[5]=engDone;out[6]=engUnderruns;out[7]=engStarts;
 IOLockUnlock(engineLock);
}
/* Engine self-test without any user space: acts as the one client, feeds the
 * ring with a sine exactly as the HAL plug-in does (FIFO, 2048 frames ahead)
 * and leaves without linger. Same calling rules as the beep. */
extern "C" int ios6leo_audio_engine_test(unsigned hz,unsigned ms,uint32_t out[8])
{
 static int token;uint64_t words[4];int result=0;uint32_t sent=0;
 if(out)for(unsigned i=0;i<8;i++)out[i]=0;
 if(!ml_get_interrupts_enabled())return LEO_AUDIO_E_CONTEXT;
 if(hz<20U||hz>20000U||ms<100U||ms>10000U||!out)return LEO_AUDIO_E_ARGS;
 if(!engineLock)return LEO_AUDIO_E_DISABLED;
 if(!eng_claim(&token))return LEO_AUDIO_E_BUSY;
 if(eng_open(&token,PCM_RATE,words)!=kIOReturnSuccess||eng_start(&token)!=kIOReturnSuccess)result=engError?engError:LEO_AUDIO_E_BUSY;
 else{
  uint64_t start=now_ns();
  while(engState==LEO_AUDIO_STATE_STARTING&&now_ns()-start<15000ULL*MS)IOSleep(10);
  if(engState!=LEO_AUDIO_STATE_RUNNING)result=engError?engError:LEO_AUDIO_E_START;
  else{
   uint8_t *ring=(uint8_t *)engHeader+LEO_AUDIO_SHM_HEADER_BYTES;
   uint32_t total=ms*(PCM_RATE/100U)/10U,pos=engFed+2048U,phase=0,step=hz*97391U;
   start=now_ns();
   while(sent<total&&engState==LEO_AUDIO_STATE_RUNNING&&now_ns()-start<(uint64_t)(ms+3000U)*MS){
    uint32_t fed=engFed;
    while(sent<total&&(int32_t)(pos-fed)<4096){
     uint32_t edge=sent<total-1U-sent?sent:total-1U-sent,at=(pos&(LEO_AUDIO_RING_FRAMES-1U))*4U;
     int v=sine1024(phase>>16)*(edge<256U?(int)edge:256)*6000/(1024*256);
     phase+=step;
     ring[at]=ring[at+2U]=(uint8_t)v;ring[at+1U]=ring[at+3U]=(uint8_t)((uint32_t)v>>8);
     pos++;sent++;
    }
    engHeader[LEO_AUDIO_SHM_WRITE_END]=pos;
    IOSleep(5);
   }
   start=now_ns();
   while(engState==LEO_AUDIO_STATE_RUNNING&&(int32_t)(pos-engFed)>0&&now_ns()-start<2000ULL*MS)IOSleep(5);
   if(engState!=LEO_AUDIO_STATE_RUNNING)result=engError?engError:LEO_AUDIO_E_WRITE;
   else if(sent<total||(int32_t)(pos-engFed)>0)result=LEO_AUDIO_E_WRITE;
   IOSleep(60); /* let the last DSP buffers play out */
  }
 }
 out[0]=engState;out[1]=(uint32_t)engError;out[2]=engFed;out[3]=engDone;out[4]=engUnderruns;out[5]=engStarts;out[6]=sent;out[7]=last[0];
 eng_release(&token);
 uint64_t start=now_ns();
 while(engAlive&&now_ns()-start<5000ULL*MS)IOSleep(10);
 ALOG("engine test %u Hz %u ms result=%d state=%u error=%d fed=%u done=%u underruns=%u sent=%u",hz,ms,result,out[0],(int)out[1],out[2],out[3],out[4],sent);
 return result;
}
extern "C" { volatile int ios6leo_audio_published=0; }
extern "C" void ios6leo_register_audio(IOService *platform)
{
 int enabled=0;
 (void)PE_parse_boot_argn("leo_audio",&enabled,sizeof(enabled));
 if(!enabled||!platform||engineLock)return;
 if(!audioLock)audioLock=IOLockAlloc();
 if(!audioLock){ALOG("engine: no memory");return;}
 IOLock *lock=IOLockAlloc();
 IOS6LeoAudio *service=new IOS6LeoAudio;
 if(!lock||!service||!service->init()||!service->attach(platform)){
  if(service)service->release();if(lock)IOLockFree(lock);
  ALOG("engine: service not created");return;
 }
 engineLock=lock;engRegistered=1;ios6leo_audio_published=1;
 service->setName("IOS6LeoAudio");
 service->setProperty("LeoAudioInterface",(unsigned long long)1,32);
 service->setProperty("LeoAudioRingFrames",(unsigned long long)LEO_AUDIO_RING_FRAMES,32);
 service->registerService();
 /* Nothing else happens here: no hardware is touched until a client starts. */
 ALOG("engine registered (leo_audio=1)");
}
extern "C" void ios6leo_audio_last(uint32_t words[8])
{
 if(words)for(unsigned i=0;i<8;i++)words[i]=last[i];
}
#endif
