#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * GL lists from backboardd to the Adreno 200.
 *
 * Off unless the boot argument leo_gl is there: 1 = for backboardd, 2 = also for the test program hd2gltest. It needs leo_gpu=1 too.
 *
 *   - User space sends a list (hd2gl_abi.h): no commands, no programs, no addresses. It is copied once and only the copy is used.
 *   - hd2gl_check looks at every number in it, with the real sizes of the memory it names; the caller must own that memory.
 *   - The GPU's own page table contains the pages of this one list, read-only unless drawn into, and an empty page behind each piece.
 *     GPU addresses outside of the table's window are physical ones, so all addresses are made here or in hd2gl_pm4.c.
 *   - A list the GPU cannot draw is refused before anything is drawn; the engine then draws all of it with the CPU.
 *   - If the GPU does not finish, or touches a page that is not there, it is given up until the next start. Memory it may still
 *     be writing to is then never given back.
 * Own code.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <pexpert/pexpert.h>
extern "C" {
#include <kern/task.h>
#include <kern/thread_call.h>
#include <sys/proc.h>
}
#include "hd2gl_pm4.h"
#include "hd2gl_driver.h"

extern "C" unsigned int vm_page_free_count,vm_page_free_wanted;
extern "C" kern_return_t thread_wakeup_prim(event_t event,boolean_t one_thread,wait_result_t result);
static uint32_t glNoBuffer;                                                      /* buffers refused since the start */
extern "C" uint64_t mach_absolute_time(void);
void ios6leo_register_gl(IOService *platform);

/* Switching the GPU on takes at least 60 ms, so it stays on over short pauses. What that costs in power is not measured. */
enum { WAIT_MS=500, IDLE_SECONDS=30, KEEP_FREE_PAGES=256, TABLE_BYTES=HD2GL_PT_BYTES+4096 };

struct GLMemory{IOBufferMemoryDescriptor *m;uint8_t *va;uint32_t pa;};           /* uncached; pa only where it lies in one piece */
enum { GL_TRY_FAST=32, GL_TRY_ALL=HD2GL_TRY_ALL|32, FAST_CMD=0x30000, FAST_VTX=0x10000 };   /* the switch; ordinary memory a list is made in */
static uint8_t *glFast;
struct GLHeld{uint32_t kind,id,bytes,va,from,end;bool written,readOnly;IOMemoryDescriptor *m;const uint32_t *page;};  /* from, end: the part a list uses, for the caches */
struct GLCost{uint64_t build,before,gpu,after,longest,check,pages,clear;uint32_t lists,commands,refused;};      /* times in ticks, since "gpu opt" was last asked */
static GLCost glCost;static char glFrame[161];                                /* the last line of the engine about its frames */

static IOLock *glLock;                                                           /* everything below, and the GPU */
static GLMemory glTable,glCommands,glVertices,glControl;
static uint32_t *glList;static uint32_t glInitWords;
static bool glDead,glOn,glTimer,glOffered;static const char *glWhy;static uint32_t glWhyAt;static uint32_t glFence,glNextBuffer,glBufferBytes,glDrawn;
static uint64_t glLastUse;static thread_call_t glIdleCall;
static GLHeld glHeld[HD2GL_MAX_SURFACES];static uint32_t glHeldCount;

/* ---- memory of our own */
static bool gl_memory(GLMemory *o,uint32_t bytes,bool onePiece)
{
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(
  kIODirectionInOut|kIOMemoryMapperNone|kIOMapInhibitCache|(onePiece?kIOMemoryPhysicallyContiguous:0),bytes,4096);
 if(!m)return false;
 uint8_t *va=(uint8_t *)m->getBytesNoCopy();uint32_t first=0;bool ok=va!=0;
 for(uint32_t at=0;ok&&at<bytes;at+=4096){
  IOByteCount n=0;uint64_t pa=m->getPhysicalSegment(at,&n,kIOMemoryMapperNone);
  if(!pa||pa>>32||(pa&4095U)||n<4096U||(onePiece&&at&&pa!=(uint64_t)first+at))ok=false;
  if(!at)first=(uint32_t)pa;
 }
 /* nothing cached of it may be written back later over what the GPU or we put there */
 if(ok)ok=m->performOperation(kIOMemoryIncoherentIOFlush,0,bytes)==kIOReturnSuccess;
 if(!ok){m->release();return false;}
 bzero(va,bytes);
 o->m=m;o->va=va;o->pa=first;return true;
}
static struct hd2gl_space gl_space(void){struct hd2gl_space s;s.pte=(uint32_t *)glTable.va;s.next=HD2GL_SURFACE_VA;return s;}

