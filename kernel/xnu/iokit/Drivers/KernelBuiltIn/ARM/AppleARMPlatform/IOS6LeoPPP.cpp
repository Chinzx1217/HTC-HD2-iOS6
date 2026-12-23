#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <pexpert/pexpert.h>
#include <mach/vm_param.h>
#include <machine/machine_routines.h>
#include "../../../../../pexpert/arm/leo_mdp_ppp.h"
extern "C" {
void clean_dcache_region(vm_offset_t,unsigned int);
extern uint64_t sane_size;
extern unsigned int vm_page_free_count,vm_page_free_reserved,vm_page_free_target;
}
/* Both descriptors retained for boot lifetime, even after a timeout. PPP
 * never owns caller memory or the original fatal framebuffer. Two BGRA8888
 * outputs alternate; a successful frame never reuses the current scanout. */
static IOBufferMemoryDescriptor *stage,*scratch[2];
static uint8_t *stageVA,*scratchVA[2];
static uint32_t stagePA,scratchPA[2];
static unsigned nextOutput,lastOutput;
static uint64_t lastTiming[3];
static LeoPPPState state;
static bool attempted,validated,buffersAttempted;
static uint32_t notes;
/* FIR table written once, then only verified (boot-arg leo_ppp_fir_once=0:
 * written on every frame as before). */
static uint32_t firValid;static int firOnce=-1;
static bool allocate_dma(IOBufferMemoryDescriptor **memory,uint8_t **va,uint32_t *pa,uint32_t size,bool uncached)
{
 IOOptionBits options=kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone;
 if(uncached)options|=kIOMapInhibitCache;
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(options,size,4096);
 if(!m){IOLog("IOS6LEO PPP DMA allocation failed bytes=%u uncached=%u\n",size,uncached?1:0);return false;}
 IOByteCount length=0;uint64_t physical=m->getPhysicalSegment(0,&length,kIOMemoryMapperNone);
 uint8_t *address=(uint8_t *)m->getBytesNoCopy();
 if(!address||!length||length>size||physical<0x20000000ULL||physical>0x2e700000ULL-size||(physical&4095U)) {IOLog("IOS6LEO PPP DMA segment rejected bytes=%u uncached=%u pa=%llx length=%llu va=%x\n",size,uncached?1:0,(unsigned long long)physical,(unsigned long long)length,(unsigned int)(uintptr_t)address);m->release();return false;}
 /* getPhysicalSegment stops at each IOPL (1MiB here), even for a
  * physically contiguous allocation. Validate the entire chain; never infer
  * contiguity from allocation flags or the first physical address alone. */
 uint32_t covered=(uint32_t)length,segments=1;
 while(covered<size && segments<=size/4096U){
  IOByteCount nextLength=0;
  uint64_t nextPhysical=m->getPhysicalSegment(covered,&nextLength,kIOMemoryMapperNone);
  if(!nextLength||nextLength>size-covered||nextPhysical!=physical+covered){
   IOLog("IOS6LEO PPP DMA noncontiguous/rejected segment offset=%u pa=%llx length=%llu\n",covered,(unsigned long long)nextPhysical,(unsigned long long)nextLength);m->release();return false;
  }
  covered+=(uint32_t)nextLength;++segments;
 }
 if(covered!=size){m->release();return false;}
 /* Explicitly remove stale allocation-cache lines before any PPP DMA.
  * Source is cleaned to PoC again after each CPU write. */
 flush_dcache((vm_offset_t)address,size,0);
 *memory=m;*va=address;*pa=(uint32_t)physical;return true;
}
/* Reserve before publishing the display: late userspace allocation may no
 * longer find a1.5MB contiguous run. Serialized initialization only; later
 * present calls reuse these boot-retained buffers without allocating. */
extern "C" int ios6leo_ppp_prepare(void)
{
 if(stage&&scratch[0]&&scratch[1])return 1;
 if(buffersAttempted||state.quarantined)return 0;
 buffersAttempted=true;
 int enabled=1;(void)PE_parse_boot_argn("leo_ppp",&enabled,sizeof(enabled));
 if(!enabled){state.quarantined=1;IOLog("IOS6LEO PPP disabled by leo_ppp=0; CPU scanout retained\n");return 0;}
 uint64_t reserve=(sane_size>>14)+(uint64_t)vm_page_free_reserved+vm_page_free_target;
 if((uint64_t)vm_page_free_count<reserve+(614400+2*1536000+12287)/4096||!allocate_dma(&stage,&stageVA,&stagePA,614400,false)||!allocate_dma(&scratch[0],&scratchVA[0],&scratchPA[0],1536000,true)||!allocate_dma(&scratch[1],&scratchVA[1],&scratchPA[1],1536000,true)){
  state.quarantined=1;IOLog("IOS6LEO PPP unavailable contiguous DMA memory; CPU fallback\n");return 0;
 }
 IOLog("IOS6LEO PPP BGRA8888 buffers reserved before display publication stage=%x outputs=%x,%x\n",stagePA,scratchPA[0],scratchPA[1]);
 return 1;
}
static void ppp_pause(void *){IOSleep(1);}
extern "C" void ios6leo_display_pause(void){if(ml_get_interrupts_enabled())IOSleep(1);}
extern "C" void ios6leo_ppp_last_timing(uint64_t *t){if(t)for(unsigned i=0;i<3;i++)t[i]=lastTiming[i];}
extern "C" uint32_t ios6leo_ppp_scanout_address(const uint8_t *p){return validated&&!state.quarantined&&!state.pending&&state.completed&&p==scratchVA[lastOutput]?scratchPA[lastOutput]:0;}
extern "C" void ios6leo_ppp_snapshot(LeoPPPState *out)
{
 if(!out)return;
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);*out=state;ml_set_interrupts_enabled(enabled);
}
static bool color_test(const LeoPPPIO *io,uint32_t format)
{
 uint32_t expected[256];
 for(unsigned i=0;i<256;i++){
  uint8_t r=(uint8_t)(i*37U),g=(uint8_t)(i*73U+19U),b=(uint8_t)(i*17U+3U),a=(uint8_t)(i*29U+7U);
  stageVA[i*4]=format==0x42475241U?b:r;stageVA[i*4+1]=g;stageVA[i*4+2]=format==0x42475241U?r:b;stageVA[i*4+3]=a;
  expected[i]=((uint32_t)a<<24)|((uint32_t)r<<16)|((uint32_t)g<<8)|b;
 }
 memset(scratchVA[0],0xa5,1024);clean_dcache_region((vm_offset_t)stageVA,1024);io->fence(io->context);
 LeoPPPJob job;
 if(!leo_ppp_job(&job,stagePA,614400,scratchPA[0],1536000,16,16,16,16,format)||!leo_ppp_run(&state,io,&job))return false;
 volatile uint32_t *out=(volatile uint32_t *)scratchVA[0];
 for(unsigned i=0;i<256;i++)if(out[i]!=expected[i])return false;
 return true;
}
/* Asynchronous present, caller side: the only writer of the staging buffer
 * while no present is running. Returns the staging buffer, or 0 when the
 * frame must take the synchronous path (first frame/self-test, quarantine,
 * a timed-out PPP that may still read staging, other geometry). */
