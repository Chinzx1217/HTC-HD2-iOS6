"""apply2.py (in place of apply.py, after gpu-surfaces) [write [my-lock] | undo [my-lock] | out DIR]   GPU timing ("gpu time") and four trial switches ("gpu opt N") into the kernel tree.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Places are found by their text, so other changes to the same files do not matter. A file with an original in gpu-gl\\kernel is changed there too
(if that folder is there); the serial file is changed in usb-serial (kbuild.ps1 copies it into the tree).

gpu time      only this command; refused while iOS draws with the GPU. Clock question to the modem: read only.
gpu opt       state, and what the GL lists cost since the last time it was asked
gpu opt N     N = sum of: 1 one cache flush in place of 12, 2 wait after a draw only where programs or numbers change,
              4 cache work only for the used part, 8 leave out what a later opaque command covers, 16 clear only the used part of the page table. 0 = all off, also after every start.
fps async 1   show a picture while the next one is drawn; fps async 0 = as before, also after every start.
fps           also: average and longest time between pictures since last asked, and what showing one costs, part by part."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
K = W + r'\gpu-gl\kernel' + '\\'
PMC, PMH, GPU, DRV, SER = A + 'hd2gl_pm4.inc', A + 'hd2gl_pm4.h', A + 'IOS6LeoGPU.cpp', A + 'IOS6LeoGLDriver.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
ABI, DIS = A + 'hd2gl_abi.h', A + 'IOS7LeoDisplay.cpp'
ORIGINAL = {ABI: W + r'\gpu-gl\include\hd2gl_abi.h', PMC: K + 'hd2gl_pm4.c', PMH: K + 'hd2gl_pm4.h', DRV: K + 'IOS6LeoGLDriver.cpp'}
NEW = [(A + 'IOS6LeoGPUSpeed.h', os.path.dirname(os.path.abspath(__file__)) + r'\src\IOS6LeoGPUSpeed.h')]

EDITS = [
    # ---- the builder ----
    (PMH, '/* registers that never change, once after the ring starts */\n',
     '''/* Trials, all off after every start; the serial command "gpu opt" sets them. A list is built with one value from its beginning to its end */
enum { HD2GL_TRY_FLUSH = 1, HD2GL_TRY_IDLE = 2, HD2GL_TRY_CACHE = 4, HD2GL_TRY_HIDDEN = 8, HD2GL_TRY_TABLE = 16, HD2GL_TRY_ALL = 31 };
extern volatile uint32_t hd2gl_try;
/* registers that never change, once after the ring starts */
'''),
    (PMC, 'struct out { uint32_t *w, n, max, program, bgra, vertices; };                 /* program, bgra: what is loaded now; ~0 = nothing */\n',
     'struct out { uint32_t *w, n, max, program, bgra, vertices, trial; };          /* program, bgra: what is loaded now; ~0 = nothing */\n'
     'volatile uint32_t hd2gl_try;\n'),
    (PMC, 'static void flush(struct out *o) { unsigned i; for (i = 0; i < 12; i++) {',
     'static void flush(struct out *o) { unsigned i, n = o->trial & HD2GL_TRY_FLUSH ? 1 : 12; for (i = 0; i < n; i++) {'),
    (PMC, 'put(o, count << 16 | 2u << 6 | shape);\n\tidle(o);\n',
     'put(o, count << 16 | 2u << 6 | shape);\n\tif (!(o->trial & HD2GL_TRY_IDLE)) idle(o);\n'),
    (PMC, '\tif (hd2gl_pixel_code(&ps, which)) { o->n = o->max + 1; return; }        /* cannot be: hd2gl_pm4_can has asked before */\n',
     '\tif (hd2gl_pixel_code(&ps, which)) { o->n = o->max + 1; return; }        /* cannot be: hd2gl_pm4_can has asked before */\n'
     '\tif (o->trial & HD2GL_TRY_IDLE) idle(o);                         /* a draw may still run the program that is replaced here */\n'),
    (PMC, '\t\tv[4u * i + k] = ((const word *) (const void *) l->argument[c->argument + column])[line];\n\t}\n',
     '\t\tv[4u * i + k] = ((const word *) (const void *) l->argument[c->argument + column])[line];\n\t}\n'
     '\tif (o->trial & HD2GL_TRY_IDLE) idle(o);\n'),
    (PMC, '\tuint32_t v[4];\n\tprogram(o, HD2GL_P_COLOR, t->bgra);\n',
     '\tuint32_t v[4];\n\tif (o->trial & HD2GL_TRY_IDLE) idle(o);                         /* everything is drawn before it is copied out */\n'
     '\tprogram(o, HD2GL_P_COLOR, t->bgra);\n'),
    (PMC, 'int hd2gl_pm4_can(const struct hd2gl_view *l)\n',
     '''/* Is nothing left of what was in the strip before this command? */
static int covers(const struct hd2gl_view *l, const struct hd2gl_command *c, const struct strip *t)
{
	return (c->op == HD2GL_CLEAR || paints_all(l, c)) && !c->x && c->w == t->s->width && c->y <= t->y && (uint32_t) c->y + c->h >= t->y + t->h;
}

int hd2gl_pm4_can(const struct hd2gl_view *l)
'''),
    (PMC, '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = vertexAddress;\n',
     '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = vertexAddress; o.trial = hd2gl_try;\n'),
    (PMC, '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = 0;\n\tpkt0(',
     '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = o.trial = 0;\n\tpkt0('),
    (PMC, '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = 0;\n\tpkt3(',
     '\to.w = cmd; o.n = 0; o.max = max; o.program = o.bgra = ~0u; o.vertices = o.trial = 0;\n\tpkt3('),
    (PMC, '\t\t\tuint32_t nr = before, whole = 0;\n', '\t\t\tuint32_t nr = before, whole = 0, from = i;\n'),
    (PMC, '\t\t\tfor (k = i; k < j && !whole; k++) {                       /* does the first command here paint all of the strip? */\n',
     '''			if (o.trial & HD2GL_TRY_HIDDEN) for (k = j; k-- > i;) if (covers(l, &l->command[k], &t)) { from = k; break; }
			for (k = i; k < from; k++) nr += l->command[k].op == HD2GL_CLEAR;       /* their corners are left out as well */
			for (k = from; k < j && !whole; k++) {                    /* does the first command here paint all of the strip? */
'''),
    (PMC, '\t\t\t\twhole = (c->op == HD2GL_CLEAR || paints_all(l, c)) && !c->x && c->w == s->width && c->y <= t.y && (uint32_t) c->y + c->h >= t.y + t.h;\n',
     '\t\t\t\twhole = (uint32_t) covers(l, c, &t);\n'),
    (PMC, '\t\t\tfor (k = i; k < j; k++) {\n', '\t\t\tfor (k = from; k < j; k++) {\n'),
    # ---- the serial test ----
    (GPU, '/* true = off. false = not idle, left powered. */\n', '#include "IOS6LeoGPUSpeed.h"\n/* true = off. false = not idle, left powered. */\n'),
    (GPU, '5 = also textured, 6 = 5 and on the screen.\n', '5 = also textured, 6 = 5 and on the screen, 7 = times.\n'),
    (GPU, ' if(!r&&stage>=4){step(6,', ' if(!r&&stage==7){step(6,"times");r=speed_test();}\n if(!r&&stage>=4&&stage<7){step(6,'),
    (GPU, ' if(!r&&stage>=6){ /* the GPU is off again', ' if(!r&&stage==6){ /* the GPU is off again'),
    # ---- the driver ----
    (DRV, 'struct GLHeld{uint32_t kind,id,bytes,va;bool written;IOMemoryDescriptor *m;};\n',
     '''struct GLHeld{uint32_t kind,id,bytes,va,from,end;bool written;IOMemoryDescriptor *m;};  /* from, end: the part a list uses, for the caches */
struct GLCost{uint64_t build,before,gpu,after,longest;uint32_t lists,commands,refused;};      /* times in ticks, since "gpu opt" was last asked */
static GLCost glCost;static char glFrame[161];                                /* the last line of the engine about its frames */
'''),
    (DRV, '/* ---- the GPU, on when needed */\n',
     '''/* Trial HD2GL_TRY_CACHE: which bytes of each piece does the list read or write? Otherwise all of it */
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
 if(value>(int)HD2GL_TRY_ALL){snprintf(text,size,"usage: gpu opt [0..31] (1 flushes, 2 waits, 4 caches, 8 hidden, 16 table)\\n");return -1;}
 if(glLock){IOLockLock(glLock);c=glCost;bzero(&glCost,sizeof(glCost));if(value>=0)hd2gl_try=(uint32_t)value;IOLockUnlock(glLock);}
 else if(value>=0)hd2gl_try=(uint32_t)value;
 snprintf(text,size,"gpu opt %u: until now %u lists, %u commands, %u refused; per list in us: build %u, caches before %u, GPU %u, caches after %u, longest list %u\\n",
  (unsigned)hd2gl_try,(unsigned)c.lists,(unsigned)c.commands,(unsigned)c.refused,(unsigned)gl_us(c.build,c.lists),(unsigned)gl_us(c.before,c.lists),
  (unsigned)gl_us(c.gpu,c.lists),(unsigned)gl_us(c.after,c.lists),(unsigned)gl_us(c.longest,c.lists?1U:0));
 if(glLock){
  IOLockLock(glLock);unsigned n=(unsigned)strlen(text);
  if(glFrame[0]&&n+sizeof(glFrame)+2U<size)snprintf(text+n,size-n,"%s\\n",glFrame);
  IOLockUnlock(glLock);
 }
 return 0;
}

/* ---- the GPU, on when needed */
'''),
    (DRV, ' uint32_t base[HD2GL_MAX_SURFACES],i,k,words=0;int r;\n glHeldCount=0;\n',
     ' uint32_t base[HD2GL_MAX_SURFACES],i,k,words=0;int r;bool part=(hd2gl_try&HD2GL_TRY_CACHE)!=0;\n uint64_t t0=mach_absolute_time(),t1,t2,t3,t4;\n glHeldCount=0;\n'),
    (DRV, ' if(r){drop();return r;}\n for(i=0;i<view.list->commands;i++){\n', ' if(r){glCost.refused++;drop();return r;}\n for(i=0;i<view.list->commands;i++){\n'),
    (DRV, '  for(k=0;k<glHeldCount;k++)(void)glHeld[k].m->performOperation(kIOMemoryIncoherentIOFlush,0,glHeld[k].bytes);\n  ios6leo_gpu_mmu_invalidate();\n',
     '  t1=mach_absolute_time();\n  gl_used(&view,part);\n  for(k=0;k<glHeldCount;k++)gl_cache(&glHeld[k],part);\n  t2=mach_absolute_time();\n  ios6leo_gpu_mmu_invalidate();\n'),
    (DRV, '  /* the CPU may have read ahead while the GPU was drawing */\n'
          '  for(k=0;k<glHeldCount;k++)if(glHeld[k].written)(void)glHeld[k].m->performOperation(kIOMemoryIncoherentIOFlush,0,glHeld[k].bytes);\n',
     '  t3=mach_absolute_time();\n  /* the CPU may have read ahead while the GPU was drawing */\n'
     '  for(k=0;k<glHeldCount;k++)if(glHeld[k].written)gl_cache(&glHeld[k],part);\n'
     '  t4=mach_absolute_time();glCost.lists++;glCost.commands+=view.list->commands;\n'
     '  glCost.build+=t1-t0;glCost.before+=t2-t1;glCost.gpu+=t3-t2;glCost.after+=t4-t3;if(t4-t0>glCost.longest)glCost.longest=t4-t0;\n'),
    (DRV, '  if(n>160U)n=160U;\n  if(lines>=400U)return kIOReturnNoResources;\n',
     '''  if(n>160U)n=160U;
  if(n>6U&&!strncmp((const char *)a->structureInput,"frame ",6)){                 /* figures of the engine: kept for "gpu opt", not printed */
   IOLockLock(glLock);
   bcopy(a->structureInput,glFrame,n);glFrame[n]=0;
   for(uint32_t i=0;glFrame[i];i++)if(glFrame[i]<32||glFrame[i]>126)glFrame[i]=' ';
   IOLockUnlock(glLock);
   return kIOReturnSuccess;
  }
  if(lines>=400U)return kIOReturnNoResources;
'''),
    (DRV, 'a->scalarOutput[1]=glDead?0:1;a->scalarOutputCount=2;r=kIOReturnSuccess;break;\n case HD2GL_CALL_NEW:',
     'a->scalarOutput[1]=glDead?0:1;\n  if(a->scalarOutputCount>=3){a->scalarOutput[2]=HD2GL_MAX_SURFACES;a->scalarOutputCount=3;}else a->scalarOutputCount=2;       /* an engine that does not ask sends 64 at most */\n  r=kIOReturnSuccess;break;\n case HD2GL_CALL_NEW:'),
    (ABI, '#define HD2GL_MAX_SURFACES 64u\n',
     '#ifdef KERNEL\n#define HD2GL_MAX_SURFACES 128u           /* the engine asks how many (HD2GL_CALL_INFO); older kernels take 64 */\n#else\n#define HD2GL_MAX_SURFACES 64u\n#endif\n'),
    (PMC, '\tfor (i = (HD2GL_SURFACE_VA - HD2GL_VA_BASE) >> 12; i < HD2GL_VA_PAGES; i++) s->pte[i] = 0;\n',
     '''	uint32_t end = hd2gl_try & HD2GL_TRY_TABLE ? (s->next - HD2GL_VA_BASE) >> 12 : HD2GL_VA_PAGES;      /* behind next nothing was put in */
	for (i = (HD2GL_SURFACE_VA - HD2GL_VA_BASE) >> 12; i < end; i++) s->pte[i] = 0;
'''),
    # ---- the display ----
    (DIS, 'static uint32_t fpsStats[16];static uint64_t fpsLastSubmitAbs;static uint32_t fpsSyncFrames;\n',
     'static uint32_t fpsStats[16];static uint64_t fpsLastSubmitAbs;static uint32_t fpsSyncFrames;\n'
     'static uint32_t fpsWindow[4];                    /* since last asked: intervals up to 250 ms: number, sum, longest (us); longer pauses */\n'
     'static bool asyncWorker;                         /* there is a worker; it stays */\n'),
    (DIS, '            ++fpsStats[us<=18000U?2:us<=25000U?3:us<=35000U?4:us<=50000U?5:6];\n',
     '            ++fpsStats[us<=18000U?2:us<=25000U?3:us<=35000U?4:us<=50000U?5:6];\n'
     '            if(us>250000U)++fpsWindow[3];\n'
     '            else{++fpsWindow[0];fpsWindow[1]+=us;if(us>fpsWindow[2])fpsWindow[2]=us;}\n'),
    (DIS, '    thread_deallocate(thread);\n    asyncEnabled=true;\n', '    thread_deallocate(thread);\n    asyncWorker=true;asyncEnabled=true;\n'),
    (DIS, '/* Called synchronously by the serialized PE worker after its last source\n',
     '''/* Serial command "fps async 0|1", on the serial thread only; what was set lasts until the next start. A change waits until no picture is on
 * its way: with presentationLock held nobody else hands one over, and the worker always ends (its waits for PPP and DMA have limits).
 * Pictures are copied to staging before SwapEnd returns, so their surfaces are free. If showing fails once in the worker, the next
 * picture takes the synchronous path until one worked there (asyncDegraded). 0 = done */
extern "C" int ios6leo_async_present(int on)
{
    if(!presentationLock||!primaryLock||leoWidth!=320U)return -1;
    if(on&&!asyncWorker){
        if(!asyncLock)asyncLock=IOLockAlloc();
        thread_t thread=THREAD_NULL;
        if(!asyncLock||kernel_thread_start_priority(ios7lab_async_present_thread,0,81,&thread)!=KERN_SUCCESS)return -2;
        thread_deallocate(thread);
        asyncWorker=true;
    }
    if(!asyncWorker)return 0;
    IOLockLock(presentationLock);
    IOLockLock(asyncLock);
    while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);
    asyncDegraded=false;
    IOLockUnlock(asyncLock);
    asyncEnabled=on!=0;
    IOLockUnlock(presentationLock);
    return 0;
}
extern "C" void ios6leo_fps_window(uint32_t out[4])
{
    if(!presentationLock){for(unsigned i=0;i<4;i++)out[i]=0;return;}
    IOLockLock(presentationLock);
    for(unsigned i=0;i<4;i++){out[i]=fpsWindow[i];fpsWindow[i]=0;}
    IOLockUnlock(presentationLock);
}

/* Called synchronously by the serialized PE worker after its last source
'''),
    # ---- the serial commands ----
    (SER, 'void ios6leo_fps_stats(uint32_t out[16]);\n', 'void ios6leo_fps_stats(uint32_t out[16]);\nvoid ios6leo_fps_window(uint32_t out[4]);\nint ios6leo_async_present(int on);\n'),
    (SER, '#include "IOS6LeoRamTest.h"\n', '#include "IOS6LeoRamTest.h"\n#include "../../../../../pexpert/arm/leo_frame_profile.h"\n'),
    (SER, '  uint32_t a[16],b[16];ios6leo_fps_stats(a);IOSleep(1000);ios6leo_fps_stats(b);\n',
     '''  const char *mode;
  if(word(rest,"async",&mode)){while(*mode==' ')mode++;
   if(*mode=='0'||*mode=='1')usb_printf("fps async %c result=%d\\n",*mode,ios6leo_async_present(*mode=='1'));
   else usb_printf("usage: fps async 0|1\\n");
  }
  uint32_t a[16],b[16],w[4];LeoFrameProfile p,q;
  bzero(&p,sizeof(p));p.version=1;q=p;
  ios6leo_frame_profile_observe(&p);ios6leo_fps_stats(a);IOSleep(1000);ios6leo_fps_stats(b);ios6leo_frame_profile_observe(&q);ios6leo_fps_window(w);
  uint32_t n=q.samples-p.samples,us[7];
  for(unsigned i=0;i<7;i++)us[i]=n?(uint32_t)((q.sum_ns[i]-p.sum_ns[i])/n/1000ULL):0;
  usb_printf("frames since last asked: %u, average %u us, longest %u us, pauses %u\\n",w[0],w[0]?w[1]/w[0]:0,w[2],w[3]);
  usb_printf("showing one, average of the last second (%u): copy %u, cache %u, scaler %u, ",n,us[0],us[1],us[2]);
  usb_printf("copy out %u, wait before %u, wait for the panel %u, together %u us\\n",us[3],us[4],us[5],us[6]);
'''),
    (SER, 'int ios6leo_gpu_run(int stage,int keepRail);\n', 'int ios6leo_gpu_run(int stage,int keepRail);\nint ios6leo_gpu_opt(int value,char *text,unsigned size);\n'),
    (SER, 'word(rest,"show",&more)?6:3;', 'word(rest,"show",&more)?6:word(rest,"time",&more)?7:3;'),
    (SER, '   usb_printf("gpu ios result=%d\\n",r);\n  }else if((*rest==\'s\'&&stage!=6)',
     '''   usb_printf("gpu ios result=%d\\n",r);
  }else if(word(rest,"opt",&more)&&!gpuBusy){    /* trial switches and what the GL lists cost */
   char text[640];while(*more==' ')more++;
   int r=ios6leo_gpu_opt(*more>='0'&&*more<='9'?(int)(parse_number(&more)&0xffffU):-1,text,sizeof(text));
   for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
   usb_printf("gpu opt result=%d\\n",r);
  }else if((*rest=='s'&&stage!=6)'''),
    (SER, 'usage: gpu [id|ring|rect|tex|show] [keep] | gpu s |', 'usage: gpu [id|ring|rect|tex|show|time] [keep] | gpu s | gpu opt [0-31] |'),
]


def load(p):
    with open(p, encoding='utf-8', newline='') as f:
        return f.read()


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    places = [(f, a, b) for f, a, b in EDITS]
    places += [(ORIGINAL[f], a, b) for f, a, b in EDITS if f in ORIGINAL and os.path.exists(ORIGINAL[f])]
    text, done = {}, set()
    for f, a, b in places:
        if f not in text:
            text[f] = load(f)
        for end in ('\r\n', '\n'):                 # some files have both kinds of line ends
            if text[f].count(a.replace('\n', end)) + text[f].count(b.replace('\n', end)):
                break
        a, b = a.replace('\n', end), b.replace('\n', end)
        there = text[f].count(b) == 1
        if mode == 'undo':
            if not there:
                sys.exit('NOTHING WRITTEN: %s has no %r' % (f, b[:70]))
            text[f] = text[f].replace(b, a)
            continue
        if there:
            done.add(True)
            continue
        if text[f].count(a) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(a), f, a[:70]))
        text[f] = text[f].replace(a, b)
        done.add(False)
    if len(done) == 2:
        sys.exit('NOTHING WRITTEN: half of it is there already')
    print('%d files, %d places; %s' % (len(text), len(places), 'applied already' if done == {True} else 'all places found'))
    if mode == 'check' or (mode == 'write' and done == {True}):
        return
    if mode == 'out':
        os.makedirs(sys.argv[2], exist_ok=True)
        for f in text:
            if not f.startswith(W + '\\gpu-gl\\'):
                with open(os.path.join(sys.argv[2], os.path.basename(f)), 'w', encoding='utf-8', newline='') as o:
                    o.write(text[f])
        for f, src in NEW:
            with open(os.path.join(sys.argv[2], os.path.basename(f)), 'w', encoding='utf-8', newline='') as o:
                o.write(load(src))
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f in text:
        with open(f, 'w', encoding='utf-8', newline='') as o:
            o.write(text[f])
    for f, src in NEW:
        if mode == 'undo':
            if os.path.exists(f):
                os.remove(f)
        else:
            with open(f, 'w', encoding='utf-8', newline='') as o:
                o.write(load(src))
    print('WRITTEN' if mode == 'write' else 'UNDONE')


main()
