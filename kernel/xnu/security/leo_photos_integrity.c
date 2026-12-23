#if defined(BOARD_CONFIG_QSD8250_LEO)
/* Experimental UNWIRED runtime authority; no Apple CMS or TCC claim. */
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/proc_internal.h>
#include <sys/ucred.h>
#include <sys/kauth.h>
#include <sys/vnode.h>
#include <sys/vnode_internal.h>
#include <sys/ubc_internal.h>
#include <sys/codesign.h>
#include <sys/file_internal.h>
#include <sys/fcntl.h>
#include <sys/mman.h>
#include <sys/leo_photos_runtime_integrity.h>
#include <sys/leo_photos_cache_identity.h>
#include <kern/task.h>
#include <kern/kalloc.h>
#include <kern/zalloc.h>
#include <vm/vm_map.h>
#include <libkern/OSAtomic.h>
#include <security/mac.h>
#include <security/mac_policy.h>
#include <pexpert/pexpert.h>
#include "../iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoPhotoIntegrity.h"
#include "leo_photos_cache_identity.inc"
#include "leo_photos_cache_alt.inc"
extern unsigned int mac_vnode_enforce,mac_proc_enforce,mac_vm_enforce;
/* LEO_SHA256_BEGIN */
/* Private FIPS180-4 SHA256 compression; no nullable crypto-provider dispatch.
 * Verified against standard vectors, every padding boundary and full cache. */
