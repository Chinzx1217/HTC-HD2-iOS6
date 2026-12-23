"""Production Mach adapters retain real operations/results without unbounded logging."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
class VmLogBudgetTests(unittest.TestCase):
 def test_real_adapters_bound_context_and_backtrace_work(self):
  s=(ROOT/'xnu/osfmk/ipc/mach_kernelrpc.c').read_text();body=s[s.index('#define LEO_VM_DIAG_SAMPLE_LIMIT'):s.index('/* IOS7LEO_VM_END */')].rsplit('#endif',1)[0]
  code=r'''
#include <stdint.h>
#include <assert.h>
#include <stdarg.h>
#define VM_FLAGS_ANYWHERE 1
#define MACH_SEND_INVALID_DEST 15
#define KERN_INVALID_ARGUMENT 4
#define KERN_SUCCESS 0
typedef uint32_t mach_vm_offset_t;typedef uint32_t user_addr_t;
struct task {void *map,*bsd_info;};typedef struct task*task_t;
static struct task owner;static unsigned operations,contexts,backtraces,prints,refs;static int fail,fail_input,fail_output;static unsigned copies;
static int OSCompareAndSwap(unsigned old,unsigned next,volatile unsigned*p){return __sync_bool_compare_and_swap(p,old,next);}
static task_t current_task(void){return &owner;}
static task_t port_name_to_task(uint32_t p){assert(p==1);++refs;return &owner;}
static void task_deallocate(task_t t){assert(t==&owner&&refs);--refs;}
static int mach_vm_allocate(void*m,mach_vm_offset_t*a,unsigned size,unsigned flags){(void)m;(void)size;(void)flags;++operations;*a=0x1500000;return fail?5:0;}
static int mach_vm_deallocate(void*m,unsigned a,unsigned n){(void)m;(void)a;(void)n;++operations;return fail?5:0;}
static int mach_vm_protect(void*m,unsigned a,unsigned n,unsigned max,unsigned p){(void)m;(void)a;(void)n;(void)max;(void)p;++operations;return fail?5:0;}
static int copyin(user_addr_t a,char*b,unsigned n){(void)a;++copies;assert(n==8);if(fail_input)return 1;*(uint64_t*)b=0;return 0;}
static int copyout(const void*b,user_addr_t a,unsigned n){(void)a;(void)b;assert(n==8);return fail_output?42:0;}
static void ios6leo_user_ctx(uint32_t a[5]){++contexts;for(int i=0;i<5;i++)a[i]=0;}
static unsigned ios6leo_user_bt(uint32_t*a,unsigned n){++backtraces;for(unsigned i=0;i<n;i++)a[i]=0;return 0;}
static int proc_pid(void*p){(void)p;return 21;}
static int fake_printf(const char*f,...){(void)f;++prints;return 0;}
#define printf fake_printf
'''+body+r'''
int main(void){struct ios7leo_vm_allocate_wire a={1,2,0x100000,0,1};struct ios7leo_vm_deallocate_wire d={1,0x1500000,0,0x100000,0};struct ios7leo_vm_protect_wire p={1,0x1500000,0,0x100000,0,0,1};
for(unsigned i=0;i<1020;i++){fail=i>=1000;assert(ios7leo_vm_allocate(&a)==(fail?5:0));assert(ios7leo_vm_deallocate(&d)==(fail?5:0));assert(ios7leo_vm_protect(&p)==(fail?5:0));assert(!refs);}
assert(operations==3060);assert(prints==96);assert(contexts==64&&backtraces==64&&copies==1036);
unsigned before=operations;a.size_high=1;fail=0;assert(ios7leo_vm_allocate(&a)==KERN_INVALID_ARGUMENT&&!refs&&operations==before);a.size_high=0;fail_input=1;assert(ios7leo_vm_allocate(&a)==MACH_SEND_INVALID_DEST&&!refs&&operations==before);fail_input=0;fail_output=1;assert(ios7leo_vm_allocate(&a)==42&&!refs&&operations==before+1);assert(prints==96&&contexts==64&&backtraces==64);return 0;}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.c').write_text(code);subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