/* takes all pieces out of the table again. next: nothing was put in behind it */
static void gl_clear(struct hd2gl_space *s,bool fast)
{
 if(!fast){hd2gl_space_reset(s);return;}
 for(uint32_t i=(HD2GL_SURFACE_VA-HD2GL_VA_BASE)>>12,end=(s->next-HD2GL_VA_BASE)>>12;i<end;i++)s->pte[i]=0;
 s->next=HD2GL_SURFACE_VA;
}
/* every page of a piece of memory at va. The first byte must begin a page: the table knows only whole ones */
static bool gl_pages(struct hd2gl_space *s,uint32_t va,IOMemoryDescriptor *m,uint32_t bytes,uint32_t access)
{
 uint32_t at=0;
 while(at<bytes){
  IOByteCount n=0;uint64_t pa=m->getPhysicalSegment(at,&n,kIOMemoryMapperNone);uint32_t rest=bytes-at;
  if(!pa||pa>>32||(pa&4095U))return false;
  if(n>rest)n=rest;
  if(n!=rest)n&=~(IOByteCount)4095U;                                             /* a piece that ends inside a page is only good at the end */
  if(!n)return false;
  for(uint32_t k=0;k<n;k+=4096)if(hd2gl_space_page(s,va+at+k,(uint32_t)pa+k,access))return false;
  at+=n;
 }
 return true;
}

