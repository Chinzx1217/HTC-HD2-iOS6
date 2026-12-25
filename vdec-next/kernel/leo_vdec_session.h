/* One film through the DSP's H.264 decoder: open, buffers, data in, pictures out, jump, end, close. Own code; plain C on top of leo_vdec.h.
 * tests/chain_test.c runs it on a PC against a made-up DSP.
 *
 * Facts: HTC's Linux for this phone (msm_q6vdec.c), its public header msm_q6vdec.h, and Qualcomm's public library on top of it
 * (hardware/qcom/media, qdsp6/vdec: adsp.c, vdec.cpp): numbers of the calls, layout of the messages, order of the buffers, src_id.
 *
 * - The DSP gets addresses only inside the pool. The caller names buffers by number, never by address.
 * - The pool belongs to the DSP from SETBUFFERS until it has answered CLOSE and DETACH. If those answers do not come, the pool stays
 *   its property (`zombie`); the next film asks again and is refused until they have come. Memory is never taken back on a guess.
 * - A failed film does not switch anything off, each film tries again. Only when the channel itself is damaged or the DSP closed it
 *   (then the sound is gone too) nothing more is written until the phone starts again.
 * - One caller at a time (the owner sees to that). */
#ifndef LEO_VDEC_SESSION_H
#define LEO_VDEC_SESSION_H
#include "leo_vdec.h"
#include "leo_sps.h"

enum { VDEC_CALL_SETBUFFERS=10, VDEC_CALL_QUEUE=12, VDEC_CALL_EOS=13, VDEC_CALL_FLUSH=14, VDEC_CALL_REUSE=15 };
enum { VDEC_REGION=0x0106e429, VDEC_EVENT_FRAME=0xdec0de00, VDEC_EVENT_INPUT=0xdec0de01, VDEC_COOKIE=0x4c560000 };
enum { VDEC_NO_MEMORY=-6, VDEC_BAD_FILM=-7, VDEC_BUSY=-8, VDEC_BAD_CALL=-9 };        /* beside those of leo_vdec.h; nothing was sent */
enum { LEO_VDEC_CALL_MS=2000, LEO_VDEC_CLOSE_MS=1000, LEO_VDEC_IN=16, LEO_VDEC_OUT=32, LEO_VDEC_NOTES=96, LEO_VDEC_HEAD=300,
       LEO_VDEC_MAX_W=864, LEO_VDEC_MAX_H=864, LEO_VDEC_MAX_MB=54*30, LEO_VDEC_HELD=2 };
enum { VDEC_NONE=0, VDEC_FRAME=1, VDEC_END=2, VDEC_FAILED=3, VDEC_LOST=4 };           /* what leo_vs_next gives */

typedef struct {uint32_t kind,index,tsLo,tsHi,width,height,x1,y1,x2,y2,concealed;} leo_vdec_picture;
typedef struct {
 uint32_t at,bytes,count;                               /* first byte in the pool, bytes of one, how many */
} leo_vdec_part;
typedef struct {
 leo_vdec *v;const leo_vdec_io *io;
 void (*clean)(void *,uint32_t,uint32_t);               /* pool bytes that the processor wrote: out to the memory */
 void (*drop)(void *,uint32_t,uint32_t);                /* pool bytes that the DSP wrote: forget old copies */
 uint32_t pool,poolBytes;                               /* physical address, on a page */
 int open,failed,zombie,why;                            /* why: of the last failure */
 leo_sps film;leo_vdec_part part[4];                    /* input, output, work 1, work 2 */
 uint32_t outUsed;                                      /* bytes of an output buffer as the DSP asked; part[1].bytes is that up to the next page */
 uint32_t queueMax,flying;                              /* flying: inputs at the DSP */
 uint8_t inAway[LEO_VDEC_IN],outAway[LEO_VDEC_OUT];uint32_t outId[LEO_VDEC_OUT];
 leo_vdec_picture note[LEO_VDEC_NOTES];uint32_t noteAt,notes,flushed;
 uint32_t sent,frames,errors,odd,frameBytes,lastStatus; /* counters for the log */
} leo_vdec_session;

