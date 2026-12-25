/* The video decoder of the QDSP6, first contact: open it, ask it, close it. Own code; plain C, no kernel types (test_vdec.c runs it on a PC).
 * Facts from HTC's Linux for this phone (qdsp6_1550/msm_q6vdec.c, dal.c) and its public header msm_q6vdec.h:
 * device 0x02000026 on the channel DAL_AQ_VID, plain attach, INITIALIZE = call 9 with prototype 13, CLOSE = 5 then DETACH.
 *
 * - The device is NEVER asked for its version (call 6): the source says that hangs the decoder. There is no code for it here.
 * - No buffer address is ever given to the DSP here. That is leo_vdec_session.h (films), which stands on this file.
 * - One caller at a time (the owner sees to that). It has its own channel and its own receiver; the sound's are not used.
 * - No answer within 5 s (Linux's limit), a damaged ring or a damaged message = `dead` until the next start: from then on
 *   nothing at all is written, not even a close. No second try. */
#ifndef LEO_VDEC_H
#define LEO_VDEC_H
#include <stdint.h>

typedef struct {
 void *ctx;
 uint32_t (*rd32)(void *,uint32_t);void (*wr32)(void *,uint32_t,uint32_t);   /* offsets in the shared memory, 1 MB */
 uint8_t (*rd8)(void *,uint32_t);void (*wr8)(void *,uint32_t,uint8_t);
 void (*fence)(void *);void (*kick)(void *);                                 /* kick: "look at your channels" to the QDSP6 */
 void (*sleep_ms)(void *,uint32_t);uint64_t (*now_ms)(void *);
} leo_vdec_io;

enum { LEO_VDEC_DEVICE=0x02000026, LEO_VDEC_WAIT_MS=5000, LEO_VDEC_OPEN_MS=1000, LEO_VDEC_SMEM=0x100000 };
enum { VDEC_CALL_CLOSE=5, VDEC_CALL_INITIALIZE=9 };
enum { VDEC_CONFIG_WORDS=13, VDEC_REQ_WORDS=13 };   /* 2 events + 11 words of vdec_config; vdec_buf_req */
enum { /* end of a run, and of a step */
 VDEC_OK=0,
 VDEC_REFUSED=1,       /* the DSP answered with an error */
 VDEC_SILENT=-1,       /* no answer: dead */
 VDEC_DAMAGED=-2,      /* the ring or a message makes no sense, or the DSP closed the channel: dead */
 VDEC_NO_CHANNEL=-3,   /* DAL_AQ_VID is not in the table, nothing was written */
 VDEC_NOT_READY=-4,    /* the sound has not announced this processor yet, or a reset is going on; nothing was written */
 VDEC_DEAD=-5          /* dead from before, nothing was written */
};
enum { VDEC_STEP_OPEN, VDEC_STEP_ATTACH, VDEC_STEP_INIT, VDEC_STEP_CLOSE, VDEC_STEP_DETACH, VDEC_STEPS };
typedef struct {int done,result;uint32_t status,bytes,ms;} leo_vdec_step;

typedef struct {
 uint32_t tx,rx,txd,rxd,size,cid;                    /* half channels and rings; size 0 = not looked for yet */
 int ready,dead;
 uint32_t token,remote;                              /* our name, the DSP's name for this session */
 uint32_t want;int waiting,got;uint32_t replyBytes;uint8_t reply[512];
 uint32_t events,strays,lastEvent;                   /* asynchronous messages, messages for nobody: counted, never acted on */
 uint32_t accLen;uint8_t acc[1056];
 leo_vdec_step step[VDEC_STEPS];
 uint32_t req[VDEC_REQ_WORDS];int reqValid;          /* what the decoder wants: queue, then size/min/max of input, output, work 1, work 2 */
 uint32_t smsm[3];
 uint32_t owed;                                      /* answers that never came: a late one must not be taken for the next call's */
 void (*note)(void *,const uint8_t *,uint32_t);void *noteFor;   /* asynchronous messages for this session; 0 = only counted */
} leo_vdec;

/* Baseline, level 3.0, 3 reference pictures, progressive; made by check.py, which also takes them apart again. */
static const uint8_t leo_vdec_head360[]={0x00,0x00,0x00,0x01,0x67,0x42,0xc0,0x1e,0xd9,0x00,0xa0,0x2f,0xf9,0x50,0x00,0x00,0x00,0x01,0x68,0xce,0x3c,0x80};
static const uint8_t leo_vdec_head480[]={0x00,0x00,0x00,0x01,0x67,0x42,0xc0,0x1e,0xd9,0x00,0xd8,0x3d,0xe6,0xd0,0x00,0x00,0x00,0x01,0x68,0xce,0x3c,0x80};