extern "C" const uint8_t *ios6leo_ppp_stage_copy(const uint8_t *pixels,uint32_t bytes,uint32_t row,uint32_t format,uint32_t width,uint32_t height)
{
 if(!attempted||!validated||state.quarantined||state.pending||!stageVA)return 0;
 if(!pixels||width!=320||height!=480||row<1280||row>16384||(row&3U)||(uint64_t)479*row+1280>bytes||!(format==0x42475241U||format==0x52474241U))return 0;
 if(row==1280)memcpy(stageVA,pixels,614400);
 else for(unsigned y=0;y<480;y++)memcpy(stageVA+y*1280,pixels+(uint64_t)y*row,1280);
 return stageVA;
}
extern "C" int ios6leo_ppp_blit(const uint8_t *pixels,uint32_t bytes,uint32_t row,uint32_t format,uint32_t width,uint32_t height,const LeoPPPIO *io,const uint8_t **output)
{
 for(unsigned i=0;i<3;i++)lastTiming[i]=0;
 if(!pixels||!output||!io||width!=320||height!=480||row<1280||row>16384||(row&3U)||(uint64_t)479*row+1280>bytes||!(format==0x42475241U||format==0x52474241U))return 0;
 if(!ml_get_interrupts_enabled())return 0;
 if(firOnce<0){int once=1;(void)PE_parse_boot_argn("leo_ppp_fir_once",&once,sizeof(once));firOnce=once?1:0;}
 LeoPPPIO effective=*io;effective.pause=ppp_pause;effective.fir_valid=firOnce?&firValid:0;io=&effective;
 /* Do not touch staging while a timed-out PPP may still read it. Only a
  * validated running instance can retire that job after its actual DONE. */
 if(state.quarantined&&(!validated||!leo_ppp_retire_late(&state,io)))return 0;
 if(!attempted){
  attempted=true;
  if(!ios6leo_ppp_prepare())return 0;
  validated=color_test(io,0x42475241U)&&color_test(io,0x52474241U);
  if(!validated){state.quarantined=1;IOLog("IOS6LEO PPP full-channel BGRA8888 self-test failed/pending=%u; buffers quarantined CPU fallback\n",state.pending);return 0;}
  IOLog("IOS6LEO PPP real BGRA/RGBA full-channel BGRA8888 self-test passed; stage=%x scratch=%x; dedicated MDP31 buffers\n",stagePA,scratchPA[0]);
 }
 if(!validated||!io->alive(io->context))return 0;
 uint64_t t0=io->now_ns(io->context);
 /* Kernel-mapped contiguous canvas: preserve the same staging bytes while
  * avoiding one external memcpy call for every row. Padded rows stay bounded. */
 if(pixels==stageVA){/* already staged by ios6leo_ppp_stage_copy */}
 else if(row==1280)memcpy(stageVA,pixels,614400);
 else for(unsigned y=0;y<480;y++)memcpy(stageVA+y*1280,pixels+(uint64_t)y*row,1280);
 uint64_t t1=io->now_ns(io->context);
 clean_dcache_region((vm_offset_t)stageVA,614400);io->fence(io->context);
 uint64_t t2=io->now_ns(io->context);lastTiming[0]=t1-t0;lastTiming[1]=t2-t1;
 LeoPPPJob job;
 if(!leo_ppp_job(&job,stagePA,614400,scratchPA[nextOutput],1536000,320,480,480,800,format)||!leo_ppp_run(&state,io,&job)){
  lastTiming[2]=io->now_ns(io->context)-t2;state.quarantined=1;IOLog("IOS6LEO PPP failed/pending=%u; buffers retained, CPU fallback\n",state.pending);return 0;
 }
 lastTiming[2]=io->now_ns(io->context)-t2;lastOutput=nextOutput;nextOutput^=1U;
 *output=scratchVA[lastOutput];
 if(notes++<8)IOLog("IOS6LEO PPP completed final-frame BGRA/RGBA->BGRA8888 FIR320x480->480x800 count=%u real-DONE-bit0\n",state.completed);
 return 1;
}
#endif