struct leo_sha256 {uint32_t h[8];uint64_t bytes;unsigned used;unsigned char block[64];};
static uint32_t leo_ror(uint32_t x,unsigned n){return (x>>n)|(x<<(32U-n));}
static void leo_sha_block(struct leo_sha256 *s,const unsigned char *p)
{
 static const uint32_t k[64]={
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 uint32_t w[64],a,b,c,d,e,f,g,h,t1,t2;unsigned i;
 for(i=0;i<16;i++)w[i]=((uint32_t)p[4*i]<<24)|((uint32_t)p[4*i+1]<<16)|((uint32_t)p[4*i+2]<<8)|p[4*i+3];
 for(i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];
  w[i]=w[i-16]+(leo_ror(x,7)^leo_ror(x,18)^(x>>3))+w[i-7]+(leo_ror(y,17)^leo_ror(y,19)^(y>>10));}
 a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
 for(i=0;i<64;i++){
  t1=h+(leo_ror(e,6)^leo_ror(e,11)^leo_ror(e,25))+((e&f)^((~e)&g))+k[i]+w[i];
  t2=(leo_ror(a,2)^leo_ror(a,13)^leo_ror(a,22))+((a&b)^(a&c)^(b&c));
  h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
 }
 s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void leo_sha_init(struct leo_sha256 *s)
{
 static const uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 memcpy(s->h,h,sizeof(h));s->bytes=0;s->used=0;
}
static int leo_sha_update(struct leo_sha256 *s,const void *data,size_t n)
{
 const unsigned char *p=(const unsigned char *)data;size_t count;
 if((!p&&n)||(uint64_t)n>(UINT64_MAX>>3)-s->bytes)return EINVAL;
 s->bytes+=(uint64_t)n;
 while(n){count=64U-s->used;if(count>n)count=n;
  memcpy(s->block+s->used,p,count);s->used+=(unsigned)count;p+=count;n-=count;
  if(s->used==64U){leo_sha_block(s,s->block);s->used=0;}
 }return 0;
}
static void leo_sha_final(struct leo_sha256 *s,unsigned char out[32])
{
 uint64_t bits=s->bytes<<3;unsigned i;
 s->block[s->used++]=0x80;
 if(s->used>56U){memset(s->block+s->used,0,64U-s->used);leo_sha_block(s,s->block);s->used=0;}
 memset(s->block+s->used,0,56U-s->used);
 for(i=0;i<8;i++)s->block[63-i]=(unsigned char)(bits>>(8U*i));
 leo_sha_block(s,s->block);
 for(i=0;i<32;i++)out[i]=(unsigned char)(s->h[i/4]>>(24U-8U*(i%4)));
 memset(s,0,sizeof(*s));
}
int leo_photos_integrity_sha256(const void *data,size_t n,unsigned char out[32])
{
 struct leo_sha256 s;int error;
 if(!out)return EINVAL;memset(out,0,32);leo_sha_init(&s);
 error=leo_sha_update(&s,data,n);if(error){memset(&s,0,sizeof(s));return error;}
 leo_sha_final(&s,out);return 0;
}
/* LEO_SHA256_END */

/* Original sandboxd extracted only after full pinned RUN38 rootfs verification.
 * Sealed executable/profile-service dependency, never a metadata principal. */
static const unsigned char leo_photos_sandboxd_file_sha256[32]={0x5b,0x1c,0x1c,0x7b,0x6c,0xe2,0x0c,0xb8,0xf6,0xc4,0x9d,0x1e,0x45,0xc3,0x90,0xae,0x3c,0x2c,0xd0,0xf1,0xa2,0xa8,0x2d,0xbb,0x9c,0x6b,0x73,0x19,0x59,0x81,0x1f,0x81};
static const unsigned char leo_photos_sandboxd_cdhash[20]={0xe9,0x0d,0x88,0xfb,0xc0,0xe7,0x29,0x22,0xd0,0x4b,0x2c,0x72,0x1c,0x24,0xda,0xc0,0x37,0xc3,0xb8,0x65};

static const unsigned char leo_photos_axloader_file_sha256[32]={0x4b,0xfc,0x3d,0x07,0xb1,0xd2,0xb7,0x9b,0x02,0x09,0x16,0xda,0x51,0xf1,0x80,0x71,0x8d,0xfa,0x47,0x9f,0xb3,0x36,0x32,0x87,0x1f,0xab,0xf2,0x96,0x31,0xe4,0xde,0xe7};
static const unsigned char leo_photos_axloader_cdhash[20]={0xf5,0xff,0xe6,0x68,0xf4,0x12,0xca,0x26,0x6f,0x7f,0xd4,0x4b,0x55,0x4f,0x22,0x49,0xee,0x6a,0xda,0x83};

/* LEO_RUNTIME_BEGIN */
#include "leo_photos_sb_dependencies.inc"
enum { LEO_SPRINGBOARD=4,LEO_MAIN_COUNT=5,LEO_DYLD=5,LEO_CACHE=6,LEO_SANDBOXD=7,LEO_AXLOADER=8,LEO_SB_START=9,LEO_SEAL_COUNT=LEO_SB_START+LEO_SB_DEPENDENCY_COUNT,LEO_HASH_CHUNK=65536 };
struct leo_seal {
 const char *path;vnode_t vp;uint32_t vid;
 volatile uint32_t sealed,verified;
 const struct LeoPhotosApprovedImage *pin;
};
static struct leo_seal leo_seals[LEO_SEAL_COUNT]={
 {"/Applications/MobileSlideShow.app/MobileSlideShow",0,0,0,0,0},
 {"/System/Library/Frameworks/AssetsLibrary.framework/Support/assetsd",0,0,0,0,0},
 {"/System/Library/PrivateFrameworks/TCC.framework/tccd",0,0,0,0,0},
 {"/System/Library/CoreServices/AssistiveTouch.app/assistivetouchd",0,0,0,0,0},
 {"/System/Library/CoreServices/SpringBoard.app/SpringBoard",0,0,0,0,0},
 {"/usr/lib/dyld",0,0,0,0,0},
 {"/System/Library/Caches/com.apple.dyld/dyld_shared_cache_armv7",0,0,0,0,0},
 {"/usr/libexec/sandboxd",0,0,0,0,0},
 {"/System/Library/AccessibilityBundles/AccessibilitySettingsLoader.bundle/AccessibilitySettingsLoader",0,0,0,0,0},
#include "leo_photos_sb_seals.inc"
};
static const unsigned char leo_main_cd[LEO_MAIN_COUNT][20]={
 {0xc6,0x42,0xfa,0xeb,0xa1,0xcd,0x45,0x65,0xd8,0xa3,0x05,0x35,0x8f,0x93,0x67,0x47,0xd0,0x28,0x16,0x82},
 {0x60,0x53,0x60,0xfa,0x83,0x7e,0x46,0xcb,0xd7,0xf9,0xc2,0x77,0xab,0x98,0x0a,0x74,0x48,0x55,0xe5,0x07},
 {0x93,0xee,0xf8,0xe6,0x0d,0xe1,0x9b,0x6e,0x19,0xc9,0x38,0x5d,0xae,0x25,0x04,0xa6,0x7e,0xb8,0x67,0xfb},
 {0x6f,0xe1,0xb4,0x76,0x40,0x9f,0xef,0xfc,0xb7,0xea,0x7b,0x73,0xd9,0x10,0x2c,0x26,0x65,0x13,0xa9,0xdc},
 {0x10,0x7e,0x67,0xc0,0xe2,0xe8,0x1f,0x6d,0x5b,0x65,0x66,0x51,0x72,0xd5,0x73,0x3b,0x95,0x70,0x65,0x6c}
};
/* Same SpringBoard with its AudioServices imports restored (springboard_sound.py). */
static const unsigned char leo_sb_sound_cd[20]={0xa5,0xf7,0x39,0x29,0x13,0xe1,0xf6,0x94,0xed,0xbd,0x0b,0xda,0x66,0x02,0x6d,0xfa,0x6b,0x0c,0xe5,0xda};
static volatile uint32_t leo_registered,leo_bootstrap,leo_prepared,leo_ready,leo_revoked;
static volatile uint32_t leo_epoch=1; /* widened into proof; never wraps/reopens */
static int leo_slot=-1;
static zone_t leo_binding_zone;
static mac_policy_handle_t leo_mac_handle;
struct leo_runtime_binding {
 volatile uint32_t refs;vnode_t vp;struct LeoPhotosIntegrityProof proof;
};
static int leo_equal(const unsigned char *a,const unsigned char *b,size_t n)
{unsigned diff=0;size_t i;for(i=0;i<n;i++)diff|=a[i]^b[i];return diff==0;}
static int leo_path_index(vnode_t vp,unsigned count)
{
 char path[MAXPATHLEN];int length=sizeof(path);unsigned i;
 if(!vp||vn_getpath(vp,path,&length))return -1;
 path[sizeof(path)-1]=0;
 for(i=0;i<count;i++)if(!strcmp(path,leo_seals[i].path))return (int)i;
 return -1;
}
int leo_photos_runtime_metadata_candidate(vnode_t vp)
{return leo_path_index(vp,LEO_MAIN_COUNT)>=0;}
/* Immutable vnode/VID references are retained for this entire boot. No record
 * destruction or VM callback ever releases them. Publish sealed last. */
static int leo_bound_index(uintptr_t cookie,uint32_t vid)
{
 unsigned i;OSMemoryBarrier();
 if(!cookie)return -1;
 for(i=0;i<LEO_SEAL_COUNT;i++){
  if(!leo_seals[i].sealed)continue;
  OSMemoryBarrier(); /* acquire immutable identity published before sealed */
  if((uintptr_t)leo_seals[i].vp==cookie&&leo_seals[i].vid==vid)return (int)i;
 }
 return -1;
}
static int leo_bound_vnode(vnode_t vp)
{return vp?leo_bound_index((uintptr_t)vp,vnode_vid(vp)):-1;}
int leo_photos_runtime_candidate(vnode_t vp)
{
 /* Preserve restriction of an authenticated retained identity even if an
  * ancestor is renamed; path selection is only the pre-seal fallback. */
 int index=leo_bound_vnode(vp);
 if(index<0)index=leo_path_index(vp,LEO_SEAL_COUNT);
 return index>=0&&(index<LEO_MAIN_COUNT||index==LEO_SANDBOXD);
}
int leo_photos_runtime_dependency(vnode_t vp)
{
 int index=leo_bound_vnode(vp);
 if(index<0)return 0;
 if(index==LEO_CACHE)return 2;
 return leo_seals[index].verified?1:0;
}
int leo_photos_runtime_dependency_pager(void *pager)
{
 uint32_t vid=0;uintptr_t cookie;
 int index;
 if(!pager)return 0;
 cookie=leo_photos_vnode_pager_cookie(pager,&vid);
 index=leo_bound_index(cookie,vid);
 if(index<0)return 0;
 if(index==LEO_CACHE)return 2; /* denial classification survives revoke */
 return leo_seals[index].verified?1:0;
}
int leo_photos_runtime_cache_pager(void *pager)
{return leo_photos_runtime_dependency_pager(pager)==2;}
int leo_photos_runtime_signed_cd_approved(const unsigned char hash[20])
{
 unsigned i;if(!hash)return 0;
 if(leo_photos_find_approved_image(hash)||leo_equal(hash,leo_photos_dyld_cdhash,20)||
    leo_equal(hash,leo_photos_sandboxd_cdhash,20)||leo_equal(hash,leo_photos_axloader_cdhash,20))return 1;
 for(i=0;i<LEO_SB_DEPENDENCY_COUNT;i++)if(leo_equal(hash,leo_sb_dependencies[i].cdhash,20))return 1;
 return 0;
}
void leo_photos_runtime_revoke(vnode_t vp)
{
 if(vp&&leo_bound_vnode(vp)<0)return;
 leo_ready=0;OSMemoryBarrier();
 if(OSCompareAndSwap(0,1,&leo_revoked)){leo_epoch=2;OSMemoryBarrier();}
 /* No provider callback: ready/epoch immediately invalidate every record
  * without acquiring a provider lock while caller may hold VM/proc locks. */
}
int leo_photos_integrity_ready(void)
{
 OSMemoryBarrier();
 if(!leo_registered||!leo_bootstrap||!leo_prepared||!leo_ready||leo_revoked)return 0;
 OSMemoryBarrier(); /* acquire the completed seals and stream hashes */
 if(!mac_vnode_enforce||!mac_proc_enforce||!mac_vm_enforce||leo_photos_vm_enforcement_ready()!=1){
  leo_photos_runtime_revoke(0);return 0;
 }
 return 1;
}
static int leo_readonly_target(vnode_t vp)
{return vp&&(leo_bound_vnode(vp)>=0||leo_path_index(vp,LEO_SEAL_COUNT)>=0);}
static int leo_check_open(kauth_cred_t cred,vnode_t vp,struct label *label,int mode)
{(void)cred;(void)label;return (mode&FWRITE)&&leo_readonly_target(vp)?EPERM:0;}
static int leo_check_write(kauth_cred_t active,kauth_cred_t file,vnode_t vp,struct label *label)
{(void)active;(void)file;(void)label;return leo_readonly_target(vp)?EPERM:0;}
static int leo_check_mmap(kauth_cred_t cred,struct fileglob *fg,struct label *label,int prot,int flags,int *maxprot)
{
 vnode_t vp;(void)cred;(void)label;
 if(!fg||fg->fg_type!=DTYPE_VNODE)return 0;
 vp=(vnode_t)fg->fg_data;if(!leo_readonly_target(vp))return 0;
 /* vm_unix shared_region_map_and_slide uses ALL/MAP_FILE as one generic
  * authorization preflight, before its separately protected segment mappings.
  * This grants no PTE: the central VM gate still denies every cache RX write
  * and authenticates actual executable pages, including nested shared maps. */
 if(flags==MAP_FILE && prot==VM_PROT_ALL && leo_bound_vnode(vp)==LEO_CACHE &&
    leo_seals[LEO_CACHE].verified && leo_photos_integrity_ready()==1)return 0;
 if((prot&(VM_PROT_WRITE|VM_PROT_EXECUTE))==(VM_PROT_WRITE|VM_PROT_EXECUTE))return EPERM;
 if(flags&MAP_SHARED){
  if(maxprot)*maxprot&=~VM_PROT_WRITE;
  if(prot&VM_PROT_WRITE)return EPERM;
 }
 return 0; /* Private writable DATA is COW; root rejects tainted code faults. */
}
static int leo_check_remove(kauth_cred_t cred,vnode_t dvp,struct label *dl,vnode_t vp,struct label *vl,struct componentname *cn)
{(void)cred;(void)dvp;(void)dl;(void)vl;(void)cn;return leo_readonly_target(vp)?EPERM:0;}
static int leo_check_rename_to(kauth_cred_t cred,vnode_t dvp,struct label *dl,vnode_t vp,struct label *vl,int same,struct componentname *cn)
{(void)same;return leo_check_remove(cred,dvp,dl,vp,vl,cn);}
static int leo_check_revoke(kauth_cred_t cred,vnode_t vp,struct label *label)
{(void)cred;(void)label;return leo_readonly_target(vp)?EPERM:0;}
static int leo_check_setattr(kauth_cred_t cred,vnode_t vp,struct label *label,struct attrlist *attrs)
{(void)attrs;return leo_check_revoke(cred,vp,label);}
static struct leo_runtime_binding *leo_credential_binding(kauth_cred_t cred)
{
 if(leo_slot<0||!cred||!cred->cr_label)return 0;
 return (struct leo_runtime_binding *)mac_label_get(cred->cr_label,leo_slot);
}
int leo_photos_runtime_protected_proc(proc_t p)
{
 int protected=0;vnode_t vp;vm_map_t map;task_t task;
 if(!p)return 0;
 proc_lock(p);
 vp=p->p_textvp;task=proc_task(p);
 if(leo_credential_binding(p->p_ucred))protected=1;
 /* Compare retained pointers without VFS/path lookup under the proc lock. */
 if(!protected&&vp){unsigned i;for(i=0;i<LEO_SEAL_COUNT;i++)
  if((i<LEO_MAIN_COUNT||i==LEO_SANDBOXD)&&leo_seals[i].sealed&&leo_seals[i].vp==vp){protected=1;break;}}
 if(!protected&&task)task_reference(task);
 proc_unlock(p);
 if(protected||!task)return protected;
 map=get_task_map_reference(task);task_deallocate(task);if(!map)return 0;
 protected=leo_photos_vm_map_protected(map)!=0;vm_map_deallocate(map);return protected;
}
int leo_photos_runtime_forbid_cs_relax(proc_t p)
{return leo_photos_runtime_protected_proc(p);}
int leo_photos_runtime_deny_cs_relax(proc_t p)
{return leo_photos_runtime_protected_proc(p)?EPERM:0;}
static int leo_check_debug(kauth_cred_t cred,proc_t target)
{(void)cred;return leo_photos_runtime_deny_cs_relax(target);}
static int leo_check_invalid(proc_t p){return leo_photos_runtime_deny_cs_relax(p);}
int leo_photos_integrity_exec_attest(vnode_t vp,off_t offset,uid_t uid,struct LeoPhotosIntegrityProof *proof)
{
 int index,error=EACCES;uint32_t epoch;struct cs_blob *blob;const struct LeoPhotosApprovedImage *pin;
 if(!proof)return EINVAL;memset(proof,0,sizeof(*proof));
 if(offset||uid!=501||leo_photos_integrity_ready()!=1)return EACCES;
 epoch=leo_epoch;index=leo_bound_vnode(vp);
 if(index<0||index>=LEO_MAIN_COUNT||!leo_seals[index].verified)return EACCES;
 /* Retained usecounts keep the identity alive; native path/UBC access also
  * requires a temporary I/O count. No proc/VM locks are held by this API. */
 if(vnode_getwithvid(vp,leo_seals[index].vid))return EACCES;
 if(leo_path_index(vp,LEO_MAIN_COUNT)!=index)goto out;
 pin=leo_seals[index].pin;blob=ubc_cs_blob_get(vp,-1,offset);
 if(!pin||!blob||blob->csb_base_offset||blob->csb_start_offset||
  (blob->csb_flags&(CS_VALID|CS_HARD))!=(CS_VALID|CS_HARD)||
  blob->csb_end_offset<(off_t)pin->code_limit||
  (uint64_t)blob->csb_end_offset>(uint64_t)pin->code_pages*4096U||
  !leo_equal(blob->csb_sha1,pin->cdhash,20))goto out;
 proof->epoch=epoch;proof->vnode_vid=leo_seals[index].vid;
 proof->requirements=LEO_PHOTOS_REQUIRE_ALL;memcpy(proof->cdhash,pin->cdhash,20);
 OSMemoryBarrier();
 if(leo_epoch==epoch&&leo_photos_integrity_ready()==1&&vnode_vid(vp)==proof->vnode_vid)error=0;
out:
 vnode_put(vp);if(error)memset(proof,0,sizeof(*proof));return error;
}
static int leo_proof_equal(const struct LeoPhotosIntegrityProof *a,const struct LeoPhotosIntegrityProof *b)
{return a&&b&&a->epoch==b->epoch&&a->vnode_vid==b->vnode_vid&&
 a->requirements==LEO_PHOTOS_REQUIRE_ALL&&b->requirements==LEO_PHOTOS_REQUIRE_ALL&&leo_equal(a->cdhash,b->cdhash,20);}
int leo_photos_integrity_credential_attest(kauth_cred_t cred,vnode_t vp,off_t offset,const struct LeoPhotosIntegrityProof *proof)
{
 struct LeoPhotosIntegrityProof current;struct leo_runtime_binding *binding;
 if(!cred||kauth_cred_getuid(cred)!=501||kauth_cred_getruid(cred)!=501||
  offset||leo_photos_integrity_ready()!=1)return EACCES;
 binding=leo_credential_binding(cred);
 if(!binding||!binding->refs||binding->vp!=vp||!leo_proof_equal(&binding->proof,proof))return EACCES;
 if(leo_photos_integrity_exec_attest(vp,offset,501,&current)||!leo_proof_equal(&current,proof))return EACCES;
 return 0;
}
int leo_photos_integrity_live_attest(proc_t p,kauth_cred_t cred,vnode_t vp,off_t offset,const struct LeoPhotosIntegrityProof *proof)
{
 int good;vm_map_t map;task_t task;
 if(!p||leo_photos_integrity_credential_attest(cred,vp,offset,proof))return EACCES;
 proc_lock(p);
 good=p->p_ucred==cred&&p->p_textvp==vp&&p->p_textoff==offset&&
  (p->p_csflags&(CS_VALID|CS_HARD))==(CS_VALID|CS_HARD)&&
  !(p->p_csflags&CS_KILLED)&&!(p->p_lflag&(P_LINTRANSIT|P_LEXIT|P_LTRACED))&&!(p->p_flag&P_TRACED);
 task=proc_task(p);if(good&&task)task_reference(task);proc_unlock(p);
 if(!good||!task)return EACCES;
 map=get_task_map_reference(task);task_deallocate(task);if(!map)return EACCES;
 good=leo_photos_vm_map_protected(map)!=0;vm_map_deallocate(map);
 if(!good||leo_photos_integrity_credential_attest(cred,vp,offset,proof))return EACCES;
 proc_lock(p);
 good=p->p_ucred==cred&&p->p_textvp==vp&&p->p_textoff==offset&&
  (p->p_csflags&(CS_VALID|CS_HARD))==(CS_VALID|CS_HARD)&&
  !(p->p_csflags&CS_KILLED)&&!(p->p_lflag&(P_LINTRANSIT|P_LEXIT|P_LTRACED))&&!(p->p_flag&P_TRACED);
 proc_unlock(p);return good?0:EACCES;
}
static int leo_binding_retain(struct leo_runtime_binding *binding)
{
 uint32_t refs;
 do{refs=binding->refs;if(!refs||refs==UINT32_MAX)return 0;}
 while(!OSCompareAndSwap(refs,refs+1,&binding->refs));return 1;
}
static void leo_binding_release(struct leo_runtime_binding *binding)
{
 uint32_t refs;
 do{refs=binding->refs;if(!refs)return;}
 while(!OSCompareAndSwap(refs,refs-1,&binding->refs));
 if(refs==1){memset(binding,0,sizeof(*binding));zfree(leo_binding_zone,binding);}
}
static void leo_label_init(struct label *label){mac_label_set(label,leo_slot,0);}
static void leo_label_destroy(struct label *label)
{
 struct leo_runtime_binding *binding=(struct leo_runtime_binding *)mac_label_get(label,leo_slot);
 mac_label_set(label,leo_slot,0);if(binding)leo_binding_release(binding);
}
static void leo_cred_clear(kauth_cred_t cred){leo_label_destroy(cred->cr_label);}
static void leo_cred_associate(kauth_cred_t old,kauth_cred_t fresh)
{
 struct leo_runtime_binding *binding=leo_credential_binding(old);
 if(binding&&!leo_binding_retain(binding))binding=0;
 leo_label_destroy(fresh->cr_label);mac_label_set(fresh->cr_label,leo_slot,(intptr_t)binding);
}
static int leo_cred_transition(kauth_cred_t old,vnode_t vp,struct label *vl,struct label *script,struct label *exec,proc_t p)
{(void)vl;(void)script;(void)exec;(void)p;return leo_credential_binding(old)||leo_photos_runtime_candidate(vp)?1:0;}
static void leo_cred_exec(kauth_cred_t old,kauth_cred_t fresh,vnode_t vp,struct label *vl,struct label *script,struct label *exec,int *disjoint)
{
 struct leo_runtime_binding *binding=0;struct LeoPhotosIntegrityProof proof,after;
 (void)old;(void)vl;(void)script;(void)exec;
 if(kauth_cred_getuid(fresh)==501&&kauth_cred_getruid(fresh)==501&&
  !leo_photos_integrity_exec_attest(vp,0,501,&proof)){
  binding=(struct leo_runtime_binding *)zalloc_noblock(leo_binding_zone);
  if(binding){memset(binding,0,sizeof(*binding));binding->refs=1;binding->vp=vp;binding->proof=proof;
   if(leo_photos_integrity_exec_attest(vp,0,501,&after)||!leo_proof_equal(&proof,&after)){
    leo_binding_release(binding);binding=0;}}
 }
 leo_label_destroy(fresh->cr_label);mac_label_set(fresh->cr_label,leo_slot,(intptr_t)binding);
 if(disjoint)*disjoint=1;
}
static int leo_cred_relabel(kauth_cred_t cred,struct label *label)
{(void)cred;(void)label;return EPERM;}
int leo_photos_runtime_policy_register_early(void)
{
 static struct mac_policy_ops ops;static struct mac_policy_conf conf;int error;
 if(leo_registered)return 0;
 if(leo_revoked)return EACCES;
 leo_binding_zone=zinit(sizeof(struct leo_runtime_binding),256*sizeof(struct leo_runtime_binding),
 4096,"leo photos runtime credential");
 if(!leo_binding_zone)return ENOMEM;
 if(zfill(leo_binding_zone,32)<1)return ENOMEM;
 memset(&ops,0,sizeof(ops));memset(&conf,0,sizeof(conf));
 ops.mpo_vnode_check_open=leo_check_open;ops.mpo_vnode_check_write=leo_check_write;
 ops.mpo_vnode_check_truncate=leo_check_write;ops.mpo_file_check_mmap=leo_check_mmap;
 ops.mpo_vnode_check_unlink=leo_check_remove;ops.mpo_vnode_check_rename_from=leo_check_remove;
 ops.mpo_vnode_check_rename_to=leo_check_rename_to;ops.mpo_vnode_check_revoke=leo_check_revoke;
 ops.mpo_vnode_check_setattrlist=leo_check_setattr;
 ops.mpo_proc_check_debug=leo_check_debug;ops.mpo_proc_check_get_task=leo_check_debug;
 /* task-name is a distinct read-only identity port (IKOT_TASK_NAME), not
  * task-control. Keep native UID checks and genuine Sandbox checks; do not
  * add our debug veto to backboardd process identification. */
 ops.mpo_proc_check_run_cs_invalid=leo_check_invalid;
 ops.mpo_cred_label_init=leo_label_init;ops.mpo_cred_label_destroy=leo_label_destroy;
 ops.mpo_cred_label_associate=leo_cred_associate;ops.mpo_cred_label_associate_kernel=leo_cred_clear;
 ops.mpo_cred_label_associate_user=leo_cred_clear;ops.mpo_cred_check_label_update_execve=leo_cred_transition;
 ops.mpo_cred_label_update_execve=leo_cred_exec;ops.mpo_cred_check_label_update=leo_cred_relabel;
 conf.mpc_name="LeoPhotosRuntime";conf.mpc_fullname="Leo sealed local Photos runtime";
 conf.mpc_ops=&ops;conf.mpc_loadtime_flags=MPC_LOADTIME_FLAG_NOTLATE;conf.mpc_field_off=&leo_slot;
 error=mac_policy_register(&conf,&leo_mac_handle,0);if(error)return error;
 if(leo_slot<0)return EINVAL;OSMemoryBarrier();leo_registered=1;return 0;
}
/* Native MAC wrappers skip dispatch for p_mac_enforce==0. Root must set
 * kernproc MAC_ALL_ENFORCE before cloneproc creates init; that field lies
 * inside the native p_startcopy..p_endcopy range and every fork inherits it.
 * This attests actual state and ordering; it never sets the bits itself. */
static int leo_bootstrap_context_valid(void)
{
 int good;
 if(!kernproc||initproc||current_proc()!=kernproc)return 0;
 proc_lock(kernproc);
 good=kernproc->p_pid==0&&
  (kernproc->p_mac_enforce&MAC_ALL_ENFORCE)==MAC_ALL_ENFORCE;
 proc_unlock(kernproc);return good;
}
int leo_photos_runtime_attest_bootstrap(void)
{
 if(!leo_registered||leo_revoked||leo_prepared||!leo_bootstrap_context_valid()){
  leo_photos_runtime_revoke(0);return EACCES;
 }
 OSMemoryBarrier();leo_bootstrap=1;return 0;
}
static int leo_check_unmapped(vnode_t vp)
{
 int busy;uint32_t flags=0;
 vnode_lock_spin(vp);
 if(vp->v_ubcinfo)flags=vp->v_ubcinfo->ui_flags;
 busy=vp->v_writecount||vp->v_numoutput||
  (flags&(UI_WASMAPPED|UI_ISMAPPED|UI_MAPBUSY));
 vnode_unlock(vp);return busy?ETXTBSY:0;
}
/* leo_seal_fast=1 (boot-arg, default 0): a sealed file above LEO_SAMPLE_MIN with
 * an entry of the same exact size in leo_seal_samples[] is checked by a sampled
 * SHA-256 instead of the full one:
 *   "LEOSAMP1" || le64(size) || [0,EDGE) || n CHUNKs || [size-EDGE,size)
 *   mid=size-2*EDGE, n=min(MAXN,mid>>16), pages=(mid-CHUNK)>>12,
 *   chunk i at EDGE+(((pages*i)/(n-1))<<12)
 * Offsets depend on the size alone; work/tools/seal_sample.py computes the same
 * and writes the table. No entry, another size or fast=0: full hash as before. */
enum { LEO_SAMPLE_MIN=4194304,LEO_SAMPLE_EDGE=1048576,LEO_SAMPLE_CHUNK=65536,LEO_SAMPLE_MAXN=128 };
struct leo_seal_sample { uint32_t index;uint64_t bytes;unsigned char sha256[32]; };
#include "leo_photos_seal_sample.inc"
static uint32_t leo_seal_fast;
static uint64_t leo_seal_read_bytes;
static const struct leo_seal_sample *leo_sample_for(unsigned index,off_t size)
{
 unsigned i;
 if(!leo_seal_fast||size<=LEO_SAMPLE_MIN)return 0;
 for(i=0;i<LEO_SAMPLE_COUNT;i++)
  if(leo_seal_samples[i].index==index&&leo_seal_samples[i].bytes==(uint64_t)size){
   uint64_t mid=(uint64_t)size-2U*LEO_SAMPLE_EDGE;
   /* 32-bit page arithmetic below needs pages*127 < 2^32 */
   if((mid>>16)<2||((mid-LEO_SAMPLE_CHUNK)>>12)>=(1ULL<<25))return 0;
   return &leo_seal_samples[i];
  }
 return 0;
}
static int leo_hash_range(struct leo_seal *seal,vfs_context_t context,unsigned char *buffer,
 struct leo_sha256 *sha,off_t offset,off_t end)
{
 int error,residual;
 while(offset<end){
  int count=(int)((end-offset)>LEO_HASH_CHUNK?LEO_HASH_CHUNK:(end-offset));
  if(leo_revoked||vnode_vid(seal->vp)!=seal->vid)return EACCES;
  residual=count;error=vn_rdwr(UIO_READ,seal->vp,(caddr_t)buffer,count,offset,
   UIO_SYSSPACE,IO_NOCACHE|IO_RAOFF,vfs_context_ucred(context),&residual,vfs_context_proc(context));
  if(error||residual)return error?error:EIO;
  if((error=leo_sha_update(sha,buffer,(size_t)count)))return error;
  offset+=count;leo_seal_read_bytes+=(uint64_t)count;
 }
 return 0;
}
static int leo_hash_sealed(struct leo_seal *seal,vfs_context_t context,unsigned char *buffer,
 const unsigned char expected[32],off_t exact_size,unsigned index)
{
 off_t size=0,after=0;int error;struct leo_sha256 sha;unsigned char digest[32];
 const struct leo_seal_sample *sample;const unsigned char *alternate=leo_photos_cache_alt_sha256;
 if((error=vnode_size(seal->vp,&size,context)))return error;
 if(size<=0||(uint64_t)size>(UINT64_MAX>>3)||(exact_size>=0&&size!=exact_size))return EINVAL;
 if(seal->pin&&((uint64_t)size<seal->pin->code_limit||
  (uint64_t)size>(uint64_t)seal->pin->code_limit+65536U))return EINVAL;
 leo_sha_init(&sha);
 sample=leo_sample_for(index,size);
 if(!sample){
  if((error=leo_hash_range(seal,context,buffer,&sha,0,size)))goto bad;
 } else {
  uint64_t mid=(uint64_t)size-2U*LEO_SAMPLE_EDGE;
  uint32_t n=(uint32_t)((mid>>16)>LEO_SAMPLE_MAXN?LEO_SAMPLE_MAXN:(mid>>16));
  uint32_t pages=(uint32_t)((mid-LEO_SAMPLE_CHUNK)>>12),i;
  unsigned char head[16]={'L','E','O','S','A','M','P','1'};
  for(i=0;i<8;i++)head[8+i]=(unsigned char)((uint64_t)size>>(8U*i));
  if((error=leo_sha_update(&sha,head,sizeof(head))))goto bad;
  if((error=leo_hash_range(seal,context,buffer,&sha,0,LEO_SAMPLE_EDGE)))goto bad;
  for(i=0;i<n;i++){
   off_t at=(off_t)LEO_SAMPLE_EDGE+((off_t)((pages*i)/(n-1U))<<12);
   if((error=leo_hash_range(seal,context,buffer,&sha,at,at+LEO_SAMPLE_CHUNK)))goto bad;
  }
  if((error=leo_hash_range(seal,context,buffer,&sha,size-LEO_SAMPLE_EDGE,size)))goto bad;
  expected=sample->sha256;alternate=leo_photos_cache_alt_sample;
 }
 leo_sha_final(&sha,digest);
 error=vnode_size(seal->vp,&after,context);
 if(error||after!=size||vnode_vid(seal->vp)!=seal->vid||
  (!leo_equal(digest,expected,32)&&(index!=LEO_CACHE||!leo_equal(digest,alternate,32)))){
  if(!error)error=EACCES;goto bad;}
 memset(digest,0,sizeof(digest));return 0;
bad:memset(&sha,0,sizeof(sha));memset(digest,0,sizeof(digest));return error;
}
int leo_photos_runtime_prepare(void)
{
 vnode_t held[LEO_SEAL_COUNT]={0};vfs_context_t context;
 unsigned char *buffer=0;unsigned i;int error=0;
 if(!leo_registered||leo_revoked)return EACCES;
 if(!leo_bootstrap||!leo_bootstrap_context_valid()){leo_photos_runtime_revoke(0);return EACCES;}
 if(!OSCompareAndSwap(0,1,&leo_prepared))return leo_photos_integrity_ready()?0:EALREADY;
 if(!mac_vnode_enforce||!mac_proc_enforce||!mac_vm_enforce||leo_photos_vm_enforcement_ready()!=1){
  error=EACCES;goto done;}
 context=vfs_context_kernel();if(!context){error=EINVAL;goto done;}
 /* All approved references/seals precede EVERY stream read. On failure retained
  * references remain sealed for boot lifetime; no dangling pager cookies. */
 for(i=0;i<LEO_SEAL_COUNT;i++){
  error=vnode_lookup(leo_seals[i].path,0,&held[i],context);if(error)goto done;
  if(vnode_vtype(held[i])!=VREG){error=EINVAL;goto done;}
  if((error=vnode_ref(held[i])))goto done;
  leo_seals[i].vp=held[i];leo_seals[i].vid=vnode_vid(held[i]);OSMemoryBarrier();leo_seals[i].sealed=1;
  if(i<LEO_MAIN_COUNT){leo_seals[i].pin=leo_photos_find_approved_image(leo_main_cd[i]);
   if(!leo_seals[i].pin){error=EACCES;goto done;}}
 }
 for(i=0;i<LEO_SEAL_COUNT;i++)if((error=leo_check_unmapped(held[i])))goto done;
 buffer=(unsigned char *)kalloc(LEO_HASH_CHUNK);if(!buffer){error=ENOMEM;goto done;}
 {uint32_t fast=0;leo_seal_read_bytes=0;
  leo_seal_fast=(PE_parse_boot_argn("leo_seal_fast",&fast,sizeof(fast))&&fast==1U)?1U:0U;}
 for(i=0;i<LEO_SEAL_COUNT;i++){
  const unsigned char *expected;off_t exact=-1;
  if(i<LEO_MAIN_COUNT)expected=leo_seals[i].pin->image_sha256;
  else if(i==LEO_DYLD){expected=leo_photos_dyld_file_sha256;exact=196064;}
  else if(i==LEO_CACHE){expected=leo_photos_cache_file_sha256;exact=LEO_PHOTOS_CACHE_FILE_BYTES;}
  else if(i==LEO_SANDBOXD){expected=leo_photos_sandboxd_file_sha256;exact=749936;}
  else if(i==LEO_AXLOADER){expected=leo_photos_axloader_file_sha256;exact=44928;}
  else {expected=leo_sb_dependencies[i-LEO_SB_START].sha256;exact=leo_sb_dependencies[i-LEO_SB_START].bytes;}
  error=leo_hash_sealed(&leo_seals[i],context,buffer,expected,exact,i);
  if(error==EACCES&&i==LEO_SPRINGBOARD&&!leo_revoked&&(leo_seals[i].pin=leo_photos_find_approved_image(leo_sb_sound_cd)))
   error=leo_hash_sealed(&leo_seals[i],context,buffer,leo_seals[i].pin->image_sha256,exact,i);
  if(error)goto done;
  OSMemoryBarrier();leo_seals[i].verified=1;
 }
 if(leo_revoked||leo_photos_vm_enforcement_ready()!=1){error=EACCES;goto done;}
 OSMemoryBarrier();leo_ready=1;
done:
 if(buffer)printf("Leo seal: fast=%u read %u KiB error=%d\n",leo_seal_fast,
  (uint32_t)(leo_seal_read_bytes>>10),error);
 if(buffer){memset(buffer,0,LEO_HASH_CHUNK);kfree(buffer,LEO_HASH_CHUNK);}
 for(i=0;i<LEO_SEAL_COUNT;i++)if(held[i])vnode_put(held[i]);
 if(error)leo_photos_runtime_revoke(0);
 return error;
}
/* LEO_RUNTIME_END */
#endif
