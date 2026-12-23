/* Read-only HTCLEO N_WAY SMEM discovery.
 * Layout evidence: Linux tytung/android_kernel_htcleo-2.6.32 commit
 * 52a4109e13f877d4bf97cbf03d3b640fa9cd98ce, mach-msm/smd_private.h
 * (SMEM prefix/item enums) and smd.c (channel entry, halfchannels, v1/v2).
 * This is an offline parser, not a SMD transport or hardware audio driver.
 */
#include "leo_audio_smem.h"
#define SMEM_BYTES 1048576U
#define TOC_OFFSET 0xd0U
#define PREFIX_END 0x20d0U
#define CHANNEL_TABLE 13U
#define CHANNEL_BASE 14U
#define FIFO_BASE 338U
struct range { uint32_t offset,size; };
static uint32_t u32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void clear_result(struct leo_audio_smem_result *out)
{size_t n;uint8_t *p=(uint8_t *)out;for(n=0;n<sizeof(*out);n++)p[n]=0;}
/* Strictly dynamic items: none may point back into the fixed prefix. */
static int item(const uint8_t *d,uint32_t id,struct range *r)
{
 const uint8_t *p;uint32_t off,size;
 if(id>=512U)return LEO_AUDIO_SMEM_LAYOUT;
 p=d+TOC_OFFSET+id*16U;
 if(!u32(p))return LEO_AUDIO_SMEM_MISSING;
 off=u32(p+4);size=u32(p+8);
 if(off<PREFIX_END||(off&7U)||!size||(size&7U)||off>SMEM_BYTES||size>SMEM_BYTES-off||off>u32(d+0xc4)||size>u32(d+0xc4)-off)
  return LEO_AUDIO_SMEM_LAYOUT;
 r->offset=off;r->size=size;return 0;
}
static int exact_name(const uint8_t *wire,const char *name)
{
 unsigned i;for(i=0;i<20U;i++){
  if(wire[i]!=(uint8_t)name[i])return 0;
  if(!name[i])return 1;
 }return 0;
}
static int overlap(struct range a,struct range b)
{return a.offset<b.offset+b.size&&b.offset<a.offset+a.size;}
static int halves(const uint8_t *d,struct leo_audio_smem_channel *c)
{
 const uint8_t *s=d+c->send_state_offset,*r=d+c->recv_state_offset;
 c->send_state=u32(s);c->recv_state=u32(r);
 c->send_tail=u32(s+12);c->send_head=u32(s+16);
 c->recv_tail=u32(r+12);c->recv_head=u32(r+16);
 if(c->send_state>6U||c->recv_state>6U||c->send_head>=c->fifo_size||
    c->send_tail>=c->fifo_size||c->recv_head>=c->fifo_size||c->recv_tail>=c->fifo_size)
  return LEO_AUDIO_SMEM_LAYOUT;
 return 0;
}
int leo_audio_smem_discover(const uint8_t *d,size_t size,struct leo_audio_smem_result *out)
{
 static const char *const names[3]={"DAL_AQ_AUD","DAL00","RPCCALL"};
 static const uint32_t edges[3]={1U,0U,0U};
 struct leo_audio_smem_result result;
 struct range table,states,fifo,ranges[7];
 uint32_t found[3]={0,0,0},nr=1,n,i,j;int rc;
 if(!out)return LEO_AUDIO_SMEM_INVALID;
 clear_result(out);
 if(!d)return LEO_AUDIO_SMEM_INVALID;
 if(size!=SMEM_BYTES)return LEO_AUDIO_SMEM_TRUNCATED;
 clear_result(&result);
 result.heap_initialized=u32(d+0xc0);result.heap_free_offset=u32(d+0xc4);
 result.heap_remaining=u32(d+0xc8);
 if(result.heap_initialized!=1U||result.heap_free_offset<PREFIX_END||
    result.heap_free_offset>SMEM_BYTES||result.heap_remaining>SMEM_BYTES-result.heap_free_offset)
  return LEO_AUDIO_SMEM_LAYOUT;
 rc=item(d,CHANNEL_TABLE,&table);if(rc)return rc;
 if(table.size!=2048U)return LEO_AUDIO_SMEM_LAYOUT;
 ranges[0]=table;
 for(n=0;n<64U;n++){
  const uint8_t *e=d+table.offset+n*32U;uint32_t edge=u32(e+24)&255U;
  if(!u32(e+28))continue;
  for(i=0;i<3U;i++)if(edge==edges[i]&&exact_name(e,names[i])){
   if(found[i])return LEO_AUDIO_SMEM_AMBIGUOUS;
   found[i]=1;result.channels[i].cid=u32(e+20);result.channels[i].ctype=u32(e+24);
   if(result.channels[i].cid>=64U)return LEO_AUDIO_SMEM_LAYOUT;
  }
 }
 for(i=0;i<3U;i++)if(!found[i])return LEO_AUDIO_SMEM_MISSING;
 for(i=0;i<3U;i++)for(j=0;j<i;j++)
  if(result.channels[i].cid==result.channels[j].cid)return LEO_AUDIO_SMEM_AMBIGUOUS;
 for(i=0;i<3U;i++){
  struct leo_audio_smem_channel *c=&result.channels[i];
  rc=item(d,CHANNEL_BASE+c->cid,&states);if(rc)return rc;
  rc=item(d,FIFO_BASE+c->cid,&fifo);
  if(states.size==40U){
   if(rc||fifo.size<8U||(fifo.size&(fifo.size-1U)))return LEO_AUDIO_SMEM_LAYOUT;
   c->layout=2;c->send_state_offset=states.offset;c->recv_state_offset=states.offset+20U;
   c->fifo_size=fifo.size/2U;c->send_fifo_offset=fifo.offset;c->recv_fifo_offset=fifo.offset+c->fifo_size;
   ranges[nr++]=states;ranges[nr++]=fifo;
  }else if(states.size==16424U){
   /* Both formats existing for one CID are ambiguous; do not guess. */
   if(rc!=LEO_AUDIO_SMEM_MISSING)return LEO_AUDIO_SMEM_LAYOUT;
   c->layout=1;c->send_state_offset=states.offset;c->recv_state_offset=states.offset+8212U;
   c->fifo_size=8192U;c->send_fifo_offset=states.offset+20U;c->recv_fifo_offset=states.offset+8232U;
   ranges[nr++]=states;
  }else return LEO_AUDIO_SMEM_LAYOUT;
  rc=halves(d,c);if(rc)return rc;
 }
 for(i=0;i<nr;i++)for(j=0;j<i;j++)if(overlap(ranges[i],ranges[j]))return LEO_AUDIO_SMEM_LAYOUT;
 for(i=0;i<32U;i++)result.version[i]=u32(d+0x40U+4U*i);
 *out=result;return LEO_AUDIO_SMEM_OK;
}
