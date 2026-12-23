#if defined(BOARD_CONFIG_QSD8250_LEO)
/* Experimental local OS-port loader. The privately generated payload contains
 * the exact preserved modules and rebased imports, not a signature/TCC grant.
 * Root owns payload generation, final-link binding verification and wiring. */
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <sys/leo_photos_runtime_integrity.h>
#include <mach/kmod.h>
#include <vm/vm_map.h>
#include <vm/vm_kern.h>
#include <arm/pmap.h>
#include <libkern/OSAtomic.h>
/* The BSD export view hides this declaration behind MACH_KERNEL_PRIVATE.
 * Exact API from osfmk/vm/vm_map.h: size/offset arguments remain64-bit on ARM32.
 * Do not enable all Mach-private headers or permit an implicit declaration. */
extern kern_return_t vm_map_enter(vm_map_t,vm_map_offset_t *,vm_map_size_t,
 vm_map_offset_t,int,vm_object_t,vm_object_offset_t,boolean_t,vm_prot_t,
 vm_prot_t,vm_inherit_t);
extern int leo_photos_integrity_ready(void);
extern int leo_photos_initialize_manifest_authority(void);
#include "leo_photos_sandbox_payload.inc"

/* LEO_SB_NATIVE_BEGIN */
/* All native metadata below comes from the pinned donor and reviewed payload
 * manifest. These fixed ranges are also checked by the offline final link. */
