#ifndef LEO_MDP_PPP_H
#define LEO_MDP_PPP_H
#include <stdint.h>
/* Fixed MDP31 RGB final-frame jobs. Reference: Linux htcleo52a4109,
 * mdp_ppp.c/mdp_hw.h/mdp_ppp31.c. No blend/rotation/CSC or global reset. */
typedef struct {void *context;uint32_t (*read)(void*,uint32_t);void (*write)(void*,uint32_t,uint32_t);void (*fence)(void*);uint64_t (*now_ns)(void*);int (*alive)(void*);void (*pause)(void*);
 /* burst: status polls between pause() calls (0 = 256, the original).
  * fir_valid: when set, the FIR table is written once and afterwards only
  * re-written if its first/last word no longer read back (0 = every frame). */
 uint32_t burst;uint32_t *fir_valid;} LeoPPPIO;
typedef struct {
 uint32_t quarantined,pending,completed;
 uint32_t timeout_pending,timeouts,late_retired,last_failure;
} LeoPPPState;
typedef struct {uint32_t src,dst,src_roi,dst_roi,src_stride,dst_stride,src_cfg,src_pack,dst_cfg,dst_pack,op,scale_cfg,phase_x,phase_y;} LeoPPPJob;
static int leo_ppp_job(LeoPPPJob *out,uint32_t src,uint32_t src_bytes,uint32_t dst,uint32_t dst_bytes,uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh,uint32_t format)
{
 if(!out || !((sw==320&&sh==480&&dw==480&&dh==800)||(sw==16&&sh==16&&dw==16&&dh==16)) || !(format==0x42475241U||format==0x52474241U))return 0;
 uint64_t sn=(uint64_t)sw*sh*4U,dn=(uint64_t)dw*dh*4U;
 if((src|dst)&4095U || src<0x20000000U||dst<0x20000000U || (uint64_t)src+src_bytes>0x2e700000ULL || (uint64_t)dst+dst_bytes>0x2e700000ULL || sn>src_bytes||dn>dst_bytes || ((uint64_t)src<(uint64_t)dst+dst_bytes&&(uint64_t)dst<(uint64_t)src+src_bytes))return 0;
 LeoPPPJob j={0};j.src=src;j.dst=dst;j.src_roi=sh<<16|sw;j.dst_roi=dh<<16|dw;j.src_stride=(sw*4U)*0x10001U;j.dst_stride=(dw*4U)*0x10001U;
 j.src_cfg=0x267ff;j.src_pack=format==0x42475241U?0x03020001U:0x03010002U;j.dst_cfg=0x327ff;j.dst_pack=0x03020001;
 if(sw!=dw||sh!=dh){j.op=3;j.scale_cfg=0x3c;j.phase_x=0x154fa1f0;j.phase_y=0x132f1950;}
 *out=j;return 1;
}
/* FIR upsampling table U1, signed10-bit taps from pinned Linux. */
static const int16_t leo_ppp_u1[4][32]={
 {0,-7,-13,-19,-24,-28,-32,-34,-37,-39,-40,-41,-41,-41,-40,-40,-38,-37,-35,-33,-31,-29,-26,-24,-21,-18,-15,-13,-10,-7,-5,-2},
 {511,507,501,494,485,475,463,450,436,422,405,388,370,352,333,314,293,274,253,233,213,193,172,152,133,113,95,77,60,43,28,13},
 {0,13,28,43,60,77,95,113,133,152,172,193,213,233,253,274,294,314,333,352,370,388,405,422,436,450,463,475,485,494,501,507},
 {0,-2,-5,-7,-10,-13,-15,-18,-21,-24,-26,-29,-31,-33,-35,-37,-38,-40,-40,-41,-41,-41,-40,-39,-37,-34,-32,-28,-24,-19,-13,-7}};
static int leo_ppp_ack(const LeoPPPIO *io)
{
 for(unsigned i=0;i<8;i++){io->write(io->context,0x28,1);io->fence(io->context);if(!(io->read(io->context,0x24)&1U))return 1;}return 0;
}
/* Retire only a timed-out job whose real DONE is now visible. This does
 * not complete its failed caller request. Pending DMA storage stays immutable
 * until this fence/ack succeeds; other quarantines can never use this path. */