/* Trial HD2GL_TRY_CACHE: which bytes of each piece does the list read or write? Otherwise all of it */
static void gl_used(const struct hd2gl_view *v,bool part)
{
 static const uint8_t units[HD2GL_PROGRAMS]=HD2GL_PROGRAM_UNITS;
 uint8_t at[HD2GL_MAX_SURFACES];uint32_t i,k,u;
 for(k=0;k<glHeldCount;k++){glHeld[k].from=part?glHeld[k].bytes:0;glHeld[k].end=part?0:glHeld[k].bytes;}
 if(!part)return;
 for(i=0;i<v->list->surfaces;i++)for(at[i]=0,k=0;k<glHeldCount;k++)if(glHeld[k].kind==v->surface[i].kind&&glHeld[k].id==v->surface[i].id)at[i]=(uint8_t)k;
 for(i=0;i<v->list->commands;i++){
  const struct hd2gl_command *c=&v->command[i];
  uint32_t n=c->op==HD2GL_DRAW?units[c->program]:0;
  for(u=0;u<=n;u++){                                                               /* the textures, then the target: whole strips of 32 lines */
   uint32_t which=u<n?c->unit[u].surface:c->target;const struct hd2gl_surface *s=&v->surface[which];GLHeld *h=&glHeld[at[which]];
   uint32_t top=u<n?0:c->y&~31U,last=u<n?s->height:((uint32_t)c->y+c->h+31U)&~31U;
   if(last>s->height)last=s->height;
   uint32_t from=s->offset+top*s->stride,end=s->offset+last*s->stride;
   if(end>h->bytes)end=h->bytes;
   if(from<h->from)h->from=from;
   if(end>h->end)h->end=end;
  }
 }
}
static void gl_cache(const GLHeld *h,bool part)
{
 /* what the GPU only reads need not leave the cache: write back is enough */
 if(h->from<h->end)(void)h->m->performOperation(part&&!h->written?kIOMemoryIncoherentIOStore:kIOMemoryIncoherentIOFlush,h->from,h->end-h->from);
}
static uint32_t gl_us(uint64_t ticks,uint32_t n){uint64_t ns=0;AbsoluteTime t;bcopy(&ticks,&t,sizeof(t));absolutetime_to_nanoseconds(t,&ns);return n?(uint32_t)(ns/1000ULL/n):0;}
/* the serial command "gpu opt": value < 0 only asks */
extern "C" int ios6leo_gpu_opt(int value,char *text,unsigned size)
{
 GLCost c;bzero(&c,sizeof(c));
 if(value>(int)GL_TRY_ALL){snprintf(text,size,"usage: gpu opt [0..63] (1 flushes, 2 waits, 4 caches, 8 hidden, 16 table, 32 build)\n");return -1;}
 if(glLock){IOLockLock(glLock);c=glCost;bzero(&glCost,sizeof(glCost));if(value>=0)hd2gl_try=(uint32_t)value;IOLockUnlock(glLock);}
 else if(value>=0)hd2gl_try=(uint32_t)value;
 snprintf(text,size,"picture buffers %u KB, refused %u; read-only images %u; gpu opt %u: until now %u lists, %u commands, %u refused; per list in us: build %u (check %u, pages %u), clean-up %u, caches before %u, GPU %u, caches after %u, longest list %u\n",
  (unsigned)(glBufferBytes>>10),(unsigned)glNoBuffer,(unsigned)ios7lab_surface_read_only_count(),(unsigned)hd2gl_try,(unsigned)c.lists,(unsigned)c.commands,(unsigned)c.refused,(unsigned)gl_us(c.build,c.lists),(unsigned)gl_us(c.check,c.lists),(unsigned)gl_us(c.pages,c.lists),(unsigned)gl_us(c.clear,c.lists),(unsigned)gl_us(c.before,c.lists),
  (unsigned)gl_us(c.gpu,c.lists),(unsigned)gl_us(c.after,c.lists),(unsigned)gl_us(c.longest,c.lists?1U:0));
 if(glLock){
  IOLockLock(glLock);unsigned n=(unsigned)strlen(text);
  if(glFrame[0]&&n+sizeof(glFrame)+2U<size)snprintf(text+n,size-n,"%s\n",glFrame);
  IOLockUnlock(glLock);
 }
 return 0;
}

/* ---- the GPU, on when needed */
static void gl_idle(thread_call_param_t,thread_call_param_t);
static void gl_arm(void)
{
 AbsoluteTime when;
 if(glTimer||!glIdleCall)return;
 clock_interval_to_deadline(IDLE_SECONDS,NSEC_PER_SEC,&when);
 glTimer=true;thread_call_enter_delayed(glIdleCall,when);
}
static void gl_idle(thread_call_param_t,thread_call_param_t)
{
 uint64_t passed,ns=0;AbsoluteTime t;
 IOLockLock(glLock);
 glTimer=false;
 if(glOn&&!glDead){
  passed=mach_absolute_time()-glLastUse;bcopy(&passed,&t,sizeof(t));absolutetime_to_nanoseconds(t,&ns);
  if(ns>=(uint64_t)IDLE_SECONDS*NSEC_PER_SEC){ios6leo_gpu_release();glOn=false;}
  else gl_arm();
 }
 IOLockUnlock(glLock);
}
static void gl_give_up(const char *why)
{
 uint32_t at=0,status=ios6leo_gpu_fault(&at);
 glDead=true;glWhy=why;glWhyAt=at?at:status;                                   /* told to the switch after the lock is released */
 IOLog("IOS6LEO GL given up until the next start: %s; memory status %08x at %08x, %u lists were drawn\n",why,(unsigned)status,(unsigned)at,(unsigned)glDrawn);
}
static bool gl_submit(uint32_t words)
{
 glFence++;
 if(ios6leo_gpu_submit(HD2GL_CMD_VA,words,glControl.pa,glFence,WAIT_MS))return false;
 return *(volatile uint32_t *)glControl.va==glFence;                              /* idle, but was our fence reached? */
}
/* 0 = the GPU runs, sees our table and has its fixed state */
static int gl_power(void)
{
 if(glDead)return -1;
 int r=ios6leo_gpu_acquire();
 if(r<0){gl_give_up("it does not start");return -1;}
 if(!glOn||r==1){
  glOn=true;
  if(ios6leo_gpu_mmu(HD2GL_MMU_CONFIG,HD2GL_VA_RANGE,glTable.pa,glTable.pa+HD2GL_PT_BYTES)){gl_give_up("the memory table is not taken");return -1;}
  glInitWords=hd2gl_pm4_init((uint32_t *)glCommands.va,HD2GL_CMD_BYTES/4U);
  ios6leo_gpu_mmu_invalidate();
  uint32_t at=0;
  if(!glInitWords||!gl_submit(glInitWords)||ios6leo_gpu_fault(&at)){gl_give_up("the first commands");return -1;}
 }
 glLastUse=mach_absolute_time();gl_arm();
 return 0;
}

