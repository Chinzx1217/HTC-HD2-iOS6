#include "leo_audio_dal.h"

/* Independently implemented from the documented QDSP6_1550 wire layout.
 * No Linux runtime, packed C bitfields, allocation or untrusted pointers. */
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
        (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
    p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void zero(uint8_t *p, uint32_t n) { while(n--) *p++=0; }
static void copy(uint8_t *d, const uint8_t *s, uint32_t n) { while(n--) *d++=*s++; }
static int fail(leo_audio_dal_client *c, int error)
{
    c->remote=0; c->phase=LEO_DAL_FAILED; c->deadline=0;
    c->reply_length=0; zero(c->reply,LEO_DAL_BODY_MAX);
    return error;
}
int leo_audio_dal_init(leo_audio_dal_client *c, uint32_t token)
{
    if(!c || !token) return LEO_DAL_INVALID;
    zero((uint8_t *)c,(uint32_t)sizeof(*c)); c->local=token;
    return LEO_DAL_OK;
}
int leo_audio_dal_decode(const uint8_t *p,uint32_t n,
                        leo_audio_dal_frame *f,uint32_t *used)
{
    uint32_t h,w,len;
    if(used) *used=0;
    if(!f || !used || (!p && n)) return LEO_DAL_INVALID;
    if(n<LEO_DAL_HEADER) return LEO_DAL_PENDING;
    h=get32(p); len=h&0xffffU;
    if((h>>16)!=0x11U || len<LEO_DAL_HEADER || len>LEO_DAL_FRAME_MAX)
        return LEO_DAL_INVALID;
    if(n<len) return LEO_DAL_PENDING;
    w=get32(p+4);
    f->length=len; f->ddi=w&0xffffU; f->prototype=(w>>16)&0xffU;
    f->msgid=w>>24; f->source=get32(p+8); f->destination=get32(p+12);
    zero(f->body,LEO_DAL_BODY_MAX);
    copy(f->body,p+LEO_DAL_HEADER,len-LEO_DAL_HEADER);
    *used=len; return LEO_DAL_FRAME;
}
static int output_valid(leo_audio_dal_client *c, uint64_t now, uint64_t timeout,
                        uint8_t *out,uint32_t cap,uint32_t len,uint32_t *written)
{
    if(written) *written=0;
    return c && c->local && written && out && cap>=len && timeout &&
        now<=UINT64_MAX-timeout;
}
static void header(uint8_t *out,uint32_t len,uint32_t ddi,uint32_t proto,
                   uint32_t msgid,uint32_t from,uint32_t to)
{
    put32(out,len|0x110000U); put32(out+4,ddi|(proto<<16)|(msgid<<24));
    put32(out+8,from); put32(out+12,to);
}
int leo_audio_dal_attach(leo_audio_dal_client *c,uint32_t device,
    uint64_t now,uint64_t timeout,uint8_t *out,uint32_t cap,uint32_t *written)
{
    return leo_audio_dal_attach_ex(c,device,0,0,now,timeout,out,cap,written);
}
int leo_audio_dal_attach_ex(leo_audio_dal_client *c,uint32_t device,
    const uint8_t *name,uint32_t length,uint64_t now,uint64_t timeout,
    uint8_t *out,uint32_t cap,uint32_t *written)
{
    uint32_t i;
    if(written) *written=0;
    if(length>63 || (!name && length) ||
       !output_valid(c,now,timeout,out,cap,116,written) || !device)
        return LEO_DAL_INVALID;
    for(i=0;i<length;i++) if(!name[i]) return LEO_DAL_INVALID;
    if(c->phase!=LEO_DAL_DETACHED) return LEO_DAL_STATE;
    header(out,116,0,0,1,c->local,0); zero(out+16,100); put32(out+16,device);
    if(length) copy(out+20,name,length);
    c->phase=LEO_DAL_ATTACHING; c->ddi=0; c->prototype=0;
    c->deadline=now+timeout; c->reply_length=0;
    *written=116; return LEO_DAL_OK;
}
int leo_audio_dal_call(leo_audio_dal_client *c,uint32_t ddi,uint32_t proto,
    const uint8_t *body,uint32_t size,uint64_t now,uint64_t timeout,
    uint8_t *out,uint32_t cap,uint32_t *written)
{
    if(written) *written=0;
    if(size>LEO_DAL_BODY_MAX || (!body && size) || ddi>0xffffU || proto>0xffU ||
       !output_valid(c,now,timeout,out,cap,16+size,written)) return LEO_DAL_INVALID;
    if(c->phase!=LEO_DAL_READY || !c->remote) return LEO_DAL_STATE;
    header(out,16+size,ddi,proto,0,c->local,c->remote);
    if(size) copy(out+16,body,size);
    c->phase=LEO_DAL_CALLING; c->ddi=ddi; c->prototype=proto;
    c->deadline=now+timeout; c->reply_length=0; zero(c->reply,LEO_DAL_BODY_MAX);
    *written=16+size; return LEO_DAL_OK;
}
int leo_audio_dal_tick(leo_audio_dal_client *c,uint64_t now)
{
    if(!c || !c->local) return LEO_DAL_INVALID;
    if(c->phase==LEO_DAL_FAILED) return LEO_DAL_STATE;
    if(c->phase!=LEO_DAL_ATTACHING && c->phase!=LEO_DAL_CALLING)
        return LEO_DAL_OK;
    if(now>=c->deadline) return fail(c,LEO_DAL_TIMEOUT);
    return LEO_DAL_PENDING;
}
int leo_audio_dal_receive(leo_audio_dal_client *c,const uint8_t *p,uint32_t n,
                         uint64_t now,uint32_t *used)
{
    leo_audio_dal_frame f;
    int rc;
    if(used) *used=0;
    if(!used) return LEO_DAL_INVALID;
    rc=leo_audio_dal_tick(c,now);
    if(rc<0) return rc;
    rc=leo_audio_dal_decode(p,n,&f,used);
    if(rc==LEO_DAL_INVALID) {
        if(c->phase==LEO_DAL_ATTACHING || c->phase==LEO_DAL_CALLING)
            return fail(c,rc);
        return rc;
    }
    if(rc!=LEO_DAL_FRAME) return rc;
    if((c->phase!=LEO_DAL_ATTACHING && c->phase!=LEO_DAL_CALLING) ||
       f.destination!=c->local || f.ddi!=c->ddi || f.prototype!=c->prototype ||
       f.msgid!=(c->phase==LEO_DAL_ATTACHING?0x81U:0x80U))
        return LEO_DAL_IGNORED;
    if(c->phase==LEO_DAL_ATTACHING) {
        if(f.length!=84 || !f.source || get32(f.body)!=0)
            return fail(c,LEO_DAL_REJECTED);
        c->remote=f.source;
    } else if(f.source!=c->remote) return LEO_DAL_IGNORED;
    c->reply_length=f.length-16; copy(c->reply,f.body,c->reply_length);
    c->deadline=0; c->phase=LEO_DAL_READY;
    return LEO_DAL_OK;
}
