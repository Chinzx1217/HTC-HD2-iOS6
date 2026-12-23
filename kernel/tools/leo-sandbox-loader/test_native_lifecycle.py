"""Actual native lifecycle with confined host VM/kmod-machine-code boundaries.

Synthetic Mach-O metadata only: no donor bytes, real MAC registration, native
Thumb execution, security activation or Sandbox permission decisions.
"""
from pathlib import Path
import os,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
SOURCE=ROOT/'xnu/security/leo_photos_sandbox.c'
PRELUDE=r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <CommonCrypto/CommonDigest.h>
typedef int kern_return_t;typedef uint64_t vm_map_offset_t,vm_map_size_t,vm_object_offset_t;
typedef uintptr_t vm_offset_t;typedef void *vm_object_t;typedef void *vm_map_t;
#define KERN_SUCCESS 0
#define VM_FLAGS_FIXED 0
#define VM_OBJECT_NULL ((void*)0)
#define FALSE 0
#define TRUE 1
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
#define VM_PROT_EXECUTE 4
#define VM_PROT_ALL 7
#define VM_INHERIT_NONE 2
static vm_map_t kernel_map=(void*)1;
#pragma pack(push,4)
typedef struct {uint32_t next_addr;int32_t info_version;uint32_t id;uint8_t name[64],version[64];int32_t reference_count;uint32_t reference_list_addr,address,size,hdr_size,start_addr,stop_addr;} kmod_info_32_v1_t;
#pragma pack(pop)
struct leo_sb_segment {uint32_t address,size,maxprot,initprot;};
struct leo_sb_module {const char *name;const uint8_t *bytes;uint32_t size,base,kmod,start,stop;const struct leo_sb_segment *segments;uint32_t segment_count;const uint32_t *initializers;uint32_t initializer_count;const uint32_t *finalizers;uint32_t finalizer_count;};
static uint8_t leo_sb_bytes_0[45056],leo_sb_bytes_1[16384];
static struct leo_sb_segment leo_sb_segments_0[]={{0xf1000000,0x9000,5,5},{0xf1009000,0x1000,3,3},{0xf100a000,0x1000,3,3}};
static struct leo_sb_segment leo_sb_segments_1[]={{0xf1010000,0x2000,5,5},{0xf1012000,0x1000,3,3},{0xf1013000,0x1000,3,3}};
static uint32_t leo_sb_init_0[1],leo_sb_init_1[1],leo_sb_fini_0[1],leo_sb_fini_1[1];
static struct leo_sb_module leo_sb_generated_modules[]={
 {"Sandbox",leo_sb_bytes_0,45056,0xf1000000,0xf1009888,0xf10075e9,0xf1007631,leo_sb_segments_0,3,leo_sb_init_0,0,leo_sb_fini_0,0},
 {"AppleMatch",leo_sb_bytes_1,16384,0xf1010000,0xf1012014,0xf1011f2d,0xf1011f75,leo_sb_segments_1,3,leo_sb_init_1,0,leo_sb_fini_1,0}};
