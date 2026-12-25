/* vdec: the H.264 decoder of the QDSP6. leo_vdec.h and leo_vdec_session.h say what is sent.
 * Included by IOS6LeoUSBSerial.cpp only (uses its usb_printf, word, uptime_ms).
 *
 *  vdec            what was found so far; sends nothing
 *  vdec probe      open the channel, attach, close, detach
 *  vdec init       the same, and in between ask what 640x360 needs; vdec init 480 = 854x480. Only after a good probe in this start.
 *  vdec clip       decode 12 pictures of our own (320x240, Baseline) and compare every one; vdec clip 2 = 24 pictures 640x360, Main with B pictures.
 *                  Needs leo_vdec=1 (the memory is taken at the start) and a good vdec init in this start.
 *
 * leo_vdec=1 (default 0) keeps leo_vdec_mb megabytes (default 12) for the DSP and offers the decoder to one player at a time (hd2vdec_abi.h).
 * leo_vdec=2 keeps only the memory, for vdec clip; no program can open it.
 * Nothing is sent at the start. The sound driver is neither changed nor called.
 * After a silent or damaged answer probe and init send nothing more until the phone was restarted; films: see leo_vdec_session.h. */
#include <IOKit/IOUserClient.h>
#include "leo_vdec_session.h"
#include "hd2vdec_abi.h"
#include "IOS6LeoVdecClip.inc"
extern "C" void flush_dcache(vm_offset_t,unsigned,boolean_t);
extern "C" void proc_selfname(char *,int);

static leo_vdec vdec;static leo_vdec_session vdecFilm;static volatile UInt32 vdecBusy;   /* busy: a command, or a player that has it open */
static volatile uint8_t *vdecSmem;static volatile uint32_t *vdecCsr;
static uint32_t vdecTokens,vdecLines,vdecClip;static bool vdecGood,vdecAsked;static int vdecLast=1000;
static IOBufferMemoryDescriptor *vdecPool;static uint8_t *vdecPoolVA;static uint32_t vdecPoolPA,vdecPoolBytes;   /* never given back */

static uint32_t vdec_rd32(void *,uint32_t at){return *(volatile uint32_t *)(vdecSmem+at);}
static void vdec_wr32(void *,uint32_t at,uint32_t v){*(volatile uint32_t *)(vdecSmem+at)=v;}
static uint8_t vdec_rd8(void *,uint32_t at){return vdecSmem[at];}
static void vdec_wr8(void *,uint32_t at,uint8_t v){vdecSmem[at]=v;}
static void vdec_fence(void *){__asm__ __volatile__("dsb sy":::"memory");}
static void vdec_kick(void *){vdecCsr[0x420/4]=1;__asm__ __volatile__("dsb sy":::"memory");}
static void vdec_sleep(void *,uint32_t ms){IOSleep(ms);}
static uint64_t vdec_now(void *){return uptime_ms();}
static const leo_vdec_io vdecIO={0,vdec_rd32,vdec_wr32,vdec_rd8,vdec_wr8,vdec_fence,vdec_kick,vdec_sleep,vdec_now};
/* Both ways the lines go out and are forgotten. Nobody writes to the pictures here, so their lines are clean and nothing of them goes out. */
static void vdec_lines(void *,uint32_t at,uint32_t bytes)
{
 uint32_t end=(at+bytes+63U)&~63U;at&=~63U;
 if(end>vdecPoolBytes)end=vdecPoolBytes;
 if(at<end)flush_dcache((vm_offset_t)(vdecPoolVA+at),end-at,FALSE);
 __asm__ __volatile__("dsb sy":::"memory");
}