enum { VS_CLOSED=0,VS_OPENING=1,VS_OPENED=2,VS_FLUSHING=3,VS_CLOSING=4 };
enum { VH_STATE=0,VH_DSR=4,VH_CTS=5,VH_CD=6,VH_FHEAD=8,VH_FTAIL=9,VH_FSTATE=10,VH_TAIL=12,VH_HEAD=16 };

static uint32_t vd_get(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void vd_put(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint32_t vd_r(const leo_vdec_io *io,uint32_t at){uint32_t v;io->fence(io->ctx);v=io->rd32(io->ctx,at);io->fence(io->ctx);return v;}
static void vd_w(const leo_vdec_io *io,uint32_t at,uint32_t v){io->wr32(io->ctx,at,v);io->fence(io->ctx);}
static void vd_wb(const leo_vdec_io *io,uint32_t at,uint8_t v){io->wr8(io->ctx,at,v);io->fence(io->ctx);}

static uint32_t vd_item(const leo_vdec_io *io,uint32_t id,uint32_t *size)
{
 uint32_t e=0xd0U+id*16U,off,n;
 *size=0;if(id>=512U||!vd_r(io,e))return 0;
 off=vd_r(io,e+4U);n=vd_r(io,e+8U);
 if(off<0x20d0U||off>=LEO_VDEC_SMEM||n>LEO_VDEC_SMEM-off||(off&3U))return 0;
 *size=n;return off;
}
static int vd_find(leo_vdec *v,const leo_vdec_io *io)
{
 static const char name[]="DAL_AQ_VID";
 uint32_t tsize=0,table=vd_item(io,13U,&tsize),n,i;
 if(!table||tsize<64U*32U)return 0;
 for(n=0;n<64U;n++){
  uint32_t e=table+n*32U,ssz=0,fsz=0,st,fifo,cid;
  if(!vd_r(io,e+28U)||(vd_r(io,e+24U)&0xffU)!=1U)continue;      /* used, and between this processor and the QDSP6 */
  for(i=0;i<sizeof(name);i++)if(io->rd8(io->ctx,e+i)!=(uint8_t)name[i])break;
  if(i!=sizeof(name))continue;
  cid=vd_r(io,e+20U);if(cid>=64U)return 0;
  st=vd_item(io,14U+cid,&ssz);fifo=vd_item(io,338U+cid,&fsz);
  if(st&&ssz==40U&&fifo&&fsz>=2048U&&!(fsz&(fsz-1U))){v->tx=st;v->rx=st+20U;v->txd=fifo;v->rxd=fifo+fsz/2U;v->size=fsz/2U;}
  else if(st&&ssz==16424U){v->tx=st;v->txd=st+20U;v->rx=st+8212U;v->rxd=st+8232U;v->size=8192U;}
  else return 0;
  v->cid=cid;return 1;
 }
 return 0;
}
static void vd_state(const leo_vdec *v,const leo_vdec_io *io,uint32_t state)
{
 uint8_t on=state==VS_OPENED;
 vd_wb(io,v->tx+VH_DSR,on);vd_wb(io,v->tx+VH_CTS,on);vd_wb(io,v->tx+VH_CD,on);
 vd_w(io,v->tx+VH_STATE,state);vd_wb(io,v->tx+VH_FSTATE,1);io->kick(io->ctx);
}
static int vd_far_open(const leo_vdec *v,const leo_vdec_io *io){uint32_t r=vd_r(io,v->rx+VH_STATE);return r==VS_OPENED||r==VS_FLUSHING;}
static int vd_open(leo_vdec *v,const leo_vdec_io *io)
{
 uint64_t from=io->now_ms(io->ctx);uint32_t was=vd_r(io,v->tx+VH_STATE);unsigned n=0;
 if(v->ready){
  if(was==VS_OPENED&&vd_far_open(v,io))return VDEC_OK;
  v->dead=1;return VDEC_DAMAGED;                                  /* it was open and is not any more */
 }
 if(was!=VS_CLOSED&&was!=VS_CLOSING){                             /* left open by what ran before iOS */
  vd_state(v,io,VS_CLOSED);
  while(vd_r(io,v->rx+VH_STATE)==VS_OPENED&&io->now_ms(io->ctx)-from<200U)io->sleep_ms(io->ctx,1);
  from=io->now_ms(io->ctx);
 }
 vd_w(io,v->rx+VH_TAIL,0);vd_w(io,v->tx+VH_HEAD,0);v->accLen=0;
 vd_state(v,io,VS_OPENING);
 while(!vd_far_open(v,io)){
  if(io->now_ms(io->ctx)-from>=LEO_VDEC_OPEN_MS){vd_state(v,io,VS_CLOSED);v->dead=1;return VDEC_SILENT;}
  io->sleep_ms(io->ctx,1);if(!(++n&31U))io->kick(io->ctx);
 }
 vd_state(v,io,VS_OPENED);v->ready=1;return VDEC_OK;
}
/* Takes what the DSP sent. 0 = the ring or a message is damaged. */
static int vd_receive(leo_vdec *v,const leo_vdec_io *io)
{
 const uint32_t mask=v->size-1U;unsigned pass;int moved=0;
 for(pass=0;pass<64U;pass++){
  uint32_t head=vd_r(io,v->rx+VH_HEAD),tail=vd_r(io,v->rx+VH_TAIL),n,i;
  if(head>=v->size||tail>=v->size)return 0;
  n=(head-tail)&mask;
  if(!n)break;
  if(n>sizeof(v->acc)-v->accLen)n=(uint32_t)sizeof(v->acc)-v->accLen;
  for(i=0;i<n;i++)v->acc[v->accLen+i]=io->rd8(io->ctx,v->rxd+((tail+i)&mask));
  io->fence(io->ctx);v->accLen+=n;vd_w(io,v->rx+VH_TAIL,(tail+n)&mask);moved=1;
  while(v->accLen>=16U){
   uint32_t len=vd_get(v->acc)&0xffffU,msg=v->acc[7],from=vd_get(v->acc+8),to=vd_get(v->acc+12);
   if(len<16U||len>528U||v->acc[2]!=0x11U)return 0;
   if(v->accLen<len)break;
   if(msg==0xc0U){
    v->events++;v->lastEvent=len>=20U?vd_get(v->acc+16):0U;
    if(v->note&&to==v->token)v->note(v->noteFor,v->acc+16,len-16U);
   }else if(msg==0x80U&&v->owed&&to==v->token){v->owed--;v->strays++;}
   else if(v->waiting&&to==v->token&&msg==v->want){
    if(!v->remote)v->remote=from;
    for(i=0;i<len-16U;i++)v->reply[i]=v->acc[16U+i];
    v->replyBytes=len-16U;v->got=1;v->waiting=0;
   }else v->strays++;
   for(i=len;i<v->accLen;i++)v->acc[i-len]=v->acc[i];
   v->accLen-=len;
  }
 }
 if(vd_r(io,v->rx+VH_FHEAD)&0xffffffU){                            /* the three flags, as the sound does it */
  if(io->rd8(io->ctx,v->rx+VH_FHEAD))vd_wb(io,v->rx+VH_FHEAD,0);
  if(io->rd8(io->ctx,v->rx+VH_FTAIL))vd_wb(io,v->rx+VH_FTAIL,0);
  if(io->rd8(io->ctx,v->rx+VH_FSTATE))vd_wb(io,v->rx+VH_FSTATE,0);
 }
 if(moved){vd_wb(io,v->tx+VH_FTAIL,1);io->kick(io->ctx);}
 return 1;
}
static int vd_send(leo_vdec *v,const leo_vdec_io *io,uint32_t msgid,uint32_t ddi,uint32_t proto,const uint8_t *body,uint32_t n)
{
 uint8_t h[16];const uint32_t mask=v->size-1U,total=n+16U;uint32_t head,tail,i;
 if(vd_r(io,v->tx+VH_STATE)!=VS_OPENED||!vd_far_open(v,io))return 0;
 head=vd_r(io,v->tx+VH_HEAD);tail=vd_r(io,v->tx+VH_TAIL);
 if(head>=v->size||tail>=v->size||mask-((head-tail)&mask)<total)return 0;   /* one message at a time: the ring is empty or something is wrong */
 vd_put(h,total|0x110000U);vd_put(h+4,ddi|proto<<16|msgid<<24);vd_put(h+8,v->token);vd_put(h+12,v->remote);
 for(i=0;i<total;i++)io->wr8(io->ctx,v->txd+((head+i)&mask),i<16U?h[i]:body[i-16U]);
 io->fence(io->ctx);vd_w(io,v->tx+VH_HEAD,(head+total)&mask);vd_wb(io,v->tx+VH_FHEAD,1);io->kick(io->ctx);
 return 1;
}
/* One message and its answer. The first word of the answer is the status. */
static int vd_call(leo_vdec *v,const leo_vdec_io *io,int which,uint32_t msgid,uint32_t ddi,uint32_t proto,const uint8_t *body,uint32_t n)
{
 leo_vdec_step *s=&v->step[which];uint64_t from=io->now_ms(io->ctx);int good=1;
 s->done=1;v->want=msgid|0x80U;v->got=0;v->replyBytes=0;v->waiting=1;
 if(!vd_send(v,io,msgid,ddi,proto,body,n)){v->waiting=0;v->dead=1;return s->result=VDEC_DAMAGED;}
 for(;;){
  uint64_t t=io->now_ms(io->ctx)-from;                             /* before the look: a late thread still looks once more */
  good=vd_receive(v,io);s->ms=(uint32_t)t;
  if(!good||v->got||t>=LEO_VDEC_WAIT_MS)break;
  if(!vd_far_open(v,io)){good=0;break;}
  io->sleep_ms(io->ctx,1);
 }
 v->waiting=0;
 if(!v->got){v->dead=1;return s->result=good?VDEC_SILENT:VDEC_DAMAGED;}
 if(!good)v->dead=1;
 s->bytes=v->replyBytes;s->status=v->replyBytes>=4U?vd_get(v->reply):0xffffffffU;
 return s->result=s->status?VDEC_REFUSED:VDEC_OK;
}
/* INITIALIZE: length + events + config, length + header, room for the answer. Returns the bytes. */
static uint32_t vd_init_body(uint8_t *b,uint32_t width,uint32_t height,const uint8_t *head,uint32_t n)
{
 uint32_t c[VDEC_CONFIG_WORDS]={0xdec0de00U,0xdec0de01U,0x34363268U /* h264 */,0,0,0 /* order */,1 /* tell when an input buffer is free */,
  0,1 /* start codes */,0,0,0,0},i,at=0;
 c[3]=width;c[4]=height;
 vd_put(b,sizeof(c));at=4;for(i=0;i<VDEC_CONFIG_WORDS;i++,at+=4U)vd_put(b+at,c[i]);
 vd_put(b+at,n);at+=4U;for(i=0;i<n;i++)b[at+i]=head[i];
 for(;i&3U;i++)b[at+i]=0;
 at+=i;vd_put(b+at,VDEC_REQ_WORDS*4U);return at+4U;
}
/* lines: 0 = probe (attach, close), 360 or 480 = also ask what that size needs. */
static int leo_vdec_run(leo_vdec *v,const leo_vdec_io *io,uint32_t token,uint32_t lines)
{
 uint8_t body[256];uint32_t i,n,state,size=0;int r,end;uint64_t from;
 for(i=0;i<VDEC_STEPS;i++){leo_vdec_step none={0,0,0,0,0};v->step[i]=none;}
 v->reqValid=0;v->events=v->strays=v->lastEvent=0;
 if(v->dead)return VDEC_DEAD;
 state=vd_item(io,85U,&size);
 if(!state||size!=32U)return VDEC_NOT_READY;
 for(i=0;i<3U;i++)v->smsm[i]=vd_r(io,state+i*4U);
 if(((v->smsm[1]|v->smsm[2])&0x40U)||(v->smsm[0]&0x129U)!=0x129U)return VDEC_NOT_READY;
 if(!v->size&&!vd_find(v,io))return VDEC_NO_CHANNEL;
 from=io->now_ms(io->ctx);r=vd_open(v,io);
 v->step[VDEC_STEP_OPEN].done=1;v->step[VDEC_STEP_OPEN].result=r;v->step[VDEC_STEP_OPEN].ms=(uint32_t)(io->now_ms(io->ctx)-from);
 if(r)return r;

 v->token=token;v->remote=0;
 for(i=0;i<100U;i++)body[i]=0;
 vd_put(body,LEO_VDEC_DEVICE);
 end=vd_call(v,io,VDEC_STEP_ATTACH,1U,0,0,body,100U);
 if(!v->dead&&!end&&(v->replyBytes!=68U||!v->remote))end=v->step[VDEC_STEP_ATTACH].result=VDEC_REFUSED;
 if(!v->dead&&!end){
  if(lines){
   const uint8_t *head=lines==480U?leo_vdec_head480:leo_vdec_head360;
   n=lines==480U?(uint32_t)sizeof(leo_vdec_head480):(uint32_t)sizeof(leo_vdec_head360);
   n=vd_init_body(body,lines==480U?864U:640U,lines==480U?480U:368U,head,n);
   end=vd_call(v,io,VDEC_STEP_INIT,0,VDEC_CALL_INITIALIZE,13U,body,n);
   if(!v->dead&&!end){
    if(v->replyBytes>=8U+VDEC_REQ_WORDS*4U&&vd_get(v->reply+4)==VDEC_REQ_WORDS*4U){
     for(i=0;i<VDEC_REQ_WORDS;i++)v->req[i]=vd_get(v->reply+8U+i*4U);
     v->reqValid=1;
    }else end=v->step[VDEC_STEP_INIT].result=VDEC_REFUSED;       /* another version of the struct */
   }
  }
  if(!v->dead){vd_put(body,0);r=vd_call(v,io,VDEC_STEP_CLOSE,0,VDEC_CALL_CLOSE,0,body,4U);if(!end||v->dead)end=r;}
 }
 if(!v->dead&&v->remote){vd_put(body,v->token);r=vd_call(v,io,VDEC_STEP_DETACH,2U,0,0,body,4U);if(!end||v->dead)end=r;}
 v->remote=0;
 return end;
}
#endif
