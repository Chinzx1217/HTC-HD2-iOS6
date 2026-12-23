"""Exercise production exec publication with a deliberately noncoherent cache model.

This proves call ordering/scope and checks the actual ARM instruction sequence;
it cannot model Scorpion's physical caches or establish a hardware crash cause.
"""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
def function(s,sig):
 start=s.index(sig);opening=s.index('{',start);depth=1;end=opening+1
 while depth:depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[start:end]
class ExecPublicationTests(unittest.TestCase):
 def test_actual_helper_orders_clean_before_instruction_invalidate(self):
  s=(ROOT/'xnu/osfmk/arm/pmap.c').read_text()
  self.assertIn('static void leo_exec_sync(',s,'no executable publication cache contract')
  helper=function(s,'static void leo_exec_sync(')
  code=r'''
#include <stdint.h>
#include <assert.h>
typedef unsigned ppnum_t;typedef unsigned vm_prot_t;typedef unsigned uintptr_t_;typedef unsigned vm_offset_t;
struct pmap{int unused;};typedef struct pmap*pmap_t;
#define VM_PROT_EXECUTE 4
#define PAGE_SHIFT 12
#define PAGE_SIZE 4096
static struct pmap kernel,user;static pmap_t kernel_pmap=&kernel;
static int pmap_initialized,cleaned,invalidated,stale=1,locked=1;
static int pmap_valid_page(ppnum_t pn){return pn==5;}
static unsigned phys_to_virt(unsigned p){assert(p==5*PAGE_SIZE);return p+0x80000000U;}
static void arm_dcache_wb_range(unsigned p,int n){assert(locked&&p==0x80005000U&&n==4096);++cleaned;}
static void arm_icache_publish_all(void){assert(cleaned&&!invalidated);++invalidated;stale=0;}
'''+helper+r'''
int main(void){leo_exec_sync(&user,5,4);assert(stale&&!cleaned);pmap_initialized=1;leo_exec_sync(kernel_pmap,5,4);leo_exec_sync(&user,5,3);leo_exec_sync(&user,6,4);assert(stale&&!cleaned);
leo_exec_sync(&user,5,5);assert(!stale&&cleaned==1&&invalidated==1);return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.c').write_text(code);subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
   for old,new in [('arm_dcache_wb_range','/* arm_dcache_wb_range */ fake_clean'),('arm_icache_publish_all();','/* no instruction invalidation */;')]:
    mutation=helper.replace(old,new)
    if 'fake_clean' in mutation:mutation=mutation.replace('/* arm_dcache_wb_range */ fake_clean','fake_clean')
    mutated=code.replace(helper,mutation).replace('static void arm_dcache_wb_range','static void fake_clean(unsigned p,int n){(void)p;(void)n;}\nstatic void arm_dcache_wb_range') if 'fake_clean' in mutation else code.replace(helper,mutation)
    (p/'mutant.c').write_text(mutated);subprocess.run(['cc','-std=c99',str(p/'mutant.c'),'-o',str(p/'mutant')],check=True);x=subprocess.run([str(p/'mutant')],capture_output=True);self.assertNotEqual(x.returncode,0)
 def test_all_leo_enter_success_paths_publish_before_pte(self):
  s=(ROOT/'xnu/osfmk/arm/pmap.c').read_text();body=function(s,'static kern_return_t leo_enter(')
  # Every direct PTE publication, including same-PN, must pass the helper.
  self.assertEqual(body.count('*pte=leo_pte_build(map,va,pn,prot,wired);'),3)
  self.assertEqual(body.count('leo_exec_sync(map,pn,prot);*pte=leo_pte_build(map,va,pn,prot,wired);'),3)
 def test_real_arm_barriers_do_not_discard_data_cache(self):
  s=(ROOT/'xnu/osfmk/arm/armv/cpufunc-v7.s').read_text();self.assertIn('ENTRY(arm_icache_publish_all)',s)
  body=s.split('ENTRY(arm_icache_publish_all)',1)[1].split('END(arm_icache_publish_all)',1)[0]
  self.assertRegex(body,r'dsb[\s\S]+c7, c5, 0[\s\S]+c7, c5, 6[\s\S]+dsb[\s\S]+isb')
  self.assertNotIn('c7, c6',body);self.assertNotIn('c7, c14',body)
if __name__=='__main__':unittest.main()