static void vs_note(void *who,const uint8_t *p,uint32_t n)
{
 leo_vdec_session *s=(leo_vdec_session *)who;uint32_t id,i;leo_vdec_picture *e;
 if(n<12U)return;
 id=vd_get(p);n-=12U;p+=12U;                            /* id, one word nobody reads, bytes that follow */
 if(id==VDEC_EVENT_INPUT){
  uint32_t slot=n>=4U?vd_get(p)^VDEC_COOKIE:~0U;
  if(slot<s->part[0].count&&s->inAway[slot]){s->inAway[slot]=0;s->flying--;}else s->odd++;
  return;
 }
 if(id!=VDEC_EVENT_FRAME||n<4U){s->odd++;return;}
 s->lastStatus=vd_get(p);
 if(s->lastStatus==3U){s->flushed++;return;}
 if(s->lastStatus==1U){s->errors++;}
 else if(s->lastStatus!=0U&&s->lastStatus!=2U&&s->lastStatus!=4U){s->odd++;return;}
 if(s->notes==LEO_VDEC_NOTES){s->failed=1;s->why=VDEC_DAMAGED;return;}
 e=&s->note[(s->noteAt+s->notes)%LEO_VDEC_NOTES];
 for(i=0;i<sizeof(*e)/4U;i++)((uint32_t *)(void *)e)[i]=0;
 if(s->lastStatus==0U){
  uint32_t off,index;
  s->frameBytes=n;
  if(n<56U){s->failed=1;s->why=VDEC_DAMAGED;return;}
  off=vd_get(p+4)-s->pool-s->part[1].at;index=s->part[1].bytes?off/s->part[1].bytes:~0U;
  if(index>=s->part[1].count||off!=index*s->part[1].bytes||s->outAway[index]){s->failed=1;s->why=VDEC_DAMAGED;return;}
  s->outAway[index]=1;s->outId[index]=vd_get(p+8);
  e->kind=VDEC_FRAME;e->index=index;e->tsLo=vd_get(p+16);e->tsHi=vd_get(p+20);e->width=vd_get(p+32);e->height=vd_get(p+36);
  e->x1=vd_get(p+40);e->y1=vd_get(p+44);e->x2=vd_get(p+48);e->y2=vd_get(p+52);
  if(n>=168U)e->concealed=vd_get(p+164);
 }else e->kind=s->lastStatus==4U?VDEC_END:s->lastStatus==2U?VDEC_FAILED:VDEC_LOST;
 s->notes++;
}
/* One call of the open session. SILENT leaves the channel usable: the answer is owed and will be thrown away if it still comes. */
static int vs_call(leo_vdec_session *s,uint32_t msgid,uint32_t ddi,uint32_t proto,const uint8_t *body,uint32_t n,uint32_t limit)
{
 leo_vdec *v=s->v;const leo_vdec_io *io=s->io;uint64_t from=io->now_ms(io->ctx);int good;
 if(v->dead)return VDEC_DEAD;
 v->want=msgid|0x80U;v->got=0;v->replyBytes=0;v->waiting=1;
 if(!vd_send(v,io,msgid,ddi,proto,body,n)){
  v->waiting=0;
  if(vd_far_open(v,io))return VDEC_SILENT;              /* the ring is full: it reads nothing */
  v->dead=1;return VDEC_DAMAGED;
 }
 for(;;){
  uint64_t t=io->now_ms(io->ctx)-from;
  good=vd_receive(v,io);
  if(!good||v->got||t>=limit)break;
  if(!vd_far_open(v,io)){good=0;break;}
  io->sleep_ms(io->ctx,1);
 }
 v->waiting=0;
 if(!good){v->dead=1;return VDEC_DAMAGED;}
 if(!v->got){if(!msgid)v->owed++;return VDEC_SILENT;}
 return v->replyBytes>=4U&&!vd_get(v->reply)?VDEC_OK:VDEC_REFUSED;
}
static int vs_word(leo_vdec_session *s,uint32_t ddi,uint32_t word){uint8_t b[4];vd_put(b,word);return vs_call(s,0,ddi,0,b,4U,LEO_VDEC_CALL_MS);}
static int vs_fail(leo_vdec_session *s,int why){if(!s->failed){s->failed=1;s->why=why;}return s->why;}
/* CLOSE and DETACH; only the answer to DETACH ends the DSP's claim on the pool. */
static int vs_end(leo_vdec_session *s)
{
 uint8_t b[4];int r;leo_vdec *v=s->v;
 if(!v->remote){s->zombie=0;s->open=0;return VDEC_OK;}
 vd_put(b,0);(void)vs_call(s,0,VDEC_CALL_CLOSE,0,b,4U,LEO_VDEC_CLOSE_MS);
 vd_put(b,v->token);r=vs_call(s,2U,0,0,b,4U,LEO_VDEC_CLOSE_MS);
 s->open=0;
 if(r!=VDEC_OK){s->zombie=1;s->why=r;return r;}
 s->zombie=0;v->remote=0;v->note=0;v->owed=0;return VDEC_OK;
}
static void leo_vs_close(leo_vdec_session *s){if(s->open)(void)vs_end(s);}

