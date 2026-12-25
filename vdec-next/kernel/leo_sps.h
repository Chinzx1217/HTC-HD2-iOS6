/* The size and kind of an H.264 film from its sequence header (ITU-T H.264, 7.3.2.1.1). Own code; plain C, for the kernel, the app and the PC.
 * Every read is checked: a damaged header gives 0, never a read behind the end. */
#ifndef LEO_SPS_H
#define LEO_SPS_H
#include <stdint.h>

typedef struct {
 uint32_t profile,level,refs;
 uint32_t width,height;              /* as stored, multiples of 16 */
 uint32_t left,top,shown_w,shown_h;  /* the part to show */
 uint32_t matrix;                    /* of the colours: 1 = BT.709, 5 6 = BT.601, 2 = not said */
} leo_sps;
typedef struct {const uint8_t *p;uint32_t n,at;int bad;} leo_bits;

static uint32_t sps_u(leo_bits *b,uint32_t n)
{
 uint32_t v=0;
 while(n--){
  if(b->at>=b->n*8U){b->bad=1;return 0;}
  v=v<<1|(uint32_t)(b->p[b->at>>3]>>(7U-(b->at&7U))&1U);b->at++;
 }
 return v;
}
static uint32_t sps_ue(leo_bits *b)
{
 uint32_t z=0;
 while(!sps_u(b,1)){if(b->bad||++z>20U){b->bad=1;return 0;}}
 return (1U<<z)-1U+sps_u(b,z);
}
static int32_t sps_se(leo_bits *b){uint32_t v=sps_ue(b);return v&1U?(int32_t)((v+1U)/2U):-(int32_t)(v/2U);}

/* NAL = the unit without start code, first byte x7. Gives 1 only for what the DSP is asked to do: 4:2:0, 8 bit, whole pictures (no fields). */
static int leo_sps_read(const uint8_t *nal,uint32_t n,leo_sps *s)
{
 uint8_t raw[128];uint32_t len=0,i,zeros=0,kind,mw,mh,l=0,r=0,t=0,d=0;leo_bits b;
 if(n<5U||(nal[0]&0x1fU)!=7U)return 0;
 for(i=1;i<n&&len<sizeof(raw);i++){
  if(zeros>=2U&&nal[i]==3U){zeros=0;continue;}
  zeros=nal[i]?0U:zeros+1U;raw[len++]=nal[i];
 }
 b.p=raw;b.n=len;b.at=0;b.bad=0;
 s->profile=sps_u(&b,8);(void)sps_u(&b,8);s->level=sps_u(&b,8);(void)sps_ue(&b);
 if(s->profile!=66U&&s->profile!=77U&&s->profile!=100U)return 0;
 if(s->profile==100U){
  if(sps_ue(&b)!=1U||sps_ue(&b)||sps_ue(&b)||sps_u(&b,1))return 0;
  if(sps_u(&b,1))for(i=0;i<8U;i++)if(sps_u(&b,1)){
   int32_t last=8,next=8;uint32_t j;
   for(j=0;j<(i<6U?16U:64U)&&!b.bad;j++){if(next)next=(last+sps_se(&b)+256)&255;last=next?next:last;}
  }
 }
 (void)sps_ue(&b);kind=sps_ue(&b);
 if(kind==0U)(void)sps_ue(&b);
 else if(kind==1U){
  uint32_t k;(void)sps_u(&b,1);(void)sps_se(&b);(void)sps_se(&b);k=sps_ue(&b);
  if(k>255U)return 0;
  while(k--&&!b.bad)(void)sps_se(&b);
 }else if(kind!=2U)return 0;
 s->refs=sps_ue(&b);(void)sps_u(&b,1);mw=sps_ue(&b)+1U;mh=sps_ue(&b)+1U;
 if(!sps_u(&b,1))return 0;                                         /* fields */
 (void)sps_u(&b,1);
 if(sps_u(&b,1)){l=sps_ue(&b);r=sps_ue(&b);t=sps_ue(&b);d=sps_ue(&b);}
 if(b.bad||mw>256U||mh>256U||s->refs>16U)return 0;
 s->width=mw*16U;s->height=mh*16U;
 if(l>=1024U||r>=1024U||t>=1024U||d>=1024U||2U*(l+r)>=s->width||2U*(t+d)>=s->height)return 0;
 s->left=2U*l;s->top=2U*t;s->shown_w=s->width-2U*(l+r);s->shown_h=s->height-2U*(t+d);
 s->matrix=2U;                                                     /* what follows is only advice: damaged or cut = not said */
 if(sps_u(&b,1)){
  if(sps_u(&b,1)&&sps_u(&b,8)==255U)(void)sps_u(&b,32);
  if(sps_u(&b,1))(void)sps_u(&b,1);
  if(sps_u(&b,1)){(void)sps_u(&b,4);if(sps_u(&b,1)){uint32_t m;(void)sps_u(&b,16);m=sps_u(&b,8);if(!b.bad)s->matrix=m;}}
 }
 return 1;
}
/* The first unit of KIND in a row of units with start codes; its length, 0 = none. */
static uint32_t leo_nal_find(const uint8_t *p,uint32_t n,uint32_t kind,const uint8_t **out)
{
 uint32_t i,from=0,have=0;
 for(i=0;i+3U<=n;i++)if(!p[i]&&!p[i+1]&&p[i+2]==1U){
  if(have){while(i>from&&!p[i-1U])i--;*out=p+from;return i-from;}
  if(i+3U<n&&(p[i+3]&0x1fU)==kind){have=1;from=i+3U;}
  i+=2U;
 }
 if(!have)return 0;
 *out=p+from;return n-from;
}
#endif
