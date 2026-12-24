#ifndef LEO_TOUCH_MULTI_H
#define LEO_TOUCH_MULTI_H
#include <stdint.h>
#include "IOS7LeoTouchWire.h"
#include "leo_touch_tap.h"
/* Two fingers, boot-arg leo_touch_multi (0 = off, the one-finger path is used).
 * Bits: 1 = on; 2 = a movement goes on while the panel sees both fingers in one
 * column or row (they may change sides); 4 = show shared columns/rows as reported.
 *
 * The panel gives at most two points, each a column (x) and a row (y). Fingers
 * closer than about a finger's width in one axis share that value: both points then
 * carry the same x (seen on the phone, 11 reports in a row). iOS identifies a
 * finger by its index, so a finger keeps its slot from landing to lifting, and:
 *  - points are matched to the slots by distance; if exchanging the two rows fits
 *    the fingers' history far better than the panel's own pairs, they are exchanged;
 *  - with a shared value the finger already down stays where it was (if the panel's
 *    value is within LEO_MULTI_SHARE px) and the other one goes to the far side,
 *    because the shared value lies between the two.
 * A single finger in slot 0 produces exactly the bytes of the one-finger path.
 * Pure arithmetic, no I/O; the caller serializes. */
#define LEO_MULTI_SHARE 64
#define LEO_MULTI_TAP 5U /* points of tap steadiness while two fingers are down */
#define LEO_MULTI_REST_NS 80000000ULL
#define LEO_MULTI_CROSS 2U
#define LEO_MULTI_PLAIN 4U

typedef struct LeoMultiSlot {
 uint32_t down;
 int32_t at[2],move[2]; /* place on the panel and last step, px */
 uint16_t x,y;          /* what iOS was told */
 LeoTouchTap tap;
} LeoMultiSlot;
typedef struct LeoMultiTouch {
 LeoMultiSlot slot[2];
 uint32_t shared[2];    /* the last report had one x (0) or y (1) for both */
 int32_t half[2],drift[2]; /* slot 0 minus the shared value; its change per report */
 uint64_t sentNs;
 uint32_t pairs,exchanged,sharedReports; /* counters for the serial command */
} LeoMultiTouch;
/* change: 1 = landed, 2 = lifted, 0 = still down. */
typedef struct LeoMultiFrame {
 uint32_t count;
 struct {uint32_t slot,change;uint16_t x,y;} finger[2];
} LeoMultiFrame;
struct __attribute__((packed)) LeoHIDFrame {
 LeoHIDHeader header;
 LeoHIDDigitizer hand,finger[2];
};
typedef char LeoHIDFrame328[(sizeof(LeoHIDFrame)==328)?1:-1];

