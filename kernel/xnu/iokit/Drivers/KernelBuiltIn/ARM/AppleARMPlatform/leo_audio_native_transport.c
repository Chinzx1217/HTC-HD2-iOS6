#include "leo_audio_native_transport.h"
/* Source contract: HTCLEO Linux@52a4109e13f877d4bf97cbf03d3b640fa9cd98ce,
 * smd_private.h:22-61,170-180,197-285; smd.c:1005-1039,1042-1060,
 * 1163-1221. N_WAY SMSM item85 is32bytes. This observer makes none of the
 * source's initialization/reset/interrupt writes. It cannot detect reset ABA.
 */
#define SPAN 1048576U
#define MAGIC 0x4c414f31U
static void zero(void *v,size_t n){uint8_t *p=v;while(n--)*p++=0;}
static uint32_t le32(const uint8_t *p)
{return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int valid_region(const void *p,size_t n)
{return p&&n<=UINTPTR_MAX-(uintptr_t)p;}
static int alias(const void *a,size_t an,const void *b,size_t bn)
{return (uintptr_t)a<(uintptr_t)b+bn&&(uintptr_t)b<(uintptr_t)a+an;}
static int overlap(uint32_t a,uint32_t an,uint32_t b,uint32_t bn)
{return a<b+bn&&b<a+an;}
void leo_audio_native_transport_init(leo_audio_native_transport *t)
{if(t){zero(t,sizeof(*t));t->initialized=MAGIC;}}
void leo_audio_native_transport_invalidate(leo_audio_native_transport *t,uint32_t reason)
{if(t&&t->initialized==MAGIC&&reason&&!t->invalid_reason)t->invalid_reason=reason;}
static int failure(leo_audio_native_transport *t,int code)
{if(!t->invalid_reason)t->invalid_reason=LEO_NATIVE_OWNER_UNCERTAIN;return code;}
static int snapshot(const uint8_t *d,leo_audio_native_observation *o)
{
 uint32_t off,size,free_offset,i;const uint8_t *toc=d+0xd0U+85U*16U;
 zero(o,sizeof(*o));
 if(leo_audio_smem_discover(d,SPAN,&o->discovery))return LEO_NATIVE_LAYOUT;
 off=le32(toc+4);size=le32(toc+8);free_offset=o->discovery.heap_free_offset;
 if(!le32(toc)||size!=32U||(off&7U)||off<0x20d0U||off>free_offset||size>free_offset-off)
  return LEO_NATIVE_LAYOUT;
 o->allocation_table_offset=le32(d+0xd0U+13U*16U+4U);
 if(overlap(off,size,o->allocation_table_offset,2048U))return LEO_NATIVE_LAYOUT;
 for(i=0;i<3U;i++){
  const struct leo_audio_smem_channel *c=&o->discovery.channels[i];
  if(overlap(off,size,c->send_state_offset,20U)||overlap(off,size,c->recv_state_offset,20U)||
     overlap(off,size,c->send_fifo_offset,c->fifo_size)||overlap(off,size,c->recv_fifo_offset,c->fifo_size))
   return LEO_NATIVE_LAYOUT;
 }
 o->smsm_offset=off;o->smsm_size=size;
 for(i=0;i<8U;i++)o->smsm[i]=le32(d+off+i*4U);
 /* RESET is defined by the shared SMSM bit vocabulary. Treat either peer's
  * observed marker as unsafe; no positive RUN/INIT readiness is inferred. */
 if((o->smsm[1]|o->smsm[2])&0x40U)return LEO_NATIVE_PEER_RESET;
 return LEO_NATIVE_OBSERVED;
}
static int same(const leo_audio_native_observation *a,const leo_audio_native_observation *b)
{
 uint32_t i;const struct leo_audio_smem_result *x=&a->discovery,*y=&b->discovery;
 if(x->heap_initialized!=y->heap_initialized||x->heap_free_offset!=y->heap_free_offset||
    x->heap_remaining!=y->heap_remaining||a->allocation_table_offset!=b->allocation_table_offset||
    a->smsm_offset!=b->smsm_offset||a->smsm_size!=b->smsm_size)return 0;
 for(i=0;i<32U;i++)if(x->version[i]!=y->version[i])return 0;
 /* DEM sleep/master/time words can legitimately change: observe them, but
  * compare only APPS/MODEM/HEXAGON state words for this conservative watch. */
 for(i=0;i<3U;i++)if(a->smsm[i]!=b->smsm[i])return 0;
 for(i=0;i<3U;i++){
  const struct leo_audio_smem_channel *p=&x->channels[i],*q=&y->channels[i];
  if(p->cid!=q->cid||p->ctype!=q->ctype||p->layout!=q->layout||
     p->send_state_offset!=q->send_state_offset||p->recv_state_offset!=q->recv_state_offset||
     p->send_fifo_offset!=q->send_fifo_offset||p->recv_fifo_offset!=q->recv_fifo_offset||
     p->fifo_size!=q->fifo_size||p->send_state!=q->send_state||p->recv_state!=q->recv_state)return 0;
 }
 return 1;
}
int leo_audio_native_transport_observe(leo_audio_native_transport *t,
 const leo_audio_native_transport_io *io,uint8_t *a,uint8_t *b,size_t n,
 leo_audio_native_observation *out)
{
 leo_audio_native_observation first,second;int rc;
 const void *regions[5];size_t sizes[5];unsigned i,j;
 if(!t||!io||!a||!b||!out)return LEO_NATIVE_INVALID;
 regions[0]=t;sizes[0]=sizeof(*t);regions[1]=io;sizes[1]=sizeof(*io);
 regions[2]=a;sizes[2]=SPAN;regions[3]=b;sizes[3]=SPAN;regions[4]=out;sizes[4]=sizeof(*out);
 for(i=0;i<5U;i++){
  if(!valid_region(regions[i],sizes[i]))return LEO_NATIVE_INVALID;
  for(j=0;j<i;j++)if(alias(regions[i],sizes[i],regions[j],sizes[j]))return LEO_NATIVE_INVALID;
 }
 zero(out,sizeof(*out));
 if(t->initialized!=MAGIC)return LEO_NATIVE_INVALID;
 if(t->invalid_reason)return LEO_NATIVE_INVALIDATED;
 /* Validate memory geometry before touching output or reading I/O shape.
  * Once bound, a changed owner is a continuity failure even if its new span
  * or callbacks would also be invalid as a first-observation argument. */
 if(t->baseline_present&&(t->owner.context!=io->context||t->owner.span!=io->span||
    t->owner.copy!=io->copy||t->owner.fence!=io->fence))return failure(t,LEO_NATIVE_EPOCH_LOST);
 if(n!=SPAN||io->span!=SPAN||!io->copy||!io->fence)return LEO_NATIVE_INVALID;
 io->fence(io->context);
 if(t->invalid_reason)return LEO_NATIVE_INVALIDATED;
 if(io->copy(io->context,0,a,SPAN))return failure(t,LEO_NATIVE_IO_ERROR);
 io->fence(io->context);
 if(t->invalid_reason)return LEO_NATIVE_INVALIDATED;
 if(io->copy(io->context,0,b,SPAN))return failure(t,LEO_NATIVE_IO_ERROR);
 io->fence(io->context);
 if(t->invalid_reason)return LEO_NATIVE_INVALIDATED;
 rc=snapshot(a,&first);if(rc)return failure(t,rc);
 rc=snapshot(b,&second);if(rc)return failure(t,rc);
 if(!same(&first,&second))return failure(t,LEO_NATIVE_UNSTABLE);
 if(t->baseline_present&&!same(&t->baseline,&second))return failure(t,LEO_NATIVE_EPOCH_LOST);
 if(!t->baseline_present){t->owner=*io;t->baseline=second;t->baseline_present=1;}
 *out=second;return LEO_NATIVE_OBSERVED;
}
