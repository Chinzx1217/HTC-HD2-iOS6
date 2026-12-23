from pathlib import Path
import re,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
DRIVER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class SurfaceMemoryTests(unittest.TestCase):
 def test_real_admission_keeps_vm_reserves_and_heap_cap(self):
  source=(DRIVER/'IOS7LeoDisplay.cpp').read_text()
  function=re.search(r'static bool ios7leo_memory_room\(uint32_t additional\)\n\{.*?\n\}',source,re.S).group()
  guard=DRIVER/'IOS7LeoSurfaceMemory.h'
  include='#include "IOS7LeoSurfaceMemory.h"\n' if guard.exists() else ''
  code='''#include <stdint.h>
#include <assert.h>
'''+include+'''
uint64_t sane_size=242221056;
unsigned vm_page_free_count=12346,vm_page_free_reserved=100,vm_page_free_target=576;
uint32_t primaryBytes=614400,offscreenHeapBytes=0;
'''+function+'''
int main(){
 // Recorded production failure: 48MiB free, 575KiB app snapshot, real reserve2.64MiB.
 assert(ios7leo_memory_room(593920));
 vm_page_free_count=676;assert(!ios7leo_memory_room(4096));
 vm_page_free_count=677;assert(!ios7leo_memory_room(4096));
 vm_page_free_count=678;assert(ios7leo_memory_room(4096));
 vm_page_free_count=965;assert(!ios7leo_memory_room(593920));
 vm_page_free_count=966;assert(ios7leo_memory_room(593920));
 vm_page_free_count=12346;offscreenHeapBytes=32*1024*1024;assert(!ios7leo_memory_room(4096));
 offscreenHeapBytes=0;assert(!ios7leo_memory_room(UINT32_MAX));
 vm_page_free_reserved=UINT32_MAX;vm_page_free_target=UINT32_MAX;assert(!ios7leo_memory_room(4096));
 sane_size=0;assert(!ios7leo_memory_room(0));
 sane_size=242221056;vm_page_free_reserved=100;vm_page_free_target=576;
 vm_page_free_count=678;assert(ios7leo_memory_room(1));assert(ios7leo_memory_room(4095));assert(!ios7leo_memory_room(4097));
 vm_page_free_count=679;assert(!ios7leo_memory_room(4097));vm_page_free_count=680;assert(ios7leo_memory_room(4097));
 vm_page_free_count=UINT32_MAX;
 offscreenHeapBytes=uint32_t(((sane_size>>12)>>3)*4096)-(primaryBytes+4096+65536)-4096;
 assert(ios7leo_memory_room(4096));assert(!ios7leo_memory_room(4097));
 ++offscreenHeapBytes;assert(!ios7leo_memory_room(4096));
 primaryBytes=UINT32_MAX;offscreenHeapBytes=UINT32_MAX;assert(!ios7leo_memory_room(UINT32_MAX));
 primaryBytes=614400;offscreenHeapBytes=0;vm_page_free_reserved=vm_page_free_target=0;
 vm_page_free_count=0;assert(!ios7leo_memory_room(1));vm_page_free_count=1;assert(!ios7leo_memory_room(1));
 vm_page_free_count=2;assert(ios7leo_memory_room(1));
}
'''
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-fsanitize=address,undefined','-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