static const char *vdec_word(int r)
{
 switch(r){
 case VDEC_OK:return "OK";
 case VDEC_REFUSED:return "REFUSED by the DSP";
 case VDEC_SILENT:return "NO ANSWER in time";
 case VDEC_DAMAGED:return "DAMAGED answer or closed channel, nothing more is sent until a restart";
 case VDEC_NO_CHANNEL:return "the DSP has no channel DAL_AQ_VID; nothing was sent";
 case VDEC_NOT_READY:return "not ready: play a sound once, then again; nothing was sent";
 case VDEC_DEAD:return "off since an earlier error, restart the phone; nothing was sent";
 case VDEC_NO_MEMORY:return "it wants more memory than leo_vdec_mb keeps";
 case VDEC_BAD_FILM:return "not a film for the DSP; nothing was sent";
 case VDEC_BUSY:return "busy";
 case VDEC_BAD_CALL:return "wrong call";
 case 1000:return "not tried yet";
 }
 return "?";
}
static bool vdec_map(void)
{
 if(!vdecSmem){
  IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(0x00100000U,LEO_VDEC_SMEM,kIODirectionInOut);
  IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;           /* kept for good */
  vdecSmem=m?(volatile uint8_t *)m->getAddress():0;
 }
 if(!vdecCsr){
  IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(0xac100000U,4096,kIODirectionInOut);
  IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;
  vdecCsr=m?(volatile uint32_t *)m->getAddress():0;
 }
 return vdecSmem&&vdecCsr;
}
static uint32_t vdec_token(void){return 0x56440000U+((++vdecTokens&0xfffU)<<4);}
static void vdec_print(void)
{
 static const char *const step[VDEC_STEPS]={"open channel","attach","initialize","close","detach"};
 static const char *const part[4]={"input","output","work 1","work 2"};
 for(unsigned i=0;i<VDEC_STEPS;i++)if(vdec.step[i].done)
  usb_printf(" %s: %s, status=%08x, %u bytes, %u ms\n",step[i],vdec_word(vdec.step[i].result),
   (unsigned)vdec.step[i].status,(unsigned)vdec.step[i].bytes,(unsigned)vdec.step[i].ms);
 if(vdec.reqValid){
  uint32_t least=0;
  usb_printf(" it needs: input queue %u\n",(unsigned)vdec.req[0]);
  for(unsigned i=0;i<4U;i++){
   const uint32_t *r=vdec.req+1U+i*3U;
   usb_printf(" %s: %u bytes, at least %u, at most %u buffers\n",part[i],(unsigned)r[0],(unsigned)r[1],(unsigned)r[2]);
   if(r[0]<0x4000000U&&r[1]<64U)least+=((r[0]+4095U)>>12)*r[1];
  }
  usb_printf(" least memory together: %u KB\n",(unsigned)(least*4U));
 }
 usb_printf(" kept memory: %u KB at %08x%s\n",(unsigned)(vdecPoolBytes>>10),(unsigned)vdecPoolPA,vdecFilm.zombie?", STILL HELD by a film the DSP did not close":"");
 if(vdecFilm.sent||vdecFilm.why)usb_printf(" last film: %ux%u, sent %u, pictures %u, errors %u, odd %u, frame message %u bytes, last status %u, end: %s\n",
  (unsigned)vdecFilm.film.width,(unsigned)vdecFilm.film.height,(unsigned)vdecFilm.sent,(unsigned)vdecFilm.frames,(unsigned)vdecFilm.errors,
  (unsigned)vdecFilm.odd,(unsigned)vdecFilm.frameBytes,(unsigned)vdecFilm.lastStatus,vdec_word(vdecFilm.why));
 usb_printf(" channel cid=%u ring=%u, SMSM %x %x %x, events=%u last=%08x, for nobody=%u\n",(unsigned)vdec.cid,(unsigned)vdec.size,
  (unsigned)vdec.smsm[0],(unsigned)vdec.smsm[1],(unsigned)vdec.smsm[2],(unsigned)vdec.events,(unsigned)vdec.lastEvent,(unsigned)vdec.strays);
}
static void vdec_thread(void *,wait_result_t)
{
 int r=vdec_map()?leo_vdec_run(&vdec,&vdecIO,vdec_token(),vdecLines):(int)VDEC_NOT_READY;
 vdecLast=r;
 if(!r&&!vdecLines)vdecGood=true;
 if(!r&&vdecLines)vdecAsked=true;
 usb_printf("vdec %s: %s\n",vdecLines?"init":"probe",vdec_word(r));vdec_print();
 usb_printf("hd2> ");OSMemoryBarrier();vdecBusy=0;
 thread_terminate_self();
}

