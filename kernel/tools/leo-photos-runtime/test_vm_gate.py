from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class ActualVMGateTests(unittest.TestCase):
 def test_actual_vm_fault_guard_for_signed_cache_and_mach_jit_cases(self):
  src=(ROOT/'xnu/osfmk/vm/vm_fault.c').read_text()
  mark='static kern_return_t leo_photos_vm_page_gate('
  self.assertTrue(mark in src,'missing actual central VM guard')
  body=src[src.index(mark):src.index('/* LEO_PHOTOS_VM_GATE_END */')]
  head=r'''
#include <stdint.h>
#include <assert.h>
#include "leo_photos_page_policy.h"
#include "leo_photos_cache_identity.h"
typedef int kern_return_t;typedef void *pmap_t;typedef int vm_prot_t;
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
#define VM_PROT_EXECUTE 4
#define KERN_SUCCESS 0
#define KERN_CODESIGN_ERROR 99
struct Map{unsigned leo_photos_protected;};struct Thread{Map*map;};static Map map;static Thread thread={&map};static Thread*current_thread(){return &thread;}
struct Object{unsigned internal,code_signed;void*pager;uint64_t paging_offset;};struct Page{Object*object;uint64_t offset;unsigned cs_validated,cs_tainted,wpmapped;};typedef Page*vm_page_t;
static pmap_t kernel_pmap=(void*)1;static int kind=0,approved=0;static pmap_t protected_receiver=(void*)3;
static int leo_photos_vm_pmap_protected(void*p){return p==protected_receiver;}
static int leo_photos_runtime_dependency_pager(void*){return kind;}
static int leo_photos_vm_map_protected(Map*m){return m&&m->leo_photos_protected==1;}
static int leo_photos_runtime_page_cd_approved(void*,uint64_t){return approved;}
static int vnode_pager_get_object_cs_blobs(void*p,void**b){*b=p;return 0;}
'''
  tail=r'''
int main(){Object o={};Page p={&o,0,0,0,0};pmap_t user=(void*)2;
assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==0);
/* A foreign unprotected thread wiring/copying into a protected receiving pmap must reject unknown code. */
assert(leo_photos_vm_page_gate(&p,protected_receiver,VM_PROT_EXECUTE)==99);
map.leo_photos_protected=1;user=protected_receiver;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);
kind=1;approved=1;o.code_signed=1;p.cs_validated=1;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==0);
kind=0;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);kind=1;
assert(leo_photos_vm_page_gate(&p,user,VM_PROT_READ)==0);p.wpmapped=1;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);p.wpmapped=0;
p.cs_tainted=1;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);p.cs_tainted=0;
approved=0;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);
kind=2;o.code_signed=0;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==0);
p.cs_validated=0;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);p.cs_validated=1;
map.leo_photos_protected=0;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_WRITE)==99);
assert(leo_photos_vm_page_gate(&p,kernel_pmap,VM_PROT_WRITE)==0);
map.leo_photos_protected=1;p.offset=LEO_PHOTOS_CACHE_EXEC_BYTES;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);
kind=0;o.internal=1;assert(leo_photos_vm_page_gate(&p,user,VM_PROT_EXECUTE)==99);return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'t.cpp').write_text(head+body+tail);subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined','-I',str(ROOT/'xnu/bsd/sys'),str(p/'t.cpp'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
if __name__=='__main__':unittest.main()