/* ---- */
class IOS6LeoGLDriver:public IOService{
 OSDeclareDefaultStructors(IOS6LeoGLDriver);
public:
 virtual IOReturn newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler);
};
class IOS6LeoGLClient:public IOUserClient{
 OSDeclareDefaultStructors(IOS6LeoGLClient);
 struct Buffer{uint32_t id,bytes,*page;IOBufferMemoryDescriptor *m;IOMemoryMap *map;} buffer[HD2GL_MAX_BUFFERS];
 task_t owner;
 static uint32_t resolve(void *who,uint32_t kind,uint32_t id,uint32_t *access);
 void drop(void);
 void forget(Buffer *);
 int draw(uint32_t bytes,uint32_t *detail);
 IOReturn copyIn(IOExternalMethodArguments *,uint32_t *bytes);
public:
 virtual bool initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties);
 virtual void free(void);
 virtual IOReturn clientClose(void);
 virtual IOReturn externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *d=0,OSObject *t=0,void *r=0);
};
OSDefineMetaClassAndStructors(IOS6LeoGLDriver,IOService);
OSDefineMetaClassAndStructors(IOS6LeoGLClient,IOUserClient);

static int gl_mode(void){int v=0;(void)PE_parse_boot_argn("leo_gl",&v,sizeof(v));return v;}

IOReturn IOS6LeoGLDriver::newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **handler)
{
 char name[32];bzero(name,sizeof(name));
 if(!handler)return kIOReturnBadArgument;
 *handler=0;
 if(type||task!=current_task())return kIOReturnBadArgument;
 proc_selfname(name,sizeof(name)-1);
 /* A name can be chosen by whoever starts a program. This keeps others out by accident; what protects the kernel is the check */
 if(strncmp(name,"backboardd",sizeof(name))&&!(gl_mode()==2&&!strncmp(name,"hd2gltest",sizeof(name))))return kIOReturnNotPermitted;
 IOS6LeoGLClient *c=new IOS6LeoGLClient;
 if(!c)return kIOReturnNoMemory;
 if(!c->initWithTask(task,security,type,properties)){c->release();return kIOReturnNoMemory;}
 if(!c->attach(this)){c->release();return kIOReturnError;}
 if(!c->start(this)){c->detach(this);c->release();return kIOReturnError;}
 IOLog("IOS6LEO GL opened by %s\n",name);
 *handler=c;return kIOReturnSuccess;
}