/* ---- films ---- */
static bool vdec_film(void)
{
 if(!vdecPoolBytes||!vdec_map())return false;
 /* what a program wrote into an input buffer and never sent must not come out later over a picture of the next film */
 if(!vdecFilm.open&&vdecFilm.part[0].bytes)vdec_lines(0,vdecFilm.part[0].at,vdecFilm.part[0].bytes*vdecFilm.part[0].count);
 vdecFilm.v=&vdec;vdecFilm.io=&vdecIO;vdecFilm.clean=vdec_lines;vdecFilm.drop=vdec_lines;vdecFilm.pool=vdecPoolPA;vdecFilm.poolBytes=vdecPoolBytes;
 return true;
}
static uint32_t vdec_crc(const uint8_t *p,uint32_t row,uint32_t w,uint32_t h)
{
 static const uint32_t t[16]={0,0x1db71064U,0x3b6e20c8U,0x26d930acU,0x76dc4190U,0x6b6b51f4U,0x4db26158U,0x5005713cU,
  0xedb88320U,0xf00f9344U,0xd6d6a3e8U,0xcb61b38cU,0x9b64c2b0U,0x86d3d2d4U,0xa00ae278U,0xbdbdf21cU};
 uint32_t c=~0U;
 for(uint32_t y=0;y<h;y++,p+=row)for(uint32_t x=0;x<w;x++){c^=p[x];c=c>>4^t[c&15U];c=c>>4^t[c&15U];}
 return ~c;
}
static void vdec_clip_thread(void *,wait_result_t)
{
 const VdecClip *k=&vdecClips[vdecClip-1U];leo_vdec_session *s=&vdecFilm;leo_vdec_picture p;
 uint32_t next=0,at=0,good=0,badY=0,badC=0,seen=0,last=0,back=0,mask=0,shown=0;bool ended=false;
 uint64_t from=uptime_ms(),heard;
 int r=vdec_film()?leo_vs_open(s,vdec_token(),k->head,k->headBytes):(int)VDEC_NO_MEMORY;
 uint64_t opened=uptime_ms();heard=opened;
 usb_printf("vdec clip %u: open %s, %u ms\n",(unsigned)vdecClip,vdec_word(r),(unsigned)(opened-from));
 while(!r&&!ended){
  if(next<k->count){
   int slot=leo_vs_slot(s);
   if(slot<0&&slot!=VDEC_BUSY){r=slot;break;}
   if(slot>=0){
    uint32_t n=k->sizes[next],lead=next?0U:k->headBytes;     /* the headers once more in front of the first picture, as players do */
    uint8_t *to=vdecPoolVA+s->part[0].at+(uint32_t)slot*s->part[0].bytes;
    if(n+lead>s->part[0].bytes){r=VDEC_NO_MEMORY;break;}
    if(lead)bcopy(k->head,to,lead);
    bcopy(k->data+at,to+lead,n);
    r=leo_vs_send(s,(uint32_t)slot,n+lead,1000U+k->order[next]*33U,0);
    if(r)break;
    at+=n;if(++next==k->count&&(r=leo_vs_finish(s))!=0)break;
    continue;
   }
  }
  uint32_t kind=leo_vs_next(s,50,&p);
  if(kind!=VDEC_NONE)heard=uptime_ms();
  else if(uptime_ms()-heard>3000U){r=VDEC_SILENT;break;}
  if(kind==VDEC_END)ended=true;
  else if(kind==VDEC_FAILED)r=s->why?s->why:(int)VDEC_REFUSED;
  else if(kind==VDEC_FRAME){
   const uint8_t *y=vdecPoolVA+s->part[1].at+p.index*s->part[1].bytes,*c=y+s->film.width*s->film.height;
   uint32_t n=(p.tsLo-1000U)/33U;
   if(!seen)usb_printf(" first picture: buffer %u, %ux%u, shown %u,%u..%u,%u, time %u, %u ms after opening\n",(unsigned)p.index,(unsigned)p.width,(unsigned)p.height,
    (unsigned)p.x1,(unsigned)p.y1,(unsigned)p.x2,(unsigned)p.y2,(unsigned)p.tsLo,(unsigned)(heard-opened));
   seen++;
   if(p.tsHi||p.tsLo<1000U||n>=k->count||n*33U+1000U!=p.tsLo||(mask>>n&1U)){usb_printf(" a picture with the strange time %u:%u\n",(unsigned)p.tsHi,(unsigned)p.tsLo);}
   else{
    mask|=1U<<n;if(seen>1U&&n<last)back++;last=n;
    uint32_t a=vdec_crc(y,s->film.width,k->w,k->h),b=vdec_crc(c,s->film.width,k->w,k->h/2U);
    bool okY=a==k->sums[n][0],okC=b==k->sums[n][1];
    if(okY&&okC)good++;
    else{
     if(!okY)badY++;if(!okC)badC++;
     if(shown++<2U){                                          /* enough to see from the log what is different */
      usb_printf(" picture %u: Y %08x want %08x, VU %08x want %08x, damaged blocks %u\n  Y",(unsigned)n,(unsigned)a,(unsigned)k->sums[n][0],(unsigned)b,(unsigned)k->sums[n][1],(unsigned)p.concealed);
      for(unsigned i=0;i<16U;i++)usb_printf(" %02x",y[i]);
      usb_printf("\n  middle");for(unsigned i=0;i<16U;i++)usb_printf(" %02x",y[k->h/2U*s->film.width+k->w/2U+i]);
      usb_printf("\n  VU");for(unsigned i=0;i<16U;i++)usb_printf(" %02x",c[i]);
      usb_printf("\n");
      for(uint32_t align=2048U;okY&&!okC&&align<=8192U;align*=2U){   /* does the colour begin at a rounded place? */
       uint32_t off=(s->film.width*s->film.height+align-1U)&~(align-1U);
       if(off+s->film.width*k->h/2U<=s->part[1].bytes&&vdec_crc(y+off,s->film.width,k->w,k->h/2U)==k->sums[n][1])usb_printf("  the colour is right at byte %u\n",(unsigned)off);
      }
     }
    }
   }
   r=leo_vs_give(s,p.index);
  }
 }
 uint64_t done=uptime_ms();
 if(s->open)leo_vs_close(s);
 usb_printf("vdec clip %u: %s. %u of %u pictures right, Y wrong %u, colour wrong %u, %u times out of order, %u ms for %u pictures\n",(unsigned)vdecClip,
  r?vdec_word(r):good==k->count&&!back?"PASSED":good==k->count?"PASSED, but the order is that of the data":"NOT RIGHT",(unsigned)good,(unsigned)k->count,(unsigned)badY,(unsigned)badC,(unsigned)back,(unsigned)(done-opened),(unsigned)seen);
 vdecLast=r;vdec_print();usb_printf("hd2> ");
 OSMemoryBarrier();vdecBusy=0;
 thread_terminate_self();
}

