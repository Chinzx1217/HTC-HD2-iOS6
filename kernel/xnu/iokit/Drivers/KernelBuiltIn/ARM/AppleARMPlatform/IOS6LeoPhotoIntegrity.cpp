#if defined(BOARD_CONFIG_QSD8250_LEO)
/* Experimental native integration. Scoped local trust, no Apple CMS, TCC result or
 * Sandbox token implementation. All enforcement attestations are external. */
#include "IOS6LeoPhotoIntegrity.h"
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSSerialize.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSUnserialize.h>
extern "C" {
#include <kern/thread_call.h>
#include <sys/proc_internal.h>
#include <sys/ucred.h>
#include <sys/kauth.h>
#include <sys/vnode.h>
#include <sys/ubc_internal.h>
#include <sys/codesign.h>
#include <sys/errno.h>
#include <sys/leo_photos_runtime_integrity.h>
#include <security/mac_policy.h>
#include <libkern/crypto/sha1.h>
}
#include "IOS6LeoPhotoManifest.inc"
static int gSlot=-1;
/* Opaque private label value: protected exec verification/allocation failed.
 * Never an OSObject pointer; ordinary metadata absence remains zero. */
static const intptr_t kRejectedProtectedMetadata=1;
static bool gRegistered;
static mac_policy_handle_t gHandle;
static IOSimpleLock *gLock;
static thread_call_t gCleanup;
static AppleMobileFileIntegrity *gService;
static IOService *gPendingParent;
static IOLock *gStartupLock;
static uint32_t be32(const unsigned char *p)
{return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
static bool bounds(size_t o,size_t n,size_t end){return o<=end&&n<=end-o;}
static bool sha1_matches(const void *p,size_t n,const unsigned char hash[20])
{
 unsigned char actual[20];SHA1_CTX c;SHA1Init(&c);SHA1Update(&c,p,n);SHA1Final(actual,&c);
 unsigned diff=0;for(unsigned i=0;i<20;++i)diff|=actual[i]^hash[i];return diff==0;
}
extern "C" const LeoPhotosApprovedImage *leo_photos_find_approved_image(const unsigned char hash[20])
{
 if(hash)for(unsigned i=0;i<sizeof(gApprovedImages)/sizeof(gApprovedImages[0]);++i)
  if(!memcmp(hash,gApprovedImages[i].cdhash,20))return &gApprovedImages[i];
 return 0;
}
class LeoPhotosCredentialRecord : public OSObject {
 OSDeclareDefaultStructors(LeoPhotosCredentialRecord)
public:
 OSDictionary *dictionary;OSString *identifier;vnode_t vnode;off_t offset;
 LeoPhotosIntegrityProof proof;volatile UInt32 valid;
 LeoPhotosCredentialRecord *next,*retiredNext;bool listed;
 virtual void free();
 bool initialize(){return OSObject::init();}
 void dispose();
};
OSDefineMetaClassAndStructors(LeoPhotosCredentialRecord,OSObject)
static LeoPhotosCredentialRecord *gRecords,*gRetired;
void LeoPhotosCredentialRecord::free()
{
 /* kauth_cred_remove invokes this under its credential hash mutex. Never run
  * vnode_rele/VNOP_INACTIVE or dictionary destruction in that lock context. */
 valid=0;OSMemoryBarrier();
 IOSimpleLockLock(gLock);retiredNext=gRetired;gRetired=this;IOSimpleLockUnlock(gLock);
 thread_call_enter(gCleanup);
}
void LeoPhotosCredentialRecord::dispose()
{
 if(dictionary)dictionary->release();if(identifier)identifier->release();
 if(vnode)vnode_rele(vnode);OSObject::free();
}
static void cleanup_records(thread_call_param_t,thread_call_param_t)
{
 for(;;){
  IOSimpleLockLock(gLock);LeoPhotosCredentialRecord *r=gRetired;
  if(r){
   gRetired=r->retiredNext;
   if(r->listed){
    LeoPhotosCredentialRecord **cursor=&gRecords;
    while(*cursor&&*cursor!=r)cursor=&(*cursor)->next;
    if(*cursor==r)*cursor=r->next;r->listed=false;
   }
  }
  IOSimpleLockUnlock(gLock);
  if(!r)return;r->dispose();
 }
}
extern "C" void leo_photos_invalidate_vnode(vnode_t vp)
{
 if(!vp||!gLock)return;IOSimpleLockLock(gLock);
 for(LeoPhotosCredentialRecord *r=gRecords;r;r=r->next)if(r->vnode==vp){r->valid=0;OSMemoryBarrier();}
 IOSimpleLockUnlock(gLock);
}
extern "C" void leo_photos_invalidate_all(void)
{
 if(!gLock)return;IOSimpleLockLock(gLock);
 for(LeoPhotosCredentialRecord *r=gRecords;r;r=r->next){r->valid=0;OSMemoryBarrier();}
 IOSimpleLockUnlock(gLock);
}
static bool valid_record(const LeoPhotosCredentialRecord *r)
{OSMemoryBarrier();return r&&(intptr_t)r!=kRejectedProtectedMetadata&&r->valid&&leo_photos_integrity_ready()==1;}
static LeoPhotosCredentialRecord *copy_record(kauth_cred_t cred)
{
 if(!gRegistered||gSlot<0||!cred||!cred->cr_label||
    kauth_cred_getuid(cred)!=501||kauth_cred_getruid(cred)!=501)return 0;
 /* A real credential reference must keep this immutable private label alive. */
 LeoPhotosCredentialRecord *r=(LeoPhotosCredentialRecord *)mac_label_get(cred->cr_label,gSlot);
 if(!valid_record(r))return 0;r->retain();
 if(leo_photos_integrity_credential_attest(cred,r->vnode,r->offset,&r->proof)||!valid_record(r))
 {r->release();return 0;}return r;
}
struct Part {uint32_t type,offset,length;};
static bool copy_dictionary(vnode_t vp,const LeoPhotosIntegrityProof &proof,
 const LeoPhotosApprovedImage *pin,OSDictionary **out,OSString **outID)
{
 *out=0;*outID=0;struct cs_blob *blob=ubc_cs_blob_get(vp,-1,0);
 if(!blob||blob->csb_base_offset||blob->csb_start_offset||
    (blob->csb_flags&(CS_VALID|CS_HARD))!=(CS_VALID|CS_HARD)||
    memcmp(blob->csb_sha1,pin->cdhash,20)||!blob->csb_mem_kaddr||
    blob->csb_mem_size<12||blob->csb_mem_size>65536)return false;
 size_t size=blob->csb_mem_size;unsigned char *copy=(unsigned char *)IOMalloc(size);
 if(!copy)return false;memcpy(copy,(const void *)blob->csb_mem_kaddr,size);
 bool ok=false;OSDictionary *dict=0;OSString *id=0;
 do{
  if(be32(copy)!=0xfade0cc0)break;
  uint32_t length=be32(copy+4),count=be32(copy+8);
  if(length<12||length>size||!count||count>16||12+count*8>length)break;
  Part parts[16];const unsigned char *cd=0,*ent=0;size_t cdlen=0,entlen=0;bool bad=false;
  for(unsigned i=0;i<count;++i){
   Part &p=parts[i];p.type=be32(copy+12+i*8);p.offset=be32(copy+16+i*8);
   if(p.offset<12+count*8||!bounds(p.offset,8,length)){bad=true;break;}
   p.length=be32(copy+p.offset+4);if(p.length<8||!bounds(p.offset,p.length,length)){bad=true;break;}
   for(unsigned j=0;j<i;++j)
    if(p.type==parts[j].type||!(p.offset+p.length<=parts[j].offset||
       p.offset>=parts[j].offset+parts[j].length)){bad=true;break;}
   if(bad)break;
   if(p.type==0){cd=copy+p.offset;cdlen=p.length;}
   else if(p.type==5){ent=copy+p.offset;entlen=p.length;}
   else if(p.type!=2&&p.type!=65536){bad=true;break;}
  }
  if(bad||!cd||cdlen<48||be32(cd)!=0xfade0c02||be32(cd+4)!=cdlen||
     be32(cd+8)!=0x20100||cd[36]!=20||cd[37]!=1||cd[38]||cd[39]!=12||
     be32(cd+40)||be32(cd+44))break;
  uint32_t ho=be32(cd+16),io=be32(cd+20),ns=be32(cd+24),pages=be32(cd+28),limit=be32(cd+32);
  if(ns>16||ho<48+ns*20||(uint64_t)ho+(uint64_t)pages*20!=cdlen||
     io<48||io>=ho-ns*20||pages!=pin->code_pages||limit!=pin->code_limit||
     !sha1_matches(cd,cdlen,pin->cdhash))break;
  size_t maximum=ho-ns*20-io,n=strnlen((const char *)cd+io,maximum);
  if(!n||n==maximum||n!=strlen(pin->identifier)||memcmp(cd+io,pin->identifier,n))break;
  for(unsigned i=0;i<count;++i)if(parts[i].type>0&&parts[i].type<=ns&&
    !sha1_matches(copy+parts[i].offset,parts[i].length,cd+ho-parts[i].type*20)){bad=true;break;}
  if(bad)break;
  if(pin->entitlements_length){
   if(!ent||entlen!=pin->entitlements_length||ns<5||be32(ent)!=0xfade7171||
      !sha1_matches(ent,entlen,pin->entitlements_sha1)||memcmp(cd+ho-100,pin->entitlements_sha1,20))break;
   char *xml=(char *)IOMalloc(entlen-8+1);if(!xml)break;
   memcpy(xml,ent+8,entlen-8);xml[entlen-8]=0;OSObject *parsed=OSUnserializeXML(xml);
   IOFree(xml,entlen-8+1);dict=OSDynamicCast(OSDictionary,parsed);
   if(!dict){if(parsed)parsed->release();break;}
  }else{
   if(ent||(ns>=5&&memcmp(cd+ho-100,pin->entitlements_sha1,20)))break;
   dict=OSDictionary::withCapacity(1);if(!dict)break;
  }
  const char *boolKeys[]={"platform-application","checklessPersistentURLTranslation","com.apple.private.tcc.manager"};
  for(unsigned i=0;i<3;++i)if(dict->getObject(boolKeys[i])&&!OSDynamicCast(OSBoolean,dict->getObject(boolKeys[i])))bad=true;
  const char *arrayKeys[]={"seatbelt-profiles","com.apple.private.tcc.allow"};
  for(unsigned i=0;i<2;++i){
   OSObject *o=dict->getObject(arrayKeys[i]);if(!o)continue;
   OSArray *a=OSDynamicCast(OSArray,o);if(!a){bad=true;break;}
   for(unsigned j=0;j<a->getCount();++j)if(!OSDynamicCast(OSString,a->getObject(j))){bad=true;break;}
  }
  if(bad||dict->getObject("com.apple.private.signing-identifier"))break;
  /* Derived native property, authenticated by exact CodeDirectory identifier. */
  id=OSString::withCString(pin->identifier);
  if(!id||!dict->setObject("com.apple.private.signing-identifier",id))break;
  dict->setOptions(OSCollection::kImmutable,OSCollection::kImmutable);
  if(vnode_vid(vp)!=proof.vnode_vid)break;ok=true;
 }while(false);
 IOFree(copy,size);
 if(!ok){if(dict)dict->release();if(id)id->release();return false;}
 *out=dict;*outID=id;return true;
}
static LeoPhotosCredentialRecord *record_at_exec(kauth_cred_t cred,vnode_t vp)
{
 if(!gLock||!gCleanup||!vp||kauth_cred_getuid(cred)!=501||kauth_cred_getruid(cred)!=501||
    leo_photos_integrity_ready()!=1)return 0;
 LeoPhotosIntegrityProof proof;bzero(&proof,sizeof(proof));
 if(leo_photos_integrity_exec_attest(vp,0,501,&proof)||!proof.epoch||
    proof.requirements!=LEO_PHOTOS_REQUIRE_ALL||proof.vnode_vid!=vnode_vid(vp))return 0;
 const LeoPhotosApprovedImage *pin=leo_photos_find_approved_image(proof.cdhash);if(!pin)return 0;
 OSDictionary *dict=0;OSString *id=0;if(!copy_dictionary(vp,proof,pin,&dict,&id))return 0;
 if(vnode_ref(vp)){dict->release();id->release();return 0;}
 LeoPhotosCredentialRecord *r=new LeoPhotosCredentialRecord;
 if(!r){vnode_rele(vp);dict->release();id->release();return 0;}
 r->dictionary=dict;r->identifier=id;r->vnode=vp;r->offset=0;r->proof=proof;
 r->valid=1;r->listed=false;r->next=0;r->retiredNext=0;if(!r->initialize()){r->release();return 0;}
 LeoPhotosIntegrityProof after;bzero(&after,sizeof(after));
 if(leo_photos_integrity_exec_attest(vp,0,501,&after)||after.epoch!=proof.epoch||
    after.vnode_vid!=proof.vnode_vid||after.requirements!=proof.requirements||memcmp(after.cdhash,proof.cdhash,20))
 {r->release();return 0;}
 IOSimpleLockLock(gLock);r->next=gRecords;gRecords=r;r->listed=true;IOSimpleLockUnlock(gLock);return r;
}
static void init_label(struct label *l){mac_label_set(l,gSlot,0);}
static void destroy_label(struct label *l)
{
 LeoPhotosCredentialRecord *r=(LeoPhotosCredentialRecord *)mac_label_get(l,gSlot);
 mac_label_set(l,gSlot,0);if(r&&(intptr_t)r!=kRejectedProtectedMetadata)r->release();
}
static void associate_label(kauth_cred_t old,kauth_cred_t fresh)
{
 LeoPhotosCredentialRecord *r=(LeoPhotosCredentialRecord *)mac_label_get(old->cr_label,gSlot);
 if(r&&(intptr_t)r!=kRejectedProtectedMetadata)r->retain();
 destroy_label(fresh->cr_label);mac_label_set(fresh->cr_label,gSlot,(intptr_t)r);
}
static void empty_label(kauth_cred_t c){destroy_label(c->cr_label);}
static int exec_transition(kauth_cred_t old,vnode_t vp,struct label *,struct label *,struct label *,proc_t)
{
 /* Only a protected old identity or a candidate approved new image requires
  * our transition. A CD match selects verification; it never authenticates. */
 if(old&&old->cr_label&&mac_label_get(old->cr_label,gSlot))return 1;
 struct cs_blob *blob=vp?ubc_cs_blob_get(vp,-1,0):0;
 return blob&&leo_photos_find_approved_image(blob->csb_sha1)?1:0;
}
static void exec_label(kauth_cred_t,kauth_cred_t fresh,vnode_t vp,struct label *,struct label *,struct label *,int *disjoint)
{
 LeoPhotosCredentialRecord *r=record_at_exec(fresh,vp);intptr_t value=(intptr_t)r;
 if(!r){
  struct cs_blob *blob=vp?ubc_cs_blob_get(vp,-1,0):0;
  /* A protected candidate must not become ordinary absent metadata when
   * verification or allocation fails: genuine Sandbox treats negative profile
   * lookup as an exec-stopping failure. This marker grants no metadata. */
  if(leo_photos_runtime_metadata_candidate(vp)||(blob&&leo_photos_find_approved_image(blob->csb_sha1)))
   value=kRejectedProtectedMetadata;
 }
 destroy_label(fresh->cr_label);mac_label_set(fresh->cr_label,gSlot,value);if(disjoint)*disjoint=1;
}
static int refuse_relabel(kauth_cred_t,struct label *){return EPERM;}
extern "C" int ios6leo_photos_policy_register_early(void)
{
 if(gRegistered)return 0;static struct mac_policy_ops ops;static struct mac_policy_conf conf;
 bzero(&ops,sizeof(ops));bzero(&conf,sizeof(conf));
 ops.mpo_cred_label_init=init_label;ops.mpo_cred_label_destroy=destroy_label;
 ops.mpo_cred_label_associate=associate_label;ops.mpo_cred_label_associate_kernel=empty_label;
 ops.mpo_cred_label_associate_user=empty_label;ops.mpo_cred_check_label_update_execve=exec_transition;
 ops.mpo_cred_label_update_execve=exec_label;ops.mpo_cred_check_label_update=refuse_relabel;
 /* Fork shares the credential; last credential destruction releases the record. */
 conf.mpc_name="LeoPhotosManifest";conf.mpc_fullname="Leo exact original manifest metadata";
 conf.mpc_ops=&ops;conf.mpc_loadtime_flags=MPC_LOADTIME_FLAG_NOTLATE;conf.mpc_field_off=&gSlot;
 int error=mac_policy_register(&conf,&gHandle,0);if(error)return error;
 if(gSlot<0)return EINVAL;gRegistered=true;return 0;
}
static bool stable(proc_t p,kauth_cred_t c,LeoPhotosCredentialRecord *r,const audit_token_t *token)
{
 proc_lock(p);bool ok=p->p_ucred==c&&p->p_textvp==r->vnode&&p->p_textoff==r->offset&&
  (p->p_csflags&(CS_VALID|CS_HARD))==(CS_VALID|CS_HARD)&&!(p->p_lflag&(P_LINTRANSIT|P_LEXIT));
 /* BSD and IOKit have different CONFIG_EMBEDDED proc tail layouts in this
  * port. The BSD accessor reads the authoritative identity version. */
 if(token)ok=ok&&token->val[5]==(uint32_t)p->p_pid&&token->val[7]==(uint32_t)proc_pidversion(p)&&
  token->val[1]==kauth_cred_getuid(c)&&token->val[3]==kauth_cred_getruid(c);
 proc_unlock(p);return ok&&vnode_vid(r->vnode)==r->proof.vnode_vid&&valid_record(r);
}
static bool live(proc_t p,kauth_cred_t c,LeoPhotosCredentialRecord *r,const audit_token_t *t)
{return stable(p,c,r,t)&&!leo_photos_integrity_live_attest(p,c,r->vnode,r->offset,&r->proof)&&stable(p,c,r,t);}
extern "C" OSDictionary *leo_photos_copy_entitlements_for_proc(IOService *,proc_t p)
{
 if(!p)return 0;kauth_cred_t c=kauth_cred_proc_ref(p);LeoPhotosCredentialRecord *r=copy_record(c);
 OSDictionary *out=0;if(r&&live(p,c,r,0)){out=r->dictionary;out->retain();
  if(!live(p,c,r,0)){out->release();out=0;}}
 if(r)r->release();kauth_cred_unref(&c);return out;
}
extern "C" OSString *leo_photos_copy_signing_identifier_for_cred(IOService *,kauth_cred_t c)
{
 LeoPhotosCredentialRecord *r=copy_record(c);if(!r)return 0;
 OSString *out=r->identifier;out->retain();r->release();return out;
}
extern "C" IOReturn leo_photos_get_boolean_for_cred(kauth_cred_t c,const char *key,bool *out)
{
 if(!key||!out)return kIOReturnBadArgument;LeoPhotosCredentialRecord *r=copy_record(c);
 if(!r)return kIOReturnNotFound;OSBoolean *v=OSDynamicCast(OSBoolean,r->dictionary->getObject(key));
 if(v)*out=v->isTrue();r->release();return v?kIOReturnSuccess:kIOReturnNotFound;
}
extern "C" int leo_photos_copy_seatbelt_profiles(kauth_cred_t c,char ***out,int *platform)
{
 if(!out||!platform)return -1;*out=0;*platform=0;
 LeoPhotosCredentialRecord *r=copy_record(c);
 if(!r){
  /* Genuine AMFI returns zero profiles for ordinary absent metadata. Only an
   * existing protected label whose proof failed is an exec-stopping error. */
  bool protectedLabel=gRegistered&&gSlot>=0&&c&&c->cr_label&&mac_label_get(c->cr_label,gSlot);
  return protectedLabel?-1:0;
 }
 OSBoolean *p=OSDynamicCast(OSBoolean,r->dictionary->getObject("platform-application"));
 if(p&&p->isTrue())*platform=1;
 OSObject *object=r->dictionary->getObject("seatbelt-profiles");
 if(!object){r->release();return 0;}OSArray *a=OSDynamicCast(OSArray,object);
 if(!a||a->getCount()>256){r->release();return -1;}unsigned count=a->getCount();
 if(!count){r->release();return 0;}char **table=(char **)IOMalloc(count*sizeof(char *));
 if(!table){r->release();return -1;}
 for(unsigned i=0;i<count;++i){OSString *s=OSDynamicCast(OSString,a->getObject(i));
  if(!s){IOFree(table,count*sizeof(char *));r->release();return -1;}table[i]=(char *)s->getCStringNoCopy();}
 *out=table;r->release();return (int)count;
}
extern "C" void leo_photos_free_seatbelt_profiles(int count,char **table)
{if(count>0&&count<=256&&table)IOFree(table,(unsigned)count*sizeof(char *));}
extern "C" int leo_photos_initialize_manifest_authority(void)
{return gRegistered&&gSlot>=0&&gLock&&gCleanup&&gService&&leo_photos_integrity_ready()==1?0:ENOTSUP;}
/* Native Sandbox iokit-open rules inspect the actual C++ metaclass, not just
 * the service name. Implement the native read-only metadata client contract.
 * This local authority still declares AppleSignatureValidation=false and
 * authenticates every selected audit token; no policy allow rule is added. */
class AppleMobileFileIntegrityUserClient : public IOUserClient {
 OSDeclareDefaultStructors(AppleMobileFileIntegrityUserClient)
 IOLock *gate;bool closed;
public:
 virtual bool initWithTask(task_t,void *,UInt32,OSDictionary *);
 virtual void free();virtual IOReturn clientClose();
 virtual IOReturn externalMethod(uint32_t,IOExternalMethodArguments *,IOExternalMethodDispatch *,OSObject *,void *);
};
OSDefineMetaClassAndStructors(AppleMobileFileIntegrity,IOService)
OSDefineMetaClassAndStructors(AppleMobileFileIntegrityUserClient,IOUserClient)
extern "C" {const OSMetaClass *leo_photos_amfi_metaclass_global=&AppleMobileFileIntegrity::gMetaClass;}
bool AppleMobileFileIntegrity::start(IOService *parent)
{
 if(!gRegistered||leo_photos_integrity_ready()!=1||!IOService::start(parent))return false;
 setProperty("LocalManifestAuthority",true);setProperty("AppleSignatureValidation",false);return true;
}
bool AppleMobileFileIntegrityUserClient::initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties)
{
 gate=0;closed=false;if(type||!IOUserClient::initWithTask(task,security,type,properties))return false;
 gate=IOLockAlloc();return gate!=0;
}
void AppleMobileFileIntegrityUserClient::free(){if(gate)IOLockFree(gate);IOUserClient::free();}
IOReturn AppleMobileFileIntegrityUserClient::clientClose()
{IOLockLock(gate);closed=true;IOLockUnlock(gate);terminate();return kIOReturnSuccess;}
/* The HD2 Wi-Fi daemon (root, not in the manifest) may set the Wi-Fi icon in the
 * status bar: SpringBoard asks here for this one entitlement. Nothing else is granted. */