bool IOS6LeoGLClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 owner=0;bzero(buffer,sizeof(buffer));
 if(!task||!IOUserClient::initWithTask(task,security,type,properties))return false;
 task_reference(task);owner=task;return true;
}
void IOS6LeoGLClient::forget(Buffer *b)
{
 if(!b->id)return;
 if(b->map)b->map->release();
 if(b->m)b->m->release();
 if(b->page)IOFree(b->page,(b->bytes>>12)*4U);
 glBufferBytes-=b->bytes;bzero(b,sizeof(*b));
}
/* a call in progress keeps the client, so no list of this client is being drawn here */
void IOS6LeoGLClient::free(void)
{
 if(owner){
  IOLockLock(glLock);
  for(uint32_t i=0;i<HD2GL_MAX_BUFFERS;i++)forget(&buffer[i]);
  IOLockUnlock(glLock);
  task_deallocate(owner);owner=0;
 }
 IOUserClient::free();
}
IOReturn IOS6LeoGLClient::clientClose(void){terminate();return kIOReturnSuccess;}

/* hd2gl_check asks once for every line of the surface table: what is it, may the caller, how big? It stays until drop() */
uint32_t IOS6LeoGLClient::resolve(void *who,uint32_t kind,uint32_t id,uint32_t *access)
{
 IOS6LeoGLClient *me=(IOS6LeoGLClient *)who;GLHeld *h;uint32_t i;
 *access=HD2GL_READ|HD2GL_WRITE;
 for(i=0;i<glHeldCount;i++)if(glHeld[i].kind==kind&&glHeld[i].id==id){if(glHeld[i].readOnly)*access=HD2GL_READ;return glHeld[i].bytes;}
 if(glHeldCount>=HD2GL_MAX_SURFACES||!id)return 0;
 h=&glHeld[glHeldCount];bzero(h,sizeof(*h));
 if(kind==HD2GL_IOSURFACE)h->bytes=ios7lab_surface_hold(me->owner,id,&h->m);
 else for(i=0;i<HD2GL_MAX_BUFFERS;i++)if(me->buffer[i].id==id){h->m=me->buffer[i].m;h->m->retain();h->bytes=me->buffer[i].bytes;h->page=me->buffer[i].page;break;}
 if(!h->bytes||!h->m)return 0;
 h->readOnly=kind==HD2GL_IOSURFACE&&ios7lab_surface_read_only(id);if(h->readOnly)*access=HD2GL_READ;
 h->kind=kind;h->id=id;glHeldCount++;
 return h->bytes;
}
void IOS6LeoGLClient::drop(void)
{
 for(uint32_t i=0;i<glHeldCount;i++){if(glHeld[i].kind==HD2GL_IOSURFACE)ios7lab_surface_drop(glHeld[i].id);else glHeld[i].m->release();}
 glHeldCount=0;
}