static int leo_ppp_retire_late(LeoPPPState *s,const LeoPPPIO *io)
{
 if(!s||!io||!s->quarantined||!s->pending||!s->timeout_pending||!io->alive(io->context))return 0;
 if(!(io->read(io->context,0x24)&1U))return 0;
 io->fence(io->context);
 if(!leo_ppp_ack(io)){s->timeout_pending=0;s->last_failure=5;return 0;}
 s->pending=0;s->quarantined=0;s->timeout_pending=0;++s->late_retired;
 return 1;
}
static int leo_ppp_finish(LeoPPPState *s,const LeoPPPIO *io)
{
 if(!io->alive(io->context)||!(io->read(io->context,0x24)&1U))return 0;
 io->fence(io->context);s->pending=0;
 if(!leo_ppp_ack(io)){s->quarantined=1;s->timeout_pending=0;s->last_failure=5;return -1;}
 ++s->completed;return 1;
}
static int leo_ppp_run(LeoPPPState *s,const LeoPPPIO *io,const LeoPPPJob *j)
{
 if(!s||!io||!j||s->quarantined||s->pending||!io->alive(io->context))return 0;
 if(!leo_ppp_ack(io)){s->quarantined=1;s->last_failure=1;return 0;}
 #define W(a,v) io->write(io->context,(a),(v))
 W(0x10060,1);W(0x10108,j->src_roi);W(0x1010c,j->src);W(0x10110,0);W(0x1011c,j->src_stride);W(0x10120,0);W(0x10124,j->src_cfg);W(0x10128,j->src_pack);
 W(0x1012c,0);W(0x10130,0);W(0x10134,0);W(0x10138,j->op);W(0x1013c,0);W(0x10140,0);W(0x10144,j->phase_x);W(0x10148,j->phase_y);W(0x1014c,0xff000000);
 W(0x10150,j->dst_cfg);W(0x10154,j->dst_pack);W(0x10158,0);W(0x1015c,0);W(0x10160,0);W(0x10164,j->dst_roi);W(0x10168,j->dst);W(0x1016c,0);W(0x10170,0);W(0x10174,0);W(0x10178,j->dst_stride);W(0x1017c,0);W(0x1019c,0);W(0x101b8,0);W(0x10200,0);W(0x10208,j->src_roi);W(0x10230,j->scale_cfg);W(0x10240,0);
 if(j->op){
  const uint32_t first=((uint32_t)leo_ppp_u1[1][0]&1023U)<<16|((uint32_t)leo_ppp_u1[0][0]&1023U);
  const uint32_t last=((uint32_t)leo_ppp_u1[3][31]&1023U)<<16|((uint32_t)leo_ppp_u1[2][31]&1023U);
  int keep=io->fir_valid&&*io->fir_valid&&io->read(io->context,0x50700)==first&&io->read(io->context,0x507fc)==last;
  if(!keep){
   for(unsigned i=0;i<32;i++){W(0x50700+i*8U,((uint32_t)leo_ppp_u1[1][i]&1023U)<<16|((uint32_t)leo_ppp_u1[0][i]&1023U));W(0x50704+i*8U,((uint32_t)leo_ppp_u1[3][i]&1023U)<<16|((uint32_t)leo_ppp_u1[2][i]&1023U));}
   if(io->fir_valid)*io->fir_valid=1;
  }
 }
 io->fence(io->context);
 if(!io->alive(io->context))return 0;
 if(io->read(io->context,0x10124)!=j->src_cfg||io->read(io->context,0x10150)!=j->dst_cfg||io->read(io->context,0x10168)!=j->dst){s->quarantined=1;s->last_failure=2;return 0;}
 uint64_t start=io->now_ns(io->context);s->pending=1;W(0x30,0x1000);io->fence(io->context);
 uint32_t reason=6;const uint32_t burst=io->burst?io->burst:256U;uint32_t since=0;
 for(unsigned n=0;n<1000000U;n++){
  int finished=leo_ppp_finish(s,io);if(finished)return finished>0;
  if(!io->alive(io->context)){reason=3;break;}
  if(io->now_ns(io->context)-start>=100000000ULL){reason=4;break;}
  if(io->pause && ++since>=burst){since=0;io->pause(io->context);}
 }
 /* The worker may have been descheduled after its no-DONE read. Recheck
  * actual completion at both bounds before declaring a hardware timeout. */
 int finished=leo_ppp_finish(s,io);if(finished)return finished>0;
 s->quarantined=1;s->last_failure=io->alive(io->context)?reason:3;
 s->timeout_pending=s->last_failure!=3;
 if(s->timeout_pending)++s->timeouts;
 /* No reset or storage reuse. A later call must observe and ack real DONE. */
 return 0;
 #undef W
}
#ifdef __cplusplus
extern "C" {
#endif
int ios6leo_ppp_prepare(void);
void ios6leo_ppp_snapshot(LeoPPPState *);
void ios6leo_display_pause(void);
void ios6leo_ppp_last_timing(uint64_t *);
uint32_t ios6leo_ppp_scanout_address(const uint8_t *);
int ios6leo_ppp_blit(const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const LeoPPPIO *,const uint8_t **);
/* Asynchronous present: copy a 320x480 frame into the PPP staging buffer and
 * return that buffer, or 0 when the caller must present synchronously (PPP
 * not yet validated, quarantined or pending, unsupported geometry). */
const uint8_t *ios6leo_ppp_stage_copy(const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