static int vs_region(leo_vdec_session *s,uint32_t type,uint32_t at,uint32_t bytes,uint32_t count,uint32_t last)
{
 const uint32_t w[7]={24U,type,VDEC_REGION,s->pool+at,bytes,count,last};uint8_t b[28];uint32_t i;
 if(at>s->poolBytes||bytes>s->poolBytes-at)return VDEC_NO_MEMORY;
 for(i=0;i<7U;i++)vd_put(b+i*4U,w[i]);
 return vs_call(s,0,VDEC_CALL_SETBUFFERS,5U,b,28U,LEO_VDEC_CALL_MS);
}
/* Where the four kinds lie in the pool; 0 = it does not fit. Output buffers begin on a page each, like Qualcomm's own library does it. */
static int vs_layout(leo_vdec_session *s)
{
 const uint32_t *q=s->v->req+1U;uint32_t i,at=0,extra;
 for(i=0;i<4U;i++){
  if(q[i*3U]>0x2000000U||q[i*3U+1U]>64U)return 0;
  s->part[i].bytes=q[i*3U];s->part[i].count=q[i*3U+1U];
 }
 if(!s->part[0].count||!s->part[1].count||s->part[0].count>LEO_VDEC_IN||s->part[1].count>LEO_VDEC_OUT||s->part[0].bytes<4096U)return 0;
 if(s->part[1].bytes<s->film.width*s->film.height*3U/2U)return 0;  /* another picture format */
 s->outUsed=s->part[1].bytes;s->part[1].bytes=(s->part[1].bytes+4095U)&~4095U;
 /* a few more than the least, if allowed and if there is room: pictures the player has not given back yet */
 for(extra=LEO_VDEC_HELD;;extra--){
  uint32_t n=s->part[1].count+extra,most=q[1U*3U+2U];uint64_t sum=0;
  if(extra&&(n>most||n>LEO_VDEC_OUT))continue;
  for(i=0;i<4U;i++)sum+=((uint64_t)s->part[i].bytes*(i==1U?n:s->part[i].count)+4095U)&~4095ULL;
  if(sum<=s->poolBytes){s->part[1].count=n;break;}
  if(!extra)return 0;
 }
 for(i=0;i<4U;i++){s->part[i].at=at;at+=(s->part[i].bytes*s->part[i].count+4095U)&~4095U;}
 return 1;
}
/* HEAD: SPS and PPS with start codes. TOKEN: another one for each film. */
static int leo_vs_open(leo_vdec_session *s,uint32_t token,const uint8_t *head,uint32_t bytes)
{
 leo_vdec *v=s->v;const leo_vdec_io *io=s->io;uint8_t body[100];uint8_t big[400];uint32_t state,size=0,i,n;const uint8_t *nal;int r;
 if(s->open)return VDEC_BUSY;
 n=leo_nal_find(head,bytes,7U,&nal);
 if(!n||bytes>LEO_VDEC_HEAD||!leo_sps_read(nal,n,&s->film)||!leo_nal_find(head,bytes,8U,&nal))return VDEC_BAD_FILM;
 if(s->film.level>31U||s->film.width<64U||s->film.height<64U||s->film.width>LEO_VDEC_MAX_W||s->film.height>LEO_VDEC_MAX_H||
    s->film.width*s->film.height>LEO_VDEC_MAX_MB*256U)return VDEC_BAD_FILM;
 if(!s->pool||(s->pool&4095U)||s->poolBytes<0x100000U)return VDEC_NO_MEMORY;
 if(v->dead)return VDEC_DEAD;
 state=vd_item(io,85U,&size);
 if(!state||size!=32U)return VDEC_NOT_READY;
 for(i=0;i<3U;i++)v->smsm[i]=vd_r(io,state+i*4U);
 if(((v->smsm[1]|v->smsm[2])&0x40U)||(v->smsm[0]&0x129U)!=0x129U)return VDEC_NOT_READY;
 if(!v->size&&!vd_find(v,io))return VDEC_NO_CHANNEL;
 r=vd_open(v,io);if(r)return r;
 if(s->zombie&&(r=vs_end(s))!=VDEC_OK)return r;          /* the last film's session still holds the pool */

 s->failed=s->why=0;s->flying=s->noteAt=s->notes=s->flushed=0;s->sent=s->frames=s->errors=s->odd=s->frameBytes=0;s->queueMax=0;
 for(i=0;i<LEO_VDEC_IN;i++)s->inAway[i]=0;
 for(i=0;i<LEO_VDEC_OUT;i++){s->outAway[i]=0;s->outId[i]=0;}
 for(i=0;i<4U;i++)s->part[i].at=s->part[i].bytes=s->part[i].count=0;
 v->token=token;v->remote=0;v->owed=0;v->note=vs_note;v->noteFor=s;
 for(i=0;i<100U;i++)body[i]=0;
 vd_put(body,LEO_VDEC_DEVICE);
 r=vs_call(s,1U,0,0,body,100U,LEO_VDEC_CALL_MS);
 if(r==VDEC_OK&&(v->replyBytes!=68U||!v->remote))r=VDEC_REFUSED;
 if(r){                                                  /* no address was given yet: the pool is free in any case */
  if(v->remote)(void)vs_end(s);
  s->zombie=0;v->remote=0;v->note=0;s->why=r;return r;
 }
 s->open=1;
 n=vd_init_body(big,s->film.width,s->film.height,head,bytes);
 r=vs_call(s,0,VDEC_CALL_INITIALIZE,13U,big,n,LEO_VDEC_CALL_MS);
 if(r==VDEC_OK){
  if(v->replyBytes<8U+VDEC_REQ_WORDS*4U||vd_get(v->reply+4)!=VDEC_REQ_WORDS*4U)r=VDEC_REFUSED;
  else{
   for(i=0;i<VDEC_REQ_WORDS;i++)v->req[i]=vd_get(v->reply+8U+i*4U);
   v->reqValid=1;s->queueMax=v->req[0];
   if(!vs_layout(s))r=VDEC_NO_MEMORY;
  }
 }
 if(r==VDEC_OK)r=vs_region(s,0,s->part[0].at,s->part[0].bytes*s->part[0].count,s->part[0].count,1U);
 for(i=0;r==VDEC_OK&&i<s->part[1].count;i++)r=vs_region(s,1U,s->part[1].at+i*s->part[1].bytes,s->outUsed,1U,i+1U==s->part[1].count);
 for(i=2;r==VDEC_OK&&i<4U;i++)if(s->part[i].count)r=vs_region(s,i,s->part[i].at,s->part[i].bytes*s->part[i].count,s->part[i].count,1U);
 if(r==VDEC_OK&&s->failed)r=s->why;
 if(r){(void)vs_end(s);s->why=r;}
 return r;
}
/* A free input buffer, or VDEC_BUSY: take pictures first. */
static int leo_vs_slot(leo_vdec_session *s)
{
 uint32_t i;
 if(!s->open||s->failed)return s->failed?s->why:VDEC_BAD_CALL;
 if(!vd_receive(s->v,s->io)){s->v->dead=1;return vs_fail(s,VDEC_DAMAGED);}
 if(s->queueMax&&s->flying>=s->queueMax)return VDEC_BUSY;
 for(i=0;i<s->part[0].count;i++)if(!s->inAway[i])return (int)i;
 return VDEC_BUSY;
}
/* One whole picture with start codes lies in input buffer SLOT. */
static int leo_vs_send(leo_vdec_session *s,uint32_t slot,uint32_t bytes,uint32_t tsLo,uint32_t tsHi)
{
 uint8_t b[36];uint32_t i;int r;
 if(!s->open||slot>=s->part[0].count||s->inAway[slot]||!bytes||bytes>s->part[0].bytes)return VDEC_BAD_CALL;
 if(s->failed)return s->why;
 {const uint32_t w[9]={28U,s->pool+s->part[0].at+slot*s->part[0].bytes,VDEC_COOKIE|slot,bytes,tsLo,tsHi,0,0,4U};for(i=0;i<9U;i++)vd_put(b+i*4U,w[i]);}
 s->clean(s->io->ctx,s->part[0].at+slot*s->part[0].bytes,bytes);
 s->inAway[slot]=1;s->flying++;                          /* before the call: the event may overtake the answer */
 r=vs_call(s,0,VDEC_CALL_QUEUE,8U,b,36U,LEO_VDEC_CALL_MS);
 if(r==VDEC_OK&&s->v->replyBytes>=12U&&vd_get(s->v->reply+8))r=VDEC_REFUSED;    /* queue full or wrong state */
 if(r)return vs_fail(s,r);
 s->sent++;return s->failed?s->why:VDEC_OK;
}
/* Waits up to MS for a picture (or the end). VDEC_NONE also when only an input buffer came free. */
static uint32_t leo_vs_next(leo_vdec_session *s,uint32_t ms,leo_vdec_picture *p)
{
 uint64_t from=s->io->now_ms(s->io->ctx);uint32_t was=s->flying,i;
 for(i=0;i<sizeof(*p)/4U;i++)((uint32_t *)(void *)p)[i]=0;
 if(!s->open)return p->kind=VDEC_FAILED;
 for(;;){
  uint64_t t=s->io->now_ms(s->io->ctx)-from;
  if(!vd_receive(s->v,s->io)){s->v->dead=1;vs_fail(s,VDEC_DAMAGED);}
  else if(!vd_far_open(s->v,s->io)){s->v->dead=1;vs_fail(s,VDEC_DAMAGED);}
  if(s->failed)return p->kind=VDEC_FAILED;
  if(s->notes){
   *p=s->note[s->noteAt];s->noteAt=(s->noteAt+1U)%LEO_VDEC_NOTES;s->notes--;
   if(p->kind==VDEC_FAILED)vs_fail(s,VDEC_REFUSED);
   if(p->kind==VDEC_FRAME){s->frames++;s->drop(s->io->ctx,s->part[1].at+p->index*s->part[1].bytes,s->film.width*s->film.height*3U/2U);}
   return p->kind;
  }
  if(t>=ms||s->flying<was)return VDEC_NONE;
  s->io->sleep_ms(s->io->ctx,1);
 }
}
static int leo_vs_give(leo_vdec_session *s,uint32_t index)
{
 int r;
 if(!s->open||index>=s->part[1].count||!s->outAway[index])return VDEC_BAD_CALL;
 if(s->failed)return s->why;
 s->outAway[index]=0;                                    /* before the call: it may be filled again at once */
 r=vs_word(s,VDEC_CALL_REUSE,s->outId[index]);
 return r?vs_fail(s,r):VDEC_OK;
}
/* No more data: the pictures still inside come out, then VDEC_END. */
static int leo_vs_finish(leo_vdec_session *s)
{
 int r;
 if(!s->open)return VDEC_BAD_CALL;
 if(s->failed)return s->why;
 r=vs_word(s,VDEC_CALL_EOS,0);
 return r?vs_fail(s,r):VDEC_OK;
}
/* A jump: throw everything inside away. Pictures the caller holds stay his; the next data must begin with a key picture. */
static int leo_vs_flush(leo_vdec_session *s)
{
 uint32_t i,was=s->flushed;uint64_t from;int r;
 if(!s->open)return VDEC_BAD_CALL;
 if(s->failed)return s->why;
 r=vs_word(s,VDEC_CALL_FLUSH,2U);                        /* 2 = both ways */
 if(r)return vs_fail(s,r);
 from=s->io->now_ms(s->io->ctx);
 while(s->flushed==was){
  uint64_t t=s->io->now_ms(s->io->ctx)-from;
  if(!vd_receive(s->v,s->io)){s->v->dead=1;return vs_fail(s,VDEC_DAMAGED);}
  if(s->failed)return s->why;
  if(s->flushed!=was)break;
  if(t>=LEO_VDEC_CALL_MS)return vs_fail(s,VDEC_SILENT);
  s->io->sleep_ms(s->io->ctx,1);
 }
 while(s->notes){                                        /* finished ones nobody took */
  leo_vdec_picture p=s->note[s->noteAt];
  s->noteAt=(s->noteAt+1U)%LEO_VDEC_NOTES;s->notes--;
  if(p.kind==VDEC_FRAME&&(r=leo_vs_give(s,p.index))!=VDEC_OK)return r;
 }
 for(i=0;i<LEO_VDEC_IN;i++)s->inAway[i]=0;
 s->flying=0;return VDEC_OK;
}
#endif