static uint32_t leo_sb_generated_module_count=2,leo_sb_generated_start_order[]={1,0};
static uint8_t leo_sb_generated_module_sha256[2][32];
static int host_ready=1,host_authority,host_bindings=1,host_maps,host_wires,host_protects,host_flushes,host_invalidates,host_hashes,host_starts,host_reentry;
static int host_fail_map,host_wrong_map,host_fail_wire,host_fail_protect,host_hash_error,host_copy_corrupt,host_start_fail,host_ready_lost,host_binding_lost,host_authority_lost,host_ready_after_start;
static unsigned host_started[2];
struct HostMapping {uint32_t base,size;uint8_t *bytes;int wired;};static struct HostMapping host_mapping[2];
static int leo_photos_integrity_ready(void){return host_ready;}
static int leo_photos_initialize_manifest_authority(void){static unsigned calls;calls++;return host_authority||(host_authority_lost&&calls>1);}
static int leo_sb_generated_bindings_match(void){static unsigned calls;calls++;return host_bindings&&!(host_binding_lost&&calls>1);}
static int OSCompareAndSwap(uint32_t a,uint32_t b,volatile uint32_t *p){return __sync_bool_compare_and_swap(p,a,b);}
static void OSMemoryBarrier(void){__sync_synchronize();}
static void *host_address(const void *p,size_t n){uintptr_t a=(uintptr_t)p;unsigned i;for(i=0;i<2;i++)if(host_mapping[i].bytes&&a>=host_mapping[i].base&&a-host_mapping[i].base<=host_mapping[i].size&&n<=host_mapping[i].size-(a-host_mapping[i].base))return host_mapping[i].bytes+a-host_mapping[i].base;return (void*)p;}
static void *host_memcpy(void *d,const void *s,size_t n){void *actual=host_address(d,n);__builtin_memcpy(actual,host_address(s,n),n);if(host_copy_corrupt&&actual!=d)((uint8_t*)actual)[17]^=1;return d;}
static int leo_photos_integrity_sha256(const void *p,size_t n,unsigned char out[32]){host_hashes++;if(host_hash_error&&host_hashes==host_hash_error)return EIO;assert(CC_SHA256(host_address(p,n),(CC_LONG)n,out));if(host_ready_lost&&host_hashes>=4)host_ready=0;return 0;}
static kern_return_t vm_map_enter(vm_map_t m,vm_map_offset_t *a,vm_map_size_t z,vm_map_offset_t mask,int flags,vm_object_t object,vm_object_offset_t off,int copy,int prot,int maxprot,int inherit){int i=host_maps++;assert(m==kernel_map&&i<2&&mask==0&&flags==VM_FLAGS_FIXED&&!object&&!off&&!copy&&prot==3&&maxprot==7&&inherit==VM_INHERIT_NONE);assert(*a==(i?0xf1010000U:0xf1000000U)&&z==(i?16384U:45056U));if(host_fail_map==i+1)return ENOMEM;if(host_wrong_map)*a+=0x1000;host_mapping[i].base=(uint32_t)*a;host_mapping[i].size=(uint32_t)z;host_mapping[i].bytes=calloc(1,(size_t)z);assert(host_mapping[i].bytes);return 0;}
static kern_return_t vm_map_wire(vm_map_t m,vm_map_offset_t a,vm_map_offset_t b,int prot,int user){int i=host_wires++;assert(m==kernel_map&&i<2&&a==host_mapping[i].base&&b-a==host_mapping[i].size&&prot==3&&!user);if(host_fail_wire==i+1)return ENOMEM;host_mapping[i].wired=1;return 0;}
static kern_return_t vm_map_protect(vm_map_t m,vm_map_offset_t a,vm_map_offset_t b,int prot,int max){unsigned module=(host_protects/6),segment=(host_protects%6)/2;const struct leo_sb_segment *s=module?&leo_sb_segments_1[segment]:&leo_sb_segments_0[segment];assert(m==kernel_map&&module<2&&a==s->address&&b-a==s->size&&prot==(int)(max?s->maxprot:s->initprot));assert(max==(host_protects%2));host_protects++;if(host_fail_protect==host_protects)return EACCES;return 0;}
static void flush_dcache(vm_offset_t a,unsigned n,int phys){unsigned i=(unsigned)host_flushes++;assert(!phys&&i<2&&a==host_mapping[i].base&&n==host_mapping[i].size&&host_mapping[i].wired);}
static void invalidate_icache(vm_offset_t a,unsigned n,int phys){unsigned i=(unsigned)host_invalidates++;assert(!phys&&i<2&&a==host_mapping[i].base&&n==host_mapping[i].size);}
#define memcpy host_memcpy
int leo_photos_sandbox_start(void);
static kern_return_t leo_sb_invoke_start(const struct leo_sb_module *m){unsigned i=host_starts?0:1;kmod_info_32_v1_t ki;assert(host_starts<2&&m==&leo_sb_generated_modules[i]);assert(host_protects==12&&host_flushes==2&&host_invalidates==2&&host_hashes>=4);memcpy(&ki,(const void*)(uintptr_t)m->kmod,sizeof(ki));assert(ki.address==m->base&&ki.start_addr==m->start);host_started[host_starts++]=i;if(host_ready_after_start==host_starts)host_ready=0;if(host_reentry)assert(leo_photos_sandbox_start()!=0);return host_start_fail==host_starts?EIO:0;}
'''
MAIN=r'''
#undef memcpy
static void put32(uint8_t *p,uint32_t v){__builtin_memcpy(p,&v,4);}
static void setup(void){unsigned i,j;for(i=0;i<2;i++){struct leo_sb_module *m=&leo_sb_generated_modules[i];uint8_t *b=(uint8_t*)m->bytes;uint32_t at=28;const struct leo_sb_segment *s=m->segments;kmod_info_32_v1_t ki={0};put32(b,0xfeedface);put32(b+4,12);put32(b+12,11);put32(b+16,3);put32(b+20,168);for(j=0;j<3;j++){put32(b+at,1);put32(b+at+4,56);strcpy((char*)b+at+8,j==0?"__TEXT":j==1?"__DATA":"__LINKEDIT");put32(b+at+24,s[j].address);put32(b+at+28,s[j].size);put32(b+at+32,s[j].address-m->base);put32(b+at+36,s[j].size);put32(b+at+40,s[j].maxprot);put32(b+at+44,s[j].initprot);at+=56;}ki.info_version=1;ki.id=UINT32_MAX;strcpy((char*)ki.name,i?"com.apple.kext.Match":"com.apple.security.sandbox");strcpy((char*)ki.version,i?"1.0.0d1":"1.0");ki.reference_count=-1;ki.address=m->base;ki.size=m->size;ki.start_addr=m->start;ki.stop_addr=m->stop;__builtin_memcpy(b+m->kmod-m->base,&ki,sizeof(ki));assert(CC_SHA256(b,m->size,leo_sb_generated_module_sha256[i]));}}
static void rehash(unsigned i){struct leo_sb_module *m=&leo_sb_generated_modules[i];assert(CC_SHA256(m->bytes,m->size,leo_sb_generated_module_sha256[i]));}
int main(int argc,char **argv){int result,again;unsigned i;const char *mode;assert(argc==2);mode=argv[1];setup();
 if(!strcmp(mode,"ready"))host_ready=0;
 else if(!strcmp(mode,"authority"))host_authority=1;
 else if(!strcmp(mode,"binding"))host_bindings=0;
 else if(!strcmp(mode,"count"))leo_sb_generated_module_count=1;
 else if(!strcmp(mode,"order"))leo_sb_generated_start_order[0]=0;
 else if(!strcmp(mode,"base"))leo_sb_generated_modules[1].base+=4096;
 else if(!strcmp(mode,"size"))leo_sb_generated_modules[1].size=UINT32_MAX;
 else if(!strcmp(mode,"null_bytes"))leo_sb_generated_modules[1].bytes=0;
 else if(!strcmp(mode,"null_segments"))leo_sb_generated_modules[1].segments=0;
 else if(!strcmp(mode,"segments"))leo_sb_generated_modules[1].segment_count=UINT32_MAX;
 else if(!strcmp(mode,"segment_bounds"))leo_sb_segments_1[2].size=UINT32_MAX;
 else if(!strcmp(mode,"segment_prot"))leo_sb_segments_1[0].maxprot=7;
 else if(!strcmp(mode,"kmod_descriptor"))leo_sb_generated_modules[1].kmod=0xfffffff0;
 else if(!strcmp(mode,"start_descriptor"))leo_sb_generated_modules[1].start+=2;
 else if(!strcmp(mode,"initializers"))leo_sb_generated_modules[0].initializer_count=1;
 else if(!strcmp(mode,"finalizers"))leo_sb_generated_modules[1].finalizer_count=1;
 else if(!strcmp(mode,"kmod_bytes")){put32(leo_sb_bytes_1+0x2014+148,0xf1000000);rehash(1);}
 else if(!strcmp(mode,"mach_bounds")){put32(leo_sb_bytes_1+20,UINT32_MAX);rehash(1);}
 else if(!strcmp(mode,"mach_segments")){put32(leo_sb_bytes_1+28+40,7);rehash(1);}
 else if(!strcmp(mode,"source_hash"))leo_sb_bytes_1[2048]^=1;
 else if(!strcmp(mode,"hash_error"))host_hash_error=2;
 else if(!strcmp(mode,"first_map"))host_fail_map=1;
 else if(!strcmp(mode,"second_map"))host_fail_map=2;
 else if(!strcmp(mode,"wrong_map"))host_wrong_map=1;
 else if(!strcmp(mode,"wire"))host_fail_wire=2;
 else if(!strcmp(mode,"copy_hash"))host_copy_corrupt=1;
 else if(!strcmp(mode,"protect"))host_fail_protect=11;
 else if(!strcmp(mode,"ready_lost"))host_ready_lost=1;
 else if(!strcmp(mode,"binding_lost"))host_binding_lost=1;
 else if(!strcmp(mode,"authority_lost"))host_authority_lost=1;
 else if(!strcmp(mode,"applematch_start"))host_start_fail=1;
 else if(!strcmp(mode,"sandbox_start"))host_start_fail=2;
 else if(!strcmp(mode,"ready_after_applematch"))host_ready_after_start=1;
 else if(!strcmp(mode,"ready_after_sandbox"))host_ready_after_start=2;
 else if(!strcmp(mode,"reentry"))host_reentry=1;
 else assert(!strcmp(mode,"success"));
 result=leo_photos_sandbox_start();again=leo_photos_sandbox_start();assert(again!=0);
 if(!strcmp(mode,"success")||!strcmp(mode,"reentry")){assert(!result&&host_starts==2&&host_started[0]==1&&host_started[1]==0&&host_maps==2&&host_wires==2&&host_protects==12);}
 else {assert(result!=0);if(host_start_fail)assert(host_starts==host_start_fail);else if(host_ready_after_start)assert(host_starts==host_ready_after_start);else assert(!host_starts);}
 if(!host_fail_map&&!host_wrong_map&&!host_fail_wire&&!host_copy_corrupt&&!host_fail_protect&&!host_ready_lost&&!host_binding_lost&&!host_authority_lost&&!host_start_fail&&!host_ready_after_start&&strcmp(mode,"success")&&strcmp(mode,"reentry"))assert(!host_maps);
 /* Only the host harness frees its private backing after the whole process
  * contract is checked. Production has no unwire/remove/unload path. */
 for(i=0;i<2;i++){if(host_mapping[i].bytes)assert(host_mapping[i].size&&host_mapping[i].base);free(host_mapping[i].bytes);}
 puts(mode);return 0;}