/* glLock is held; the list is in glList */
int IOS6LeoGLClient::draw(uint32_t bytes,uint32_t *detail)
{
 struct hd2gl_view view;struct hd2gl_space space=gl_space();
 uint32_t base[HD2GL_MAX_SURFACES],i,k,words=0;int r;bool part=(hd2gl_try&HD2GL_TRY_CACHE)!=0,fast=(hd2gl_try&GL_TRY_FAST)!=0;
 uint64_t t0=mach_absolute_time(),t1,t2,t3,t4,ta,tb;
 glHeldCount=0;
 r=hd2gl_check(glList,bytes,resolve,this,&view,detail);
 if(!r)r=hd2gl_pm4_can(&view);
 if(r){glCost.refused++;drop();return r;}
 for(i=0;i<view.list->commands;i++){
  const struct hd2gl_surface *t=&view.surface[view.command[i].target];
  for(k=0;k<glHeldCount;k++)if(glHeld[k].kind==t->kind&&glHeld[k].id==t->id)glHeld[k].written=true;
 }
 if(gl_power()){drop();return HD2GL_NO_GPU;}                                    /* before the caches: costs nothing when the GPU is gone */
 ta=mach_absolute_time();
 gl_clear(&space,fast);
 for(k=0;k<glHeldCount&&!r;k++){
  GLHeld *h=&glHeld[k];
  h->va=hd2gl_space_take(&space,h->bytes);
  if(!h->va)r=HD2GL_NO_ROOM;
  else if(fast&&h->page){
   for(i=0;i<h->bytes>>12&&!r;i++)if(hd2gl_space_page(&space,h->va+(i<<12),h->page[i],h->written?HD2GL_READ|HD2GL_WRITE:HD2GL_READ))r=HD2GL_BAD_PAGE;
  }
  else if(!gl_pages(&space,h->va,h->m,h->bytes,h->written?HD2GL_READ|HD2GL_WRITE:HD2GL_READ))r=HD2GL_BAD_PAGE;
 }
 for(i=0;i<view.list->surfaces&&!r;i++)
  for(k=0;k<glHeldCount;k++)if(glHeld[k].kind==view.surface[i].kind&&glHeld[k].id==view.surface[i].id)base[i]=glHeld[k].va;
 tb=mach_absolute_time();
 if(!r){
  uint32_t vtx=(HD2GL_VTX_EXTRA+6U*view.list->commands+view.list->vertices)*48U;  /* at most */
  bool made=fast&&glFast&&vtx<=FAST_VTX;
  if(made){
   made=!hd2gl_pm4_build(&view,base,HD2GL_VTX_VA,(struct hd2gl_vertex *)(void *)(glFast+FAST_CMD),(uint32_t *)(void *)glFast,FAST_CMD/4U,&words);
   if(made){bcopy(glFast,glCommands.va,words*4U);bcopy(glFast+FAST_CMD,glVertices.va,vtx);}
  }
  if(!made)r=hd2gl_pm4_build(&view,base,HD2GL_VTX_VA,(struct hd2gl_vertex *)glVertices.va,(uint32_t *)glCommands.va,HD2GL_CMD_BYTES/4U,&words);
 }
 if(!r&&words){
  /* what the CPU has written goes to memory; of what the GPU writes nothing may stay in the cache either */
  t1=mach_absolute_time();
  gl_used(&view,part);
  for(k=0;k<glHeldCount;k++)gl_cache(&glHeld[k],part);
  t2=mach_absolute_time();
  ios6leo_gpu_mmu_invalidate();
  if(!gl_submit(words)){
   gl_give_up("a list was not finished");*detail=glDrawn;
   glHeldCount=0;                                                                /* on purpose without drop(): it may still write there */
   return HD2GL_STUCK;
  }
  t3=mach_absolute_time();
  /* the CPU may have read ahead while the GPU was drawing */
  for(k=0;k<glHeldCount;k++)if(glHeld[k].written)gl_cache(&glHeld[k],part);
  t4=mach_absolute_time();glCost.lists++;glCost.commands+=view.list->commands;
  glCost.build+=t1-t0;glCost.check+=ta-t0;glCost.pages+=tb-ta;glCost.before+=t2-t1;glCost.gpu+=t3-t2;glCost.after+=t4-t3;if(t4-t0>glCost.longest)glCost.longest=t4-t0;
  uint32_t at=0;
  if(ios6leo_gpu_fault(&at)){*detail=at;gl_give_up("a page that is not there");r=HD2GL_FAULT;}
  else glDrawn++;
  glLastUse=mach_absolute_time();
 }
 ta=mach_absolute_time();
 gl_clear(&space,fast);                                                         /* idle: nothing of this list stays reachable */
 drop();
 glCost.clear+=mach_absolute_time()-ta;
 return r;
}

IOReturn IOS6LeoGLClient::copyIn(IOExternalMethodArguments *a,uint32_t *bytes)
{
 IOMemoryDescriptor *d=a->structureInputDescriptor;
 uint64_t n=d?(uint64_t)d->getLength():a->structureInputSize;
 if(n<sizeof(struct hd2gl_list)||n>HD2GL_MAX_BYTES)return kIOReturnBadArgument;
 *bytes=(uint32_t)n;
 if(!d){
  if(!a->structureInput)return kIOReturnBadArgument;
  bcopy(a->structureInput,glList,*bytes);return kIOReturnSuccess;
 }
 IOReturn r=d->prepare(kIODirectionOut);
 if(r!=kIOReturnSuccess)return r;
 IOByteCount got=d->readBytes(0,glList,*bytes);
 d->complete(kIODirectionOut);
 return got==*bytes?kIOReturnSuccess:kIOReturnVMError;
}

