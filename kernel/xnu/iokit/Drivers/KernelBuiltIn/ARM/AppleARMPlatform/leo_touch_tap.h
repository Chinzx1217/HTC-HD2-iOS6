#ifndef LEO_TOUCH_TAP_H
#define LEO_TOUCH_TAP_H
#include <stdint.h>
/* Tap steadiness, boot-arg leo_touch_tap (0 = off, every point goes to iOS).
 *
 * UIKit turns a touch into a drag after about 10 points of movement, and a
 * finger that lands, rolls and lifts can move that far. While a touch may still
 * be a tap its reported position stays where it landed:
 *  - early in the touch the finger must leave a circle of `limit` points;
 *  - later (a deliberate slow drag) 4 points are enough;
 *  - one lone sample just outside the circle after a resting finger waits for the
 *    next sample, because a lifting finger can end with one stray point.
 * When the drag starts, the part of the movement that would show as a jump is
 * kept as an offset and given back over the following movement (a quarter of
 * the distance travelled). An up event never brings a new position.
 *
 * Pure arithmetic, no I/O; the caller serializes. Distances are in 1/30 point:
 * the 480x800 panel shows 320x480 points, so 1 px = 20 in x and 18 in y. */
#define LEO_TAP_UNIT 30U
#define LEO_TAP_SLOW_NS 350000000ULL
#define LEO_TAP_SLOW_POINTS 4U
#define LEO_TAP_REST_POINTS 3U
#define LEO_TAP_STRAY_POINTS 10U
#define LEO_TAP_START_POINTS 11U /* just past UIKit's own limit */
typedef struct LeoTouchTap {
 uint32_t active,held,stray,rested;
 uint32_t moved,saved; /* farthest real distance while held; taps kept still past 10 points */
 int32_t landX,landY,rawX,rawY,outX,outY;
 int32_t offX,offY; /* 1/256 px, never more than 24 points long */
 uint64_t landNs;
} LeoTouchTap;

static inline uint32_t leo_tap_sqrt(uint32_t v)
{
 uint32_t r=0,b=1U<<30;
 while(b>v)b>>=2;
 while(b){
  if(v>=r+b){v-=r+b;r=(r>>1)+b;}else r>>=1;
  b>>=2;
 }
 return r;
}
static inline uint32_t leo_tap_distance(int32_t dx,int32_t dy)
{
 dx*=20;dy*=18;return leo_tap_sqrt((uint32_t)(dx*dx)+(uint32_t)(dy*dy));
}
/* Boot argument value to a limit in points: 1 = the default, else 8..24. */
static inline uint32_t leo_tap_limit(uint32_t argument)
{
 if(!argument)return 0;
 if(argument==1U)return 14U;
 return argument<8U?8U:argument>24U?24U:argument;
}
static inline void leo_tap_filter(LeoTouchTap *t,uint32_t limitPoints,uint32_t down,
 uint32_t wasDown,uint64_t nowNs,uint16_t *x,uint16_t *y)
{
 int32_t px=*x,py=*y;
 if(!down){
  if(t->active && wasDown){*x=(uint16_t)t->outX;*y=(uint16_t)t->outY;}
  if(t->active && t->held && t->moved>10U*LEO_TAP_UNIT && t->saved!=UINT32_MAX)++t->saved;
  t->active=0;return;
 }
 if(!wasDown || !t->active){
  t->active=t->held=1;t->stray=t->rested=t->moved=0;
  t->landX=t->rawX=t->outX=px;t->landY=t->rawY=t->outY=py;
  t->offX=t->offY=0;t->landNs=nowNs;return;
 }
 if(t->held){
  int32_t dx=px-t->landX,dy=py-t->landY;
  uint32_t d=leo_tap_distance(dx,dy),limit=limitPoints*LEO_TAP_UNIT,keep;
  uint32_t slow=nowNs-t->landNs>=LEO_TAP_SLOW_NS;
  uint32_t stay=d<=(slow?LEO_TAP_SLOW_POINTS*LEO_TAP_UNIT:limit);
  if(stay){t->stray=0;t->rested=d<=LEO_TAP_REST_POINTS*LEO_TAP_UNIT;}
  else if(d>limit && t->rested && !t->stray && d<limit+LEO_TAP_STRAY_POINTS*LEO_TAP_UNIT)t->stray=stay=1;
  if(d>t->moved)t->moved=d;
  if(stay){*x=(uint16_t)t->outX;*y=(uint16_t)t->outY;return;}
  t->held=0;
  if(d<=limit)keep=d; /* slow drag: starts exactly where the touch landed */
  else keep=limit>LEO_TAP_START_POINTS*LEO_TAP_UNIT?limit-LEO_TAP_START_POINTS*LEO_TAP_UNIT:0;
  t->offX=dx*256*(int32_t)keep/(int32_t)d;t->offY=dy*256*(int32_t)keep/(int32_t)d;
 }else if(t->offX || t->offY){
  uint32_t back=leo_tap_distance(px-t->rawX,py-t->rawY)/4U;
  uint32_t left=leo_tap_distance(t->offX/16,t->offY/16)/16U;
  if(back>=left)t->offX=t->offY=0;
  else{t->offX-=t->offX*(int32_t)back/(int32_t)left;t->offY-=t->offY*(int32_t)back/(int32_t)left;}
 }
 t->rawX=px;t->rawY=py;
 px-=t->offX/256;py-=t->offY/256;
 t->outX=px<0?0:px>479?479:px;t->outY=py<0?0:py>799?799:py;
 *x=(uint16_t)t->outX;*y=(uint16_t)t->outY;
}
#endif