static OSDictionary *status_bar_poster(proc_t p,kauth_cred_t c,const audit_token_t *t)
{
 char name[32];bzero(name,sizeof(name));proc_name(proc_pid(p),name,sizeof(name));
 if(strcmp(name,"leo-wifi-dhcp")||kauth_cred_getuid(c)||kauth_cred_getruid(c)||
    t->val[7]!=(uint32_t)proc_pidversion(p))return 0;
 OSDictionary *d=OSDictionary::withCapacity(1);
 if(d&&!d->setObject("com.apple.UIKit.status-bar-override-allow",OSBoolean::withBoolean(true))){d->release();d=0;}
 return d;
}
IOReturn AppleMobileFileIntegrityUserClient::externalMethod(uint32_t selector,IOExternalMethodArguments *a,
 IOExternalMethodDispatch *,OSObject *,void *)
{
 if(!a)return kIOReturnBadArgument;uint32_t capacity=a->structureOutputSize;a->structureOutputSize=0;
 if(selector!=1)return kIOReturnUnsupported;
 if(a->scalarInputCount||a->scalarOutputCount||a->asyncReferenceCount||a->structureInputDescriptor||
    a->structureOutputDescriptor||a->structureInputSize!=sizeof(audit_token_t)||!a->structureInput||
    !a->structureOutput||!capacity||capacity>65536)return kIOReturnBadArgument;
 audit_token_t t;memcpy(&t,a->structureInput,sizeof(t));if(!t.val[5]||!t.val[7])return kIOReturnNotFound;
 IOLockLock(gate);IOReturn result=kIOReturnNotFound;proc_t p=0;kauth_cred_t c=0;
 LeoPhotosCredentialRecord *r=0;OSSerialize *serialized=0;
 do{
  if(closed||leo_photos_initialize_manifest_authority()){result=kIOReturnNotReady;break;}
  p=proc_find((pid_t)t.val[5]);if(!p)break;c=kauth_cred_proc_ref(p);
  if(OSDictionary *own=status_bar_poster(p,c,&t)){
   serialized=OSSerialize::withCapacity(256);
   if(!serialized||!own->serialize(serialized)){own->release();result=kIOReturnNoMemory;break;}
   own->release();unsigned bytes=serialized->getLength();
   a->structureOutputSize=bytes;
   if(!bytes||bytes>capacity){result=kIOReturnNoSpace;break;}
   memcpy(a->structureOutput,serialized->text(),bytes);result=kIOReturnSuccess;break;
  }
  r=copy_record(c);
  if(!r||!live(p,c,r,&t))break;
  serialized=OSSerialize::withCapacity(2048);if(!serialized){result=kIOReturnNoMemory;break;}
  if(!r->dictionary->serialize(serialized)){result=kIOReturnNoMemory;break;}
  unsigned length=serialized->getLength();if(!length||length>65536){result=kIOReturnNoSpace;break;}
  if(length>capacity){a->structureOutputSize=length;result=kIOReturnNoSpace;break;}
  if(!live(p,c,r,&t))break;memcpy(a->structureOutput,serialized->text(),length);
  if(!stable(p,c,r,&t)){bzero(a->structureOutput,length);break;}
  a->structureOutputSize=length;result=kIOReturnSuccess;
 }while(false);
 if(serialized)serialized->release();if(r)r->release();if(c)kauth_cred_unref(&c);if(p)proc_rele(p);
 IOLockUnlock(gate);return result;
}
IOReturn AppleMobileFileIntegrity::newUserClient(task_t task,void *security,UInt32 type,
 OSDictionary *properties,IOUserClient **handler)
{
 if(!handler)return kIOReturnBadArgument;*handler=0;
 if(type||leo_photos_initialize_manifest_authority())return kIOReturnNotReady;
 AppleMobileFileIntegrityUserClient *client=new AppleMobileFileIntegrityUserClient;if(!client)return kIOReturnNoMemory;
 if(!client->initWithTask(task,security,type,properties)){client->release();return kIOReturnNoMemory;}
 if(!client->attach(this)){client->release();return kIOReturnError;}
 if(!client->start(this)){client->detach(this);client->release();return kIOReturnError;}
 *handler=client;return kIOReturnSuccess;
}
extern "C" int ios6leo_photos_integrity_publish_if_ready(void)
{
 if(!gStartupLock)return ENOTSUP;
 IOLockLock(gStartupLock);
 int result=ENOTSUP;
 do{
  if(gService){result=leo_photos_initialize_manifest_authority();break;}
  if(!gPendingParent||!gRegistered||gSlot<0||leo_photos_integrity_ready()!=1)break;
  if(!gLock||!gCleanup){result=ENOMEM;break;}
  AppleMobileFileIntegrity *service=new AppleMobileFileIntegrity;
  if(!service){result=ENOMEM;break;}
  if(!service->init()||!service->attach(gPendingParent)){service->release();result=EINVAL;break;}
  if(!service->start(gPendingParent)){service->detach(gPendingParent);service->release();break;}
  gService=service;OSMemoryBarrier();service->registerService();result=0;
  IOLog("Leo Photos: scoped original-manifest metadata published after runtime attestation; no CMS/TCC grants\n");
 }while(false);
 IOLockUnlock(gStartupLock);return result;
}
extern "C" int ios6leo_photos_integrity_start(IOService *parent)
{
 /* Called once by platform boot initialization; no file/rootfs access here. */
 if(!parent||!gRegistered||gSlot<0)return ENOTSUP;
 if(!gStartupLock){gStartupLock=IOLockAlloc();if(!gStartupLock)return ENOMEM;}
 IOLockLock(gStartupLock);
 if(!gLock)gLock=IOSimpleLockAlloc();
 if(!gCleanup)gCleanup=thread_call_allocate_with_priority(cleanup_records,0,THREAD_CALL_PRIORITY_KERNEL);
 if(!gLock||!gCleanup){IOLockUnlock(gStartupLock);return ENOMEM;}
 if(!gPendingParent){parent->retain();gPendingParent=parent;}
 bool same=gPendingParent==parent;
 IOLockUnlock(gStartupLock);
 return same?ios6leo_photos_integrity_publish_if_ready():EINVAL;
}
#endif