'''
class NativeLifecycleTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=None;cls.missing=not SOURCE.exists()
  if cls.missing:return
  text=SOURCE.read_text();body=text.split('/* LEO_SB_NATIVE_BEGIN */')[1].split('/* LEO_SB_NATIVE_END */')[0]
  begin=body.index('/* LEO_SB_INVOKE_BEGIN */');end=body.index('/* LEO_SB_INVOKE_END */')+len('/* LEO_SB_INVOKE_END */')
  body=body[:begin]+body[end:]
  cls.native_body=body
  cls.tmp=tempfile.TemporaryDirectory(prefix='leo-sandbox-native-');p=Path(cls.tmp.name)
  (p/'native.c').write_text(PRELUDE+body+MAIN);cls.exe=p/'native'
  run=subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations','-Wno-unused-variable','-Wno-unused-function','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(p/'native.c'),'-o',str(cls.exe)],capture_output=True,text=True)
  if run.returncode:raise AssertionError(run.stdout+run.stderr)
 @classmethod
 def tearDownClass(cls):
  if cls.tmp:cls.tmp.cleanup()
 def run_cases(self,*cases):
  self.assertFalse(self.missing,'native bounded allocation/protection/start lifecycle is missing')
  for name in cases:
   with self.subTest(case=name):
    r=subprocess.run([str(self.exe),name],capture_output=True,text=True)
    self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_real_lifecycle_fixed_mapping_protection_cache_and_dependency_start_order(self):self.run_cases('success','reentry')
 def test_readiness_authority_and_real_binding_fail_before_mapping(self):self.run_cases('ready','authority','binding')
 def test_bounded_exact_metadata_and_no_cpp_initializers(self):self.run_cases('count','order','base','size','null_bytes','null_segments','segments','segment_bounds','segment_prot','kmod_descriptor','start_descriptor','initializers','finalizers','kmod_bytes','mach_bounds','mach_segments')
 def test_real_sha256_rejects_source_changes_or_hash_error_before_mapping(self):self.run_cases('source_hash','hash_error')
 def test_partial_mapping_copy_wire_and_protection_errors_never_start_or_retry(self):self.run_cases('first_map','second_map','wrong_map','wire','copy_hash','protect')
 def test_loss_of_runtime_authority_or_binding_after_copy_never_starts(self):self.run_cases('ready_lost','binding_lost','authority_lost')
 def test_native_start_failures_stop_dependency_chain_without_unloading(self):self.run_cases('applematch_start','sandbox_start','ready_after_applematch','ready_after_sandbox')
 @unittest.skipUnless(os.environ.get('LEO_SANDBOX_NATIVE_PAYLOAD'),'set private generated payload for original-module validation')
 def test_actual_private_generated_images_pass_native_metadata_and_copy_digest_checks(self):
  self.assertFalse(self.missing,'native lifecycle missing')
  payload=Path(os.environ['LEO_SANDBOX_NATIVE_PAYLOAD']).read_text()
  arrays=payload[payload.index('static const uint8_t leo_sb_bytes_0'):payload.index('extern const unsigned char leo_sb_symbol_0')]
  digest=payload[payload.index('static const uint8_t leo_sb_generated_module_sha256'):]
  prelude=PRELUDE[:PRELUDE.index('static uint8_t leo_sb_bytes_0')]+arrays+digest+PRELUDE[PRELUDE.index('static int host_ready'):]
  main="int main(void){unsigned i;assert(!leo_photos_sandbox_start());assert(host_starts==2&&host_started[0]==1&&host_started[1]==0&&host_protects==12);assert(leo_photos_sandbox_start()!=0);for(i=0;i<2;i++)free(host_mapping[i].bytes);return 0;}\n"
  with tempfile.TemporaryDirectory(prefix='leo-sandbox-original-native-') as directory:
   p=Path(directory);source=p/'native.c';source.write_text(prelude+self.native_body+main)
   compile=subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(source),'-o',str(p/'native')],capture_output=True,text=True)
   self.assertEqual(compile.returncode,0,compile.stdout+compile.stderr)
   run=subprocess.run([str(p/'native')],capture_output=True,text=True)
   self.assertEqual(run.returncode,0,run.stdout+run.stderr)

if __name__=='__main__':unittest.main()