static inline void leo_multi_reset(LeoMultiTouch *m)
{
 uint32_t a=m->pairs,b=m->exchanged,c=m->sharedReports;
 LeoMultiTouch zero=LeoMultiTouch();*m=zero;m->pairs=a;m->exchanged=b;m->sharedReports=c;
}
static inline int32_t leo_multi_clamp(int32_t v,int32_t low,int32_t high)
{return v<low?low:v>high?high:v;}
/* Same calibration as leo_touch_transport.c scale(). */
static inline int32_t leo_multi_scale(uint32_t v,uint32_t upper,uint32_t pixels)
{
 if(v<6U)v=6U;
 if(v>upper)v=upper;
 return (int32_t)((v-6U)*(pixels-1U)/(upper-6U));
}
static inline void leo_multi_point(const uint8_t *b,int32_t p[2])
{
 p[0]=leo_multi_scale(b[1]|((uint32_t)(b[0]&0xf0U)<<4),576U,480U);
 p[1]=leo_multi_scale(b[2]|((uint32_t)(b[0]&0x0fU)<<8),952U,800U);
}
/* Squared distance of a point to where a slot is expected; skip = axis bits that say nothing. */
static inline uint32_t leo_multi_cost(const LeoMultiSlot *s,int32_t x,int32_t y,uint32_t skip)
{
 int32_t dx=x-s->at[0]-s->move[0]/2,dy=y-s->at[1]-s->move[1]/2;
 return (skip&1U?0U:(uint32_t)(dx*dx))+(skip&2U?0U:(uint32_t)(dy*dy));
}
static inline void leo_multi_place(LeoMultiSlot *s,const int32_t p[2],uint32_t fresh)
{
 for(int a=0;a<2;a++){s->move[a]=fresh?0:leo_multi_clamp(p[a]-s->at[a],-60,60);s->at[a]=p[a];}
}
/* Two points: fills to[slot]. */
static inline void leo_multi_match(LeoMultiTouch *m,int32_t p[2][2],uint32_t mode,int32_t to[2][2])
{
 uint32_t both=m->slot[0].down && m->slot[1].down,one=m->slot[0].down!=m->slot[1].down;
 uint32_t shared[2],skip=0,best[2]={0,0},cost[2]={UINT32_MAX,UINT32_MAX},pick,a;
 for(a=0;a<2;a++){
  int32_t d=p[0][a]-p[1][a];
  shared[a]=d>=-1 && d<=1;
  /* Coming out of a shared column the history says nothing about the sides. */
  if(shared[a] || (m->shared[a] && !(mode&LEO_MULTI_CROSS)))skip|=1U<<a;
 }
 pick=0;
 if(both || one){
  /* bit 0: slot 0 takes point 1; bit 1: the rows are exchanged */
  for(uint32_t k=0;k<4;k++){
   const int32_t *x=p[k&1U],*y=p[((k&1U)^(k>>1))];
   const int32_t *ox=p[(k&1U)^1U],*oy=p[((k&1U)^(k>>1))^1U];
   uint32_t c=0;
   if(m->slot[0].down)c+=leo_multi_cost(&m->slot[0],x[0],y[1],skip);
   if(m->slot[1].down)c+=leo_multi_cost(&m->slot[1],ox[0],oy[1],skip);
   if(c<cost[k>>1]){cost[k>>1]=c;best[k>>1]=k;}
  }
  pick=best[0];
  if(!skip && cost[1]*4U+1600U<cost[0]){pick=best[1];++m->exchanged;}
 }
 to[0][0]=p[pick&1U][0];to[1][0]=p[(pick&1U)^1U][0];
 to[0][1]=p[(pick&1U)^(pick>>1)][1];to[1][1]=p[((pick&1U)^(pick>>1))^1U][1];
 for(a=0;a<2;a++){
  if(!shared[a]){m->shared[a]=0;continue;}
  int32_t middle=(p[0][a]+p[1][a])/2,high=a?799:479;
  if(!m->shared[a]){
   int32_t half=0,drift=0;
   if(both){half=(m->slot[0].at[a]-m->slot[1].at[a])/2;drift=(m->slot[0].move[a]-m->slot[1].move[a])/2;}
   else if(m->slot[0].down)half=m->slot[0].at[a]+m->slot[0].move[a]/2-middle;
   else if(m->slot[1].down)half=middle-m->slot[1].at[a]-m->slot[1].move[a]/2;
   if(both)half=leo_multi_clamp(half,-LEO_MULTI_SHARE,LEO_MULTI_SHARE);
   else if(half>LEO_MULTI_SHARE || half<-LEO_MULTI_SHARE)half=0;
   m->half[a]=mode&LEO_MULTI_PLAIN?0:half;
   m->drift[a]=mode&LEO_MULTI_CROSS?drift:0;
  }else m->half[a]=leo_multi_clamp(m->half[a]+m->drift[a],-LEO_MULTI_SHARE,LEO_MULTI_SHARE);
  m->shared[a]=1;
  to[0][a]=leo_multi_clamp(middle+m->half[a],0,high);
  to[1][a]=leo_multi_clamp(middle-m->half[a],0,high);
 }
 if(shared[0] || shared[1])++m->sharedReports;
 ++m->pairs;
}
/* One valid report (0x5a, at most two contacts, checked by the transport). Returns 1
 * when iOS has to hear of it. Every returned frame must reach the queue, in order. */