/* ---- the decoder for a player ---- */
class IOS6LeoVideoDecoder:public IOService{
 OSDeclareDefaultStructors(IOS6LeoVideoDecoder);
public:
 virtual IOReturn newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler);
};
class IOS6LeoVideoClient:public IOUserClient{
 OSDeclareDefaultStructors(IOS6LeoVideoClient);
 task_t owner;IOLock *lock;IOMemoryMap *in,*out;bool counted,ending;
 static void bury(void *,wait_result_t);
 IOReturn opened(IOExternalMethodArguments *a);
 void unmap(void);
public:
 virtual bool initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties);
 virtual void free(void);
 virtual IOReturn clientClose(void);
 virtual IOReturn externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *d=0,OSObject *t=0,void *r=0);
};
OSDefineMetaClassAndStructors(IOS6LeoVideoDecoder,IOService);
OSDefineMetaClassAndStructors(IOS6LeoVideoClient,IOUserClient);

IOReturn IOS6LeoVideoDecoder::newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler)
{
 char name[32];bzero(name,sizeof(name));
 if(!handler)return kIOReturnBadArgument;
 *handler=0;
 if(type||task!=current_task())return kIOReturnBadArgument;
 proc_selfname(name,sizeof(name)-1);
 if(strncmp(name,"YouTube",sizeof(name)))return kIOReturnNotPermitted;    /* against accidents; a name can be chosen */
 if(!OSCompareAndSwap(0,1,&vdecBusy))return kIOReturnBusy;
 IOS6LeoVideoClient *c=new IOS6LeoVideoClient;
 if(!c||!c->initWithTask(task,security,type,properties)){               /* a client that counted gives vdecBusy back in free() */
  if(c)c->release();else vdecBusy=0;
  return kIOReturnNoMemory;
 }
 if(!c->attach(this)){c->release();return kIOReturnError;}
 if(!c->start(this)){c->detach(this);c->release();return kIOReturnError;}
 *handler=c;return kIOReturnSuccess;
}
bool IOS6LeoVideoClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 owner=task;in=out=0;ending=false;lock=0;counted=true;                   /* free() is called in every case */
 if(!task||!IOUserClient::initWithTask(task,security,type,properties))return false;
 lock=IOLockAlloc();return lock!=0;
}
void IOS6LeoVideoClient::unmap(void){if(in){in->release();in=0;}if(out){out->release();out=0;}}
void IOS6LeoVideoClient::free(void)                                      /* only after bury() gave its reference back */
{
 unmap();
 if(lock){IOLockFree(lock);lock=0;}
 if(counted){counted=false;OSMemoryBarrier();vdecBusy=0;}
 IOUserClient::free();
}
/* Closing may take two seconds when the DSP is silent: not in the thread of a program that ends. */
void IOS6LeoVideoClient::bury(void *who,wait_result_t)
{
 IOS6LeoVideoClient *c=(IOS6LeoVideoClient *)who;
 IOLockLock(c->lock);leo_vs_close(&vdecFilm);IOLockUnlock(c->lock);
 IOLog("IOS6LEO VIDEO film ended: sent %u, pictures %u, errors %u, %s\n",(unsigned)vdecFilm.sent,(unsigned)vdecFilm.frames,(unsigned)vdecFilm.errors,vdec_word(vdecFilm.why));
 c->release();
 thread_terminate_self();
}
IOReturn IOS6LeoVideoClient::clientClose(void)                           /* also when the program dies */
{
 IOLockLock(lock);bool first=!ending;ending=true;bool film=vdecFilm.open;unmap();IOLockUnlock(lock);
 if(first&&film){
  thread_t t=THREAD_NULL;retain();
  if(kernel_thread_start_priority(bury,this,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
  else{IOLockLock(lock);leo_vs_close(&vdecFilm);IOLockUnlock(lock);release();}
 }
 terminate();return kIOReturnSuccess;
}
IOReturn IOS6LeoVideoClient::opened(IOExternalMethodArguments *a)
{
 uint8_t head[HD2VDEC_HEAD];uint32_t n=a->structureInputSize;int r;leo_vdec_session *s=&vdecFilm;
 if(!a->structureInput||a->structureInputDescriptor||!n||n>sizeof(head)||a->scalarOutputCount<11U)return kIOReturnBadArgument;
 bcopy(a->structureInput,head,n);
 for(uint32_t i=0;i<11U;i++)a->scalarOutput[i]=0;
 a->scalarOutputCount=11;a->scalarOutput[10]=HD2VDEC_INTERFACE;
 r=vdec_film()?leo_vs_open(s,vdec_token(),head,n):(int)VDEC_NO_MEMORY;
 if(!r){
  in=vdecPool->createMappingInTask(owner,0,kIOMapAnywhere|kIOMapCopybackCache,s->part[0].at,s->part[0].bytes*s->part[0].count);
  out=vdecPool->createMappingInTask(owner,0,kIOMapAnywhere|kIOMapReadOnly|kIOMapCopybackCache,s->part[1].at,s->part[1].bytes*s->part[1].count);
  if(!in||!out){unmap();leo_vs_close(s);r=VDEC_NO_MEMORY;}
 }
 IOLog("IOS6LEO VIDEO film %ux%u profile %u level %u: %s, %u inputs of %u, %u pictures of %u\n",(unsigned)s->film.width,(unsigned)s->film.height,(unsigned)s->film.profile,
  (unsigned)s->film.level,vdec_word(r),(unsigned)s->part[0].count,(unsigned)s->part[0].bytes,(unsigned)s->part[1].count,(unsigned)s->part[1].bytes);
 a->scalarOutput[0]=(uint64_t)(int64_t)r;
 if(r)return kIOReturnSuccess;
 a->scalarOutput[1]=in->getAddress();a->scalarOutput[2]=s->part[0].count;a->scalarOutput[3]=s->part[0].bytes;
 a->scalarOutput[4]=out->getAddress();a->scalarOutput[5]=s->part[1].count;a->scalarOutput[6]=s->part[1].bytes;
 a->scalarOutput[7]=s->film.width;a->scalarOutput[8]=s->film.height;a->scalarOutput[9]=s->queueMax;
 return kIOReturnSuccess;
}
IOReturn IOS6LeoVideoClient::externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *,OSObject *,void *)
{
 leo_vdec_session *s=&vdecFilm;IOReturn r=kIOReturnSuccess;int result=VDEC_BAD_CALL;
 if(!a||isInactive())return kIOReturnNotReady;
 a->structureOutputSize=0;
 IOLockLock(lock);
 if(ending)r=kIOReturnNotReady;
 else if(selector==HD2VDEC_OPEN)r=s->open?kIOReturnBusy:opened(a);
 else if(!a->scalarOutputCount)r=kIOReturnBadArgument;
 else switch(selector){
 case HD2VDEC_SLOT:result=leo_vs_slot(s);break;
 case HD2VDEC_SEND:
  if(a->scalarInputCount<3U||a->scalarInput[0]>=LEO_VDEC_IN||a->scalarInput[1]>0x2000000ULL){r=kIOReturnBadArgument;break;}
  result=leo_vs_send(s,(uint32_t)a->scalarInput[0],(uint32_t)a->scalarInput[1],(uint32_t)a->scalarInput[2],(uint32_t)(a->scalarInput[2]>>32));break;
 case HD2VDEC_NEXT:{
  leo_vdec_picture p;
  if(a->scalarInputCount<1U||a->scalarOutputCount<5U){r=kIOReturnBadArgument;break;}
  result=(int)leo_vs_next(s,a->scalarInput[0]>HD2VDEC_WAIT_MS?(uint32_t)HD2VDEC_WAIT_MS:(uint32_t)a->scalarInput[0],&p);
  a->scalarOutput[1]=p.index;a->scalarOutput[2]=(uint64_t)p.tsHi<<32|p.tsLo;a->scalarOutput[3]=p.concealed;a->scalarOutput[4]=s->flying;break;}
 case HD2VDEC_GIVE:
  if(a->scalarInputCount<1U||a->scalarInput[0]>=LEO_VDEC_OUT){r=kIOReturnBadArgument;break;}
  result=leo_vs_give(s,(uint32_t)a->scalarInput[0]);break;
 case HD2VDEC_FINISH:result=leo_vs_finish(s);break;
 case HD2VDEC_FLUSH:result=leo_vs_flush(s);break;
 default:r=kIOReturnUnsupported;
 }
 if(!r&&selector!=HD2VDEC_OPEN){a->scalarOutput[0]=(uint64_t)(int64_t)result;a->scalarOutputCount=selector==HD2VDEC_NEXT?5U:1U;}
 IOLockUnlock(lock);return r;
}
/* At the start: only memory is taken and an object published. Nothing is sent to the DSP before a player or a command asks. */
extern "C" void ios6leo_register_vdec(IOService *platform)
{
 int want=0,mb=12;uint32_t bytes,covered=0;uint64_t first=0;
 if(!PE_parse_boot_argn("leo_vdec",&want,sizeof(want))||(want!=1&&want!=2)||vdecPool||!platform)return;
 (void)PE_parse_boot_argn("leo_vdec_mb",&mb,sizeof(mb));
 if(mb<4)mb=4;if(mb>32)mb=32;
 bytes=(uint32_t)mb<<20;
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMemoryKernelUserShared,bytes,4096);
 while(m&&covered<bytes){                                  /* the whole chain is looked at, as the other drivers do */
  IOByteCount length=0;uint64_t physical=m->getPhysicalSegment(covered,&length,kIOMemoryMapperNone);
  if(!length||length>bytes-covered)break;
  if(!covered)first=physical;else if(physical!=first+covered)break;
  covered+=(uint32_t)length;
 }
 if(!m||covered!=bytes||(first&4095U)||first<0x12000000ULL||first>0x2e700000ULL-bytes||!m->getBytesNoCopy()){
  if(m)m->release();IOLog("IOS6LEO VIDEO no %d MB in one piece; films are decoded by the processor\n",mb);return;
 }
 vdecPoolVA=(uint8_t *)m->getBytesNoCopy();bzero(vdecPoolVA,bytes);flush_dcache((vm_offset_t)vdecPoolVA,bytes,FALSE);
 vdecPoolPA=(uint32_t)first;vdecPoolBytes=bytes;vdecPool=m;
 IOLog("IOS6LEO VIDEO %d MB kept at %08x\n",mb,(unsigned)vdecPoolPA);
 if(want!=1)return;
 IOS6LeoVideoDecoder *d=new IOS6LeoVideoDecoder;
 if(!d)return;
 if(!d->init()||!d->attach(platform)){d->release();return;}
 if(!d->start(platform)){d->detach(platform);d->release();return;}
 d->registerService();IOLog("IOS6LEO VIDEO decoder offered (leo_vdec=1)\n");
}

