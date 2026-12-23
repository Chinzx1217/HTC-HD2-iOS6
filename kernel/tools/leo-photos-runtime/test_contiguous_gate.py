from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class ContiguousGateTests(unittest.TestCase):
 def test_actual_contiguous_mapping_requires_authenticated_page_for_scoped_execute(self):
  src=(ROOT/'xnu/osfmk/vm/vm_fault.c').read_text()
  start='static kern_return_t leo_photos_vm_contiguous_gate('
  self.assertTrue(start in src,"missing contiguous mapping guard")
  body=src[src.index(start):src.index('/* LEO_PHOTOS_VM_CONTIGUOUS_END */')]
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'t.c').write_text('''#include <assert.h>
typedef void*pmap_t;typedef int vm_prot_t;typedef int kern_return_t;
#define VM_PROT_EXECUTE 4
#define KERN_SUCCESS 0
#define KERN_CODESIGN_ERROR 99
static pmap_t kernel_pmap=(void*)1;
static int leo_photos_vm_pmap_protected(void*p){return p==(void*)3||p==(void*)4;}
'''+body+'''int main(void){
assert(leo_photos_vm_contiguous_gate((void*)2,4)==0);
assert(leo_photos_vm_contiguous_gate((void*)3,4)==99);
assert(leo_photos_vm_contiguous_gate((void*)4,5)==99);
assert(leo_photos_vm_contiguous_gate((void*)3,3)==0);
assert(leo_photos_vm_contiguous_gate(kernel_pmap,7)==0);return 0;}
''')
   subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'t.c'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
  branch=src[src.index('int superpage = (!object->pager_created'):src.index('/*\n\t * Unlock everything, and return',src.index('int superpage = (!object->pager_created'))]
  preceding=src[src.index('if (vm_map_lookup_entry(map, laddr, &entry) &&'):src.index('int superpage = (!object->pager_created')]
  self.assertIn('leo_photos_vm_contiguous_gate(caller_pmap ? caller_pmap : real_map->pmap, prot)',preceding)
  for cleanup in ['vm_map_verify_done(map, &version)','vm_map_unlock(real_map)','vm_fault_cleanup(object, top_page)','vm_object_deallocate(object)','goto done;']:
   self.assertIn(cleanup,preceding)
  self.assertEqual(branch.count('pmap_map_block('),2)
if __name__=='__main__':unittest.main()