static inline uint32_t leo_multi_update(LeoMultiTouch *m,const uint8_t raw[9],uint64_t nowNs,
 uint32_t tapLimit,uint32_t dropRepeats,uint32_t mode,LeoMultiFrame *f)
{
 uint32_t contacts=(raw[8]>>1)&3U,now[2]={0,0},n,news=0;
 int32_t p[2][2],to[2][2];
 LeoMultiFrame none=LeoMultiFrame();*f=none;
 for(n=0;n<2;n++)to[n][0]=to[n][1]=0;
 leo_multi_point(raw+1,p[0]);leo_multi_point(raw+4,p[1]);
 if(contacts==2U){
  leo_multi_match(m,p,mode,to);now[0]=now[1]=1;
 }else if(contacts==1U){
  uint32_t s=0;
  if(m->slot[1].down)s=!m->slot[0].down ||
   leo_multi_cost(&m->slot[1],p[0][0],p[0][1],0)<leo_multi_cost(&m->slot[0],p[0][0],p[0][1],0);
  to[s][0]=p[0][0];to[s][1]=p[0][1];now[s]=1;
 }
 if(contacts!=2U)m->shared[0]=m->shared[1]=0;
 for(n=0;n<2;n++){
  LeoMultiSlot *s=&m->slot[n];
  uint32_t was=s->down;
  if(!was && !now[n])continue;
  uint16_t x=now[n]?(uint16_t)to[n][0]:s->x,y=now[n]?(uint16_t)to[n][1]:s->y;
  if(now[n])leo_multi_place(s,to[n],!was);
  if(tapLimit)leo_tap_filter(&s->tap,contacts==2U && tapLimit>LEO_MULTI_TAP?LEO_MULTI_TAP:tapLimit,now[n],was,nowNs,&x,&y);
  if(was!=now[n] || x!=s->x || y!=s->y)news=1;
  s->x=x;s->y=y;s->down=now[n];
  f->finger[f->count].slot=n;f->finger[f->count].change=was==now[n]?0U:now[n]?1U:2U;
  f->finger[f->count].x=x;f->finger[f->count].y=y;++f->count;
 }
 if(!f->count)return 0;
 if(!news && dropRepeats && nowNs-m->sentNs<LEO_MULTI_REST_NS)return 0;
 m->sentNs=nowNs;return 1;
}
/* iOS 6 backboardd: one hand (type 11) with one child per finger; index = the finger,
 * change bits only in the finger that changed, the hand carries all bits together.
 * Returns the number of bytes for the queue: 224 or 328, 0 = refused. */
static inline uint32_t leo_multi_packet(const LeoMultiFrame *f,uint64_t timestamp,uint64_t sender,LeoHIDFrame *out)
{
 LeoHIDPacket one;uint32_t n,mask=0,touching=0,x=0,y=0;
 LeoHIDFrame zero=LeoHIDFrame();*out=zero;
 if(!f->count || f->count>2U)return 0;
 for(n=0;n<f->count;n++){
  uint32_t change=f->finger[n].change,down=change!=2U;
  if(!leo_touch_make_hid_packet(f->finger[n].x,f->finger[n].y,down,change!=1U,timestamp,sender,&one))return 0;
  one.finger.index=one.finger.identity=f->finger[n].slot+1U;
  if(!n){out->header=one.header;out->hand=one.hand;}
  out->finger[n]=one.finger;mask|=one.finger.eventMask;
  if(down){++touching;x+=f->finger[n].x;y+=f->finger[n].y;}
 }
 if(f->count==1U)return sizeof(LeoHIDPacket);
 if(touching)out->hand.options|=0x30000U;
 out->header.options=out->hand.options&~2U;out->header.eventCount=3;
 out->hand.eventMask=out->hand.childEventMask=mask;
 if(!touching){x=f->finger[0].x+f->finger[1].x;y=f->finger[0].y+f->finger[1].y;touching=2U;}
 out->hand.x=(int32_t)(x*65536U/(479U*touching));out->hand.y=(int32_t)(y*65536U/(799U*touching));
 return sizeof(LeoHIDFrame);
}
#endif