struct leo_sb_expected {
 const char *name,*identifier,*version;
 uint32_t base,size,kmod_offset,start_offset,stop_offset,text_size;
};
static const struct leo_sb_expected leo_sb_expected[2]={
 {"Sandbox","com.apple.security.sandbox","1.0",0xf1000000U,45056U,0x9888U,0x75e9U,0x7631U,0x9000U},
 {"AppleMatch","com.apple.kext.Match","1.0.0d1",0xf1010000U,16384U,0x2014U,0x1f2dU,0x1f75U,0x2000U}
};
static volatile uint32_t leo_sb_state; /* 0=new,1=busy,2=started,3=failed; never retry */
static uint32_t leo_sb_u32(const uint8_t *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int leo_sb_extent(uint32_t offset,uint32_t length,uint32_t size)
{return offset<=size&&length<=size-offset;}
static int leo_sb_digest(const void *bytes,uint32_t size,const uint8_t expected[32])
{
 uint8_t digest[32];unsigned i,diff=0;int error;
 error=leo_photos_integrity_sha256(bytes,size,digest);if(error)return error;
 for(i=0;i<32;i++)diff|=digest[i]^expected[i];memset(digest,0,sizeof(digest));
 return diff?EACCES:0;
}
static int leo_sb_name_equal(const uint8_t *bytes,size_t bound,const char *expected)
{
 size_t length=strlen(expected);
 return length<bound&&!memcmp(bytes,expected,length)&&bytes[length]==0;
}
static int leo_sb_check_kmod(const struct leo_sb_module *m,const uint8_t *image,unsigned index)
{
 const struct leo_sb_expected *e=&leo_sb_expected[index];kmod_info_32_v1_t k;
 if(sizeof(k)!=168U||!leo_sb_extent(e->kmod_offset,sizeof(k),m->size))return EINVAL;
 memcpy(&k,image+e->kmod_offset,sizeof(k));
 if(k.next_addr||k.info_version!=1||k.id!=UINT32_MAX||k.reference_count!=-1||
    k.reference_list_addr||k.address!=e->base||k.size!=e->size||k.hdr_size||
    k.start_addr!=m->start||k.stop_addr!=m->stop||
    !leo_sb_name_equal(k.name,sizeof(k.name),e->identifier)||
    !leo_sb_name_equal(k.version,sizeof(k.version),e->version))return EINVAL;
 return 0;
}
static int leo_sb_check_mach(const struct leo_sb_module *m)
{
 uint32_t count,length,at,end,i,segments=0;
 if(m->size<28||leo_sb_u32(m->bytes)!=0xfeedfaceU||leo_sb_u32(m->bytes+4)!=12U||
    leo_sb_u32(m->bytes+12)!=11U)return EINVAL;
 count=leo_sb_u32(m->bytes+16);length=leo_sb_u32(m->bytes+20);
 if(!count||count>64U||length<count*8U||!leo_sb_extent(28,length,m->size))return EINVAL;
 at=28;end=28+length;
 for(i=0;i<count;i++){
  uint32_t command,size;
  if(!leo_sb_extent(at,8,end))return EINVAL;
  command=leo_sb_u32(m->bytes+at);size=leo_sb_u32(m->bytes+at+4);
  if(size<8U||(size&3U)||!leo_sb_extent(at,size,end))return EINVAL;
  if(command==1U){
   const uint8_t *p=m->bytes+at;const struct leo_sb_segment *s;
   const char *name;uint32_t sections,j,fo,fs;
   if(size<56U||segments>=3U)return EINVAL;
   sections=leo_sb_u32(p+48);
   if(sections>32U||size!=56U+sections*68U)return EINVAL;
   s=&m->segments[segments];name=segments==0?"__TEXT":segments==1?"__DATA":"__LINKEDIT";
   fo=leo_sb_u32(p+32);fs=leo_sb_u32(p+36);
   if(!leo_sb_name_equal(p+8,16,name)||
      leo_sb_u32(p+24)!=s->address||leo_sb_u32(p+28)!=s->size||
      fo!=s->address-m->base||fs>s->size||!leo_sb_extent(fo,fs,m->size)||
      leo_sb_u32(p+40)!=s->maxprot||leo_sb_u32(p+44)!=s->initprot)return EINVAL;
   for(j=0;j<sections;j++){
    const uint8_t *section=p+56+j*68;uint32_t va=leo_sb_u32(section+32),n=leo_sb_u32(section+36);
    uint32_t type=leo_sb_u32(section+56)&255U;
    if(va<s->address||!leo_sb_extent(va-s->address,n,s->size)||
       ((type==9U||type==10U)&&n))return EINVAL;
   }
   segments++;
  }
  at+=size;
 }
 return at==end&&segments==3U?0:EINVAL;
}
static int leo_sb_validate(unsigned index)
{
 const struct leo_sb_module *m=&leo_sb_generated_modules[index];
 const struct leo_sb_expected *e=&leo_sb_expected[index];unsigned j;uint32_t next=e->base;
 const uint8_t *bytes=index?leo_sb_bytes_1:leo_sb_bytes_0;
 const struct leo_sb_segment *segments=index?leo_sb_segments_1:leo_sb_segments_0;
 uint32_t actual_size=(uint32_t)(index?sizeof(leo_sb_bytes_1):sizeof(leo_sb_bytes_0));
 if(!m->name||strcmp(m->name,e->name)||m->bytes!=bytes||m->size!=e->size||m->size!=actual_size||
    m->base!=e->base||m->kmod!=e->base+e->kmod_offset||
    m->start!=e->base+e->start_offset||m->stop!=e->base+e->stop_offset||
    m->segments!=segments||m->segment_count!=3U||m->initializer_count||m->finalizer_count)return EINVAL;
 for(j=0;j<3;j++){
  const struct leo_sb_segment *s=&m->segments[j];uint32_t size=j?4096U:e->text_size,prot=j?3U:5U;
  if(s->address!=next||s->size!=size||s->initprot!=prot||s->maxprot!=prot||
     !leo_sb_extent(s->address-e->base,s->size,e->size))return EINVAL;
  next+=size;
 }
 if(next!=e->base+e->size||leo_sb_check_mach(m)||leo_sb_check_kmod(m,m->bytes,index))return EINVAL;
 return leo_sb_digest(m->bytes,m->size,leo_sb_generated_module_sha256[index]);
}
/* LEO_SB_INVOKE_BEGIN */
/* This is the only architectural machine-code boundary. The host lifecycle
 * harness substitutes it because preserved Thumb code cannot run on the host. */
typedef char leo_sb_native_kmod_layout[(sizeof(kmod_info_t)==168U&&
 __builtin_offsetof(kmod_info_t,start)==160U&&__builtin_offsetof(kmod_info_t,stop)==164U)?1:-1];
static kern_return_t leo_sb_invoke_start(const struct leo_sb_module *m)
{
 kmod_info_t *info=(kmod_info_t *)(uintptr_t)m->kmod;
 return info->start(info,0);
}
/* LEO_SB_INVOKE_END */
static int leo_sb_authority(void)
{
 return leo_photos_integrity_ready()==1&&leo_photos_initialize_manifest_authority()==0&&
        leo_sb_generated_bindings_match()==1;
}
int leo_photos_sandbox_start(void)
{
 unsigned i,j;int error=EACCES;
 if(!OSCompareAndSwap(0,1,&leo_sb_state))return EALREADY;
 if(!leo_sb_authority())goto fail;
 if(leo_sb_generated_module_count!=2U||
    sizeof(leo_sb_generated_modules)/sizeof(leo_sb_generated_modules[0])!=2U||
    sizeof(leo_sb_generated_module_sha256)!=64U||
    sizeof(leo_sb_generated_start_order)/sizeof(leo_sb_generated_start_order[0])!=2U||
    leo_sb_generated_start_order[0]!=1U||leo_sb_generated_start_order[1]!=0U){error=EINVAL;goto fail;}
 /* Verify BOTH complete source images before reserving any virtual memory. */
 for(i=0;i<2;i++)if((error=leo_sb_validate(i)))goto fail;
 for(i=0;i<2;i++){
  const struct leo_sb_module *m=&leo_sb_generated_modules[i];vm_map_offset_t address=m->base;
  error=vm_map_enter(kernel_map,&address,m->size,0,VM_FLAGS_FIXED,VM_OBJECT_NULL,0,FALSE,
                     VM_PROT_READ|VM_PROT_WRITE,VM_PROT_ALL,VM_INHERIT_NONE);
  if(error)goto fail;
  if(address!=m->base){error=EFAULT;goto fail;}
  error=vm_map_wire(kernel_map,address,address+m->size,VM_PROT_READ|VM_PROT_WRITE,FALSE);
  if(error)goto fail;
  memcpy((void *)(uintptr_t)address,m->bytes,m->size);
  error=leo_sb_digest((const void *)(uintptr_t)address,m->size,leo_sb_generated_module_sha256[i]);
  if(error)goto fail;
 }
 /* No module executes until every original segment has its exact current AND
  * maximum protections. Initial RW mappings never acquire executable PTEs. */
 for(i=0;i<2;i++){
  const struct leo_sb_module *m=&leo_sb_generated_modules[i];
  for(j=0;j<m->segment_count;j++){
   const struct leo_sb_segment *s=&m->segments[j];vm_map_offset_t begin=s->address,end=begin+s->size;
   error=vm_map_protect(kernel_map,begin,end,s->initprot,FALSE);if(error)goto fail;
   error=vm_map_protect(kernel_map,begin,end,s->maxprot,TRUE);if(error)goto fail;
  }
 }
 for(i=0;i<2;i++){
  const struct leo_sb_module *m=&leo_sb_generated_modules[i];
  flush_dcache((vm_offset_t)m->base,m->size,FALSE);
  invalidate_icache((vm_offset_t)m->base,m->size,FALSE);
 }
 for(i=0;i<2;i++){
  unsigned index=leo_sb_generated_start_order[i];const struct leo_sb_module *m=&leo_sb_generated_modules[index];
  if(!leo_sb_authority()){error=EACCES;goto fail;}
  if((error=leo_sb_check_kmod(m,(const uint8_t *)(uintptr_t)m->base,index)))goto fail;
  error=leo_sb_invoke_start(m);if(error)goto fail;
 }
 if(!leo_sb_authority()){error=EACCES;goto fail;}
 OSMemoryBarrier();leo_sb_state=2;return 0;
fail:
 /* Start can install permanent callbacks before reporting an error. Therefore
  * retain ALL mappings, wires and metadata, including partial allocations.
  * The root bootstrap must panic on nonzero; never unload/retry these pages. */
 OSMemoryBarrier();leo_sb_state=3;return error?error:EACCES;
}
/* LEO_SB_NATIVE_END */
#endif
