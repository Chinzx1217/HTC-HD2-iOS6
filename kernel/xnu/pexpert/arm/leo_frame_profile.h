#ifndef LEO_FRAME_PROFILE_H
#define LEO_FRAME_PROFILE_H
#include <stdint.h>
/* Nanoseconds for complete successful presentations, not an FPS counter.
 * copy-in, clean, PPP, copy-out, prior DMA drain, new DMA wait, total. */
typedef struct {uint32_t version,known,samples,direct,copied,cpu,yields,last_path;uint64_t last_ns[7],sum_ns[7],max_ns[7];} LeoFrameProfile;
static inline uint64_t leo_profile_add(uint64_t a,uint64_t b){return UINT64_MAX-a<b?UINT64_MAX:a+b;}
static inline int leo_frame_profile_record(LeoFrameProfile *p,uint32_t path,const uint64_t *ns,uint32_t yields)
{
 if(!p||!ns||path<1||path>3)return 0;
 for(unsigned i=0;i<6;i++)if(ns[i]>ns[6])return 0;
 p->version=1;p->known=1;if(p->samples<UINT32_MAX)++p->samples;p->last_path=path;
 uint32_t *n=path==3?&p->direct:path==2?&p->copied:&p->cpu;if(*n<UINT32_MAX)++*n;
 p->yields=UINT32_MAX-p->yields<yields?UINT32_MAX:p->yields+yields;
 for(unsigned i=0;i<7;i++){p->last_ns[i]=ns[i];p->sum_ns[i]=leo_profile_add(p->sum_ns[i],ns[i]);if(ns[i]>p->max_ns[i])p->max_ns[i]=ns[i];}
 return 1;
}
#ifdef __cplusplus
extern "C" {
#endif
void ios6leo_frame_profile_observe(LeoFrameProfile *);
#ifdef __cplusplus
}
#endif
#endif