IOReturn IOS6LeoGLClient::externalMethod(uint32_t selector,IOExternalMethodArguments *a,IOExternalMethodDispatch *,OSObject *,void *)
{
 IOReturn r=kIOReturnBadArgument;
 if(!a||isInactive())return kIOReturnNotReady;
 if(selector==HD2GL_CALL_REPORT){                                                /* without the lock: a list may be on its way */
  if(a->scalarInputCount<3)return r;
  (void)ios6leo_gl_report(proc_selfpid(),(uint32_t)a->scalarInput[0],(uint32_t)a->scalarInput[1],(uint32_t)a->scalarInput[2]);
  return kIOReturnSuccess;
 }
 if(selector==HD2GL_CALL_LOG){                                                   /* a line of the engine: at most 160 characters, 400 lines in a boot */
  static uint32_t lines;char s[161];uint32_t n=a->structureInputSize;
  if(!a->structureInput||a->structureInputDescriptor||!n)return r;
  if(n>160U)n=160U;
  if(n>6U&&!strncmp((const char *)a->structureInput,"frame ",6)){                 /* figures of the engine: kept for "gpu opt", not printed */
   IOLockLock(glLock);
   bcopy(a->structureInput,glFrame,n);glFrame[n]=0;
   for(uint32_t i=0;glFrame[i];i++)if(glFrame[i]<32||glFrame[i]>126)glFrame[i]=' ';
   IOLockUnlock(glLock);
   return kIOReturnSuccess;
  }
  if(lines>=400U)return kIOReturnNoResources;
  lines++;
  bcopy(a->structureInput,s,n);s[n]=0;
  for(uint32_t i=0;s[i];i++)if(s[i]<32||s[i]>126)s[i]=' ';
  IOLog("hd2gl: %s\n",s);
  return kIOReturnSuccess;
 }
 IOLockLock(glLock);
 switch(selector){
 case HD2GL_CALL_INFO:
  if(a->scalarOutputCount<2)break;
  a->scalarOutput[0]=HD2GL_INTERFACE;a->scalarOutput[1]=glDead?0:1;
  if(a->scalarOutputCount>=3){a->scalarOutput[2]=HD2GL_MAX_SURFACES;a->scalarOutputCount=3;}else a->scalarOutputCount=2;       /* an engine that does not ask sends 64 at most */
  r=kIOReturnSuccess;break;
 case HD2GL_CALL_NEW:{
  if(a->scalarInputCount<1||a->scalarOutputCount<2||!a->scalarInput[0]||a->scalarInput[0]>16U*1024U*1024U)break;
  uint32_t bytes=((uint32_t)a->scalarInput[0]+4095U)&~4095U,i;Buffer *b=0;
  for(i=0;i<HD2GL_MAX_BUFFERS&&!b;i++)if(!buffer[i].id)b=&buffer[i];
  r=kIOReturnNoMemory;
  for(i=0;b&&bytes<=HD2GL_MAX_BUFFER_BYTES-glBufferBytes&&i<5U&&vm_page_free_count<(bytes>>12)+KEEP_FREE_PAGES;i++){(void)thread_wakeup_prim((event_t)&vm_page_free_wanted,FALSE,THREAD_AWAKENED);IOSleep(10);}
  glNoBuffer++;                                                                 /* taken back below */
  if(!b||bytes>HD2GL_MAX_BUFFER_BYTES-glBufferBytes||vm_page_free_count<(bytes>>12)+KEEP_FREE_PAGES)break;
  b->m=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryKernelUserShared,bytes,4096);
  if(!b->m)break;
  bzero(b->m->getBytesNoCopy(),bytes);                                          /* nobody else's old pixels */
  b->map=b->m->createMappingInTask(owner,0,kIOMapAnywhere|kIOMapCopybackCache,0,bytes);
  if(!b->map){b->m->release();bzero(b,sizeof(*b));break;}
  if(!++glNextBuffer)++glNextBuffer;
  b->page=(uint32_t *)IOMalloc((bytes>>12)*4U);                                 /* wired: the pages stay the same. Without the table they are looked up each time */
  for(i=0;b->page&&i<bytes>>12;i++){
   IOByteCount n=0;uint64_t pa=b->m->getPhysicalSegment(i<<12,&n,kIOMemoryMapperNone);
   if(!pa||pa>>32||(pa&4095U)||n<4096U){IOFree(b->page,(bytes>>12)*4U);b->page=0;}else b->page[i]=(uint32_t)pa;
  }
  b->id=glNextBuffer;b->bytes=bytes;glBufferBytes+=bytes;glNoBuffer--;
  a->scalarOutput[0]=b->id;a->scalarOutput[1]=b->map->getAddress();a->scalarOutputCount=2;r=kIOReturnSuccess;break;}
 case HD2GL_CALL_FREE:
  if(a->scalarInputCount<1||!a->scalarInput[0])break;
  r=kIOReturnNotFound;
  for(uint32_t i=0;i<HD2GL_MAX_BUFFERS;i++)if(buffer[i].id==a->scalarInput[0]){forget(&buffer[i]);r=kIOReturnSuccess;break;}
  break;
 case HD2GL_CALL_DRAW:{
  uint32_t bytes=0,detail=0;
  if(a->scalarOutputCount<2)break;
  r=copyIn(a,&bytes);
  if(r!=kIOReturnSuccess)break;
  a->scalarOutput[0]=(uint64_t)draw(bytes,&detail);a->scalarOutput[1]=detail;a->scalarOutputCount=2;break;}
 default:r=kIOReturnUnsupported;
 }
 const char *why=glWhy;uint32_t at=glWhyAt;glWhy=0;
 IOLockUnlock(glLock);
 if(why)ios6leo_gl_failed(why,at);
 return r;
}
extern "C" int ios6leo_gl_ready(void){return glOffered&&!glDead;}

