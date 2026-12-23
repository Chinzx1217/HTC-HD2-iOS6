"""The legacy ARM implicit-execute override must not turn protected heap RW into RWX."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class NXScopeTests(unittest.TestCase):
 def test_actual_override_preserves_explicit_nx_in_scoped_maps(self):
  source=(ROOT/'xnu/osfmk/vm/vm_map.c').read_text();start=source.index('\noverride_nx(');brace=source.index('{',start);depth=1;end=brace+1
  while depth:
   if source[end]=='{':depth+=1
   elif source[end]=='}':depth-=1
   end+=1
  code=r'''
#include <stdint.h>
#include <assert.h>
#define BOARD_CONFIG_QSD8250_LEO 1
#define VM_ABI_32 1
#define VM_ABI_64 2
#define VM_MEMORY_STACK 30
#define FALSE 0
struct Map {unsigned leo_photos_protected,is64,map_disallow_data_exec;};
typedef struct Map*vm_map_t;
static int allow_data_exec,allow_stack_exec;
static int vm_map_is_64bit(vm_map_t m){return m->is64;}
'''+ '\nint\n'+source[start+1:end]+r'''
int main(void){struct Map m={0};unsigned scope,abi,tag,allow,disallow;
for(scope=0;scope<3;scope++){for(abi=0;abi<2;abi++){for(tag=0;tag<2;tag++){for(allow=0;allow<4;allow++){for(disallow=0;disallow<2;disallow++){
 m.leo_photos_protected=scope;m.is64=abi;m.map_disallow_data_exec=disallow;allow_data_exec=allow;allow_stack_exec=allow;
 int want=scope?0:(allow&(abi?VM_ABI_64:VM_ABI_32));if(!tag)want=!!want&&!disallow;
 assert(override_nx(&m,tag?VM_MEMORY_STACK:0)==want);
}}}}}
return 0;}
'''
  with tempfile.TemporaryDirectory(prefix='leo-nx-scope-') as td:
   p=Path(td);(p/'t.c').write_text(code)
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'t.c'),'-o',str(p/'t')],check=True)
   subprocess.run([str(p/'t')],check=True)
if __name__=='__main__':unittest.main()
