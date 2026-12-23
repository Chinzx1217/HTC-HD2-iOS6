#include "leo_audio_smd.h"
#include "leo_audio_dal.h"
/* Fresh implementation of the documented SMD stream ring layout in Linux
 * HTC Leo@52a4109e13f877d4bf97cbf03d3b640fa9cd98ce: smd.c 176-207,
 * 293-306,340-353,401-429,724-768. Does not transplant its partial DAL writes.
 * All indices are reread through the platform adapter, never snapshot values.
 */
static int bounded(uint32_t off,uint32_t n,uint32_t span)
{ return off>=0x20d0U && off<=span && n<=span-off; }
static int overlap(uint32_t a,uint32_t an,uint32_t b,uint32_t bn)
{ return a<b+bn && b<a+an; }
int leo_audio_smd_bind(leo_audio_smd_channel *c,const struct leo_audio_smem_result *d,
                      uint32_t role,const leo_audio_smd_io *io)
{
    const struct leo_audio_smem_channel *p;
    uint32_t offsets[4],sizes[4],i,j;
    if(!c) return LEO_SMD_INVALID;
    c->failed=1;
    if(!d || role>1 || !io || !io->read32 || !io->write32 || !io->write8 ||
       !io->read_buffer || !io->write_buffer || !io->fence || !io->kick ||
       io->span>1048576U || io->span<0x20d0U) return LEO_SMD_INVALID;
    p=&d->channels[role];
    if(p->cid>=64 || (p->ctype&255U)!=(role==0?1U:0U) ||
       (p->layout!=1 && p->layout!=2) || p->fifo_size<4 ||
       (p->fifo_size&(p->fifo_size-1U))) return LEO_SMD_INVALID;
    offsets[0]=p->send_state_offset;offsets[1]=p->recv_state_offset;
    offsets[2]=p->send_fifo_offset;offsets[3]=p->recv_fifo_offset;
    sizes[0]=sizes[1]=20;sizes[2]=sizes[3]=p->fifo_size;
    for(i=0;i<4;i++)
        if((offsets[i]&3U) || !bounded(offsets[i],sizes[i],io->span)) return LEO_SMD_INVALID;
    for(i=0;i<4;i++)for(j=0;j<i;j++)
        if(overlap(offsets[i],sizes[i],offsets[j],sizes[j])) return LEO_SMD_INVALID;
    c->descriptor=*p;c->io=*io;c->failed=0;
    return LEO_SMD_OK;
}
static int poison(leo_audio_smd_channel *c,int error)
{ c->failed=1;return error; }
static uint32_t readreg(leo_audio_smd_channel *c,uint32_t off)
{ return c->io.read32(c->io.context,off); }
static int opened(leo_audio_smd_channel *c)
{
    return readreg(c,c->descriptor.send_state_offset)==2 &&
           readreg(c,c->descriptor.recv_state_offset)==2;
}
static int indices(leo_audio_smd_channel *c,uint32_t *sh,uint32_t *st,
                   uint32_t *rh,uint32_t *rt)
{
    uint32_t s=c->descriptor.send_state_offset,r=c->descriptor.recv_state_offset;
    c->io.fence(c->io.context);
    if(!opened(c)) return poison(c,LEO_SMD_CLOSED);
    *sh=readreg(c,s+16);*st=readreg(c,s+12);
    *rh=readreg(c,r+16);*rt=readreg(c,r+12);
    if(*sh>=c->descriptor.fifo_size || *st>=c->descriptor.fifo_size ||
       *rh>=c->descriptor.fifo_size || *rt>=c->descriptor.fifo_size)
        return poison(c,LEO_SMD_PROTOCOL);
    c->io.fence(c->io.context);return LEO_SMD_OK;
}
static void write_ring(leo_audio_smd_channel *c,uint32_t at,const uint8_t *p,uint32_t n)
{
    uint32_t first=c->descriptor.fifo_size-at;
    if(first>n)first=n;
    c->io.write_buffer(c->io.context,c->descriptor.send_fifo_offset+at,p,first);
    if(n>first)c->io.write_buffer(c->io.context,c->descriptor.send_fifo_offset,p+first,n-first);
}
static void read_ring(leo_audio_smd_channel *c,uint32_t at,uint8_t *p,uint32_t n)
{
    uint32_t first=c->descriptor.fifo_size-at;
    if(first>n)first=n;
    c->io.read_buffer(c->io.context,c->descriptor.recv_fifo_offset+at,p,first);
    if(n>first)c->io.read_buffer(c->io.context,c->descriptor.recv_fifo_offset,p+first,n-first);
}
static int publish(leo_audio_smd_channel *c,uint32_t reg,uint32_t index,uint32_t flag)
{
    c->io.fence(c->io.context);
    if(!opened(c))return poison(c,LEO_SMD_CLOSED);
    c->io.fence(c->io.context);
    c->io.write32(c->io.context,reg,index);
    c->io.fence(c->io.context);
    c->io.write8(c->io.context,flag,1);
    c->io.fence(c->io.context);
    c->io.kick(c->io.context,c->descriptor.ctype&255U);
    return LEO_SMD_OK;
}
int leo_audio_smd_send(leo_audio_smd_channel *c,const uint8_t *p,uint32_t n)
{
    uint32_t sh,st,rh,rt,used=0,mask;int rc;leo_audio_dal_frame f;
    if(!c || !p || n<16 || n>LEO_DAL_FRAME_MAX) return LEO_SMD_INVALID;
    if(c->failed)return LEO_SMD_CLOSED;
    if(leo_audio_dal_decode(p,n,&f,&used)!=LEO_DAL_FRAME || used!=n)
        return LEO_SMD_INVALID;
    rc=indices(c,&sh,&st,&rh,&rt);if(rc)return rc;
    mask=c->descriptor.fifo_size-1;
    if(n>mask-((sh-st)&mask))return LEO_SMD_AGAIN;
    write_ring(c,sh,p,n);
    return publish(c,c->descriptor.send_state_offset+16,(sh+n)&mask,
                   c->descriptor.send_state_offset+8);
}
int leo_audio_smd_receive(leo_audio_smd_channel *c,uint8_t *p,uint32_t cap,uint32_t *written)
{
    uint8_t header[16];uint32_t sh,st,rh,rt,mask,available,length,h;int rc;
    if(written)*written=0;
    if(!c || !p || !written)return LEO_SMD_INVALID;
    if(c->failed)return LEO_SMD_CLOSED;
    rc=indices(c,&sh,&st,&rh,&rt);if(rc)return rc;
    mask=c->descriptor.fifo_size-1;available=(rh-rt)&mask;
    if(available<16)return LEO_SMD_AGAIN;
    read_ring(c,rt,header,16);
    h=(uint32_t)header[0]|(uint32_t)header[1]<<8|
      (uint32_t)header[2]<<16|(uint32_t)header[3]<<24;
    length=h&0xffffU;
    if((h>>16)!=0x11U || length<16 || length>LEO_DAL_FRAME_MAX || length>mask)
        return poison(c,LEO_SMD_PROTOCOL);
    if(available<length)return LEO_SMD_AGAIN;
    if(cap<length)return LEO_SMD_CAPACITY;
    read_ring(c,rt,p,length);
    rc=publish(c,c->descriptor.recv_state_offset+12,(rt+length)&mask,
               c->descriptor.send_state_offset+9);
    if(!rc)*written=length;
    return rc;
}