/* At start-up, while memory still lies together. Without leo_gl nothing is taken and nothing published. */
void ios6leo_register_gl(IOService *platform)
{
 int mode=gl_mode(),gpu=0;(void)PE_parse_boot_argn("leo_gpu",&gpu,sizeof(gpu));
 if((mode!=1&&mode!=2)||gpu!=1)return;
 glLock=IOLockAlloc();glIdleCall=thread_call_allocate(gl_idle,0);
 glList=(uint32_t *)IOMallocAligned(HD2GL_MAX_BYTES,4096);glFast=(uint8_t *)IOMallocAligned(FAST_CMD+FAST_VTX,4096);
 if(!glLock||!glIdleCall||!glList||!gl_memory(&glTable,TABLE_BYTES,true)||!gl_memory(&glControl,4096,true)||
    !gl_memory(&glCommands,HD2GL_CMD_BYTES,false)||!gl_memory(&glVertices,HD2GL_VTX_BYTES,false)){
  IOLog("IOS6LEO GL no memory, not offered\n");return;
 }
 struct hd2gl_space s=gl_space();
 if(!gl_pages(&s,HD2GL_CMD_VA,glCommands.m,HD2GL_CMD_BYTES,HD2GL_READ)||!gl_pages(&s,HD2GL_VTX_VA,glVertices.m,HD2GL_VTX_BYTES,HD2GL_READ)){
  IOLog("IOS6LEO GL cannot map its own memory, not offered\n");return;
 }
 IOS6LeoGLDriver *d=new IOS6LeoGLDriver;
 if(!d)return;
 if(!d->init()||!d->attach(platform)){d->release();return;}
 if(!d->start(platform)){d->detach(platform);d->release();return;}
 d->registerService();glOffered=true;
 IOLog("IOS6LEO GL offered to backboardd%s\n",mode==2?" and hd2gltest":"");
}
#endif