static void vdec_command(const char *rest)
{
 while(*rest==' ')rest++;
 const char *more=rest;uint32_t lines=0,clip=0;
 if(word(rest,"init",&more)){unsigned n=parse_number(&more);lines=n==480U?480U:n==0U||n==360U?360U:1U;}
 else if(word(rest,"clip",&more)){unsigned n=parse_number(&more);clip=n==2U?2U:n<2U?1U:3U;}
 else if(!word(rest,"probe",&more)){
  if(vdecBusy)usb_printf("vdec: in use\n");
  else{usb_printf("vdec: %s\n",vdec_word(vdecLast));vdec_print();}
  usb_printf("usage: vdec probe | vdec init [360|480] | vdec clip [1|2]\n");return;
 }
 if(lines==1U){usb_printf("vdec: 360 or 480 only\n");return;}
 if(clip==3U){usb_printf("vdec: clip 1 or 2 only\n");return;}
 if(!OSCompareAndSwap(0,1,&vdecBusy)){usb_printf("vdec: in use\n");return;}
 const char *no=0;
 if(clip&&!vdecPoolBytes)no="needs leo_vdec=1 or 2 in the boot line";
 else if(clip&&!vdecAsked)no="first a good vdec init in this start";
 else if(lines&&!vdecGood)no="first a good vdec probe in this start";
 else if(!clip&&vdecFilm.zombie)no="the last film is still held by the DSP";
 if(no){vdecBusy=0;usb_printf("vdec: %s; nothing was sent\n",no);return;}
 vdecLines=lines;vdecClip=clip;
 thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(clip?vdec_clip_thread:vdec_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("vdec started\n");}
 else{vdecBusy=0;usb_printf("vdec: no thread\n");}
}
