"""Exercise the actual attribute API: receive-right validation remains mandatory."""
from pathlib import Path
import subprocess,tempfile,unittest
SOURCE=Path(__file__).resolve().parents[3]/'xnu/osfmk/ipc/mach_port.c'
class TempOwnerTest(unittest.TestCase):
 def test_attribute_rights_and_scope(self):
  s=SOURCE.read_text();start=s.index('kern_return_t\nmach_port_set_attributes(');s=s[start:];s=s[:s.index('\n}')+2]
  pre=r"""
#include <assert.h>
#include <stdint.h>
typedef int kern_return_t;typedef int ipc_space_t;typedef uint32_t mach_port_name_t;typedef int *mach_port_info_t;typedef unsigned mach_msg_type_number_t;typedef int *ipc_port_t;
typedef struct { unsigned mpl_qlimit; } mach_port_limits_t;
#define IS_NULL 0
#define KERN_SUCCESS 0
#define KERN_INVALID_TASK 16
#define KERN_INVALID_ARGUMENT 4
#define KERN_INVALID_RIGHT 17
#define KERN_INVALID_NAME 15
#define KERN_FAILURE 5
#define KERN_INVALID_VALUE 18
#define MACH_PORT_LIMITS_INFO 1
#define MACH_PORT_DNREQUESTS_SIZE 3
#define MACH_PORT_TEMPOWNER 4
#define MACH_PORT_LIMITS_INFO_COUNT 1
#define MACH_PORT_DNREQUESTS_SIZE_COUNT 1
#define MACH_PORT_QLIMIT_MAX 16
#define MACH_PORT_VALID(n) ((n)!=0 && (n)!=UINT32_MAX)
static int object,translations,locks,unlocks;
static int ipc_port_translate_receive(int space,uint32_t name,int **p) {translations++;if(space==2)return KERN_INVALID_TASK;if(name==3)return KERN_INVALID_NAME;if(name==4)return KERN_INVALID_RIGHT;*p=&object;locks++;return 0;}
static void ip_unlock(int *p){assert(p==&object && locks==unlocks+1);unlocks++;}
#define ip_messages dummy
#define ipc_mqueue_set_qlimit(a,b) ((void)(b))
static int ipc_port_request_grow(int *p,int n){(void)n;ip_unlock(p);return 0;}
"""
  main=r"""
int main(void){int inline_info=123;
assert(mach_port_set_attributes(0,1,4,0,0)==KERN_INVALID_TASK);
#if BOARD_CONFIG_QSD8250_LEO
assert(mach_port_set_attributes(1,1,4,0,0)==0);assert(locks==1 && unlocks==1);
assert(mach_port_set_attributes(1,1,4,&inline_info,0)==0);assert(locks==2 && unlocks==2);
assert(mach_port_set_attributes(1,0,4,0,0)==KERN_INVALID_RIGHT);
assert(mach_port_set_attributes(1,UINT32_MAX,4,0,0)==KERN_INVALID_RIGHT);
assert(mach_port_set_attributes(2,1,4,0,0)==KERN_INVALID_TASK);
assert(mach_port_set_attributes(1,3,4,0,0)==KERN_INVALID_NAME);
assert(mach_port_set_attributes(1,4,4,0,0)==KERN_INVALID_RIGHT);
int t=translations;assert(mach_port_set_attributes(1,1,4,&inline_info,1)==KERN_INVALID_ARGUMENT);assert(translations==t);
#else
assert(mach_port_set_attributes(1,1,4,&inline_info,0)==KERN_INVALID_ARGUMENT);assert(translations==0);
#endif
assert(mach_port_set_attributes(1,1,99,0,0)==KERN_INVALID_ARGUMENT);assert(locks==unlocks);return 0;}
"""
  with tempfile.TemporaryDirectory() as tmp:
   c=Path(tmp)/'api.c';e=Path(tmp)/'api';c.write_text(pre+s+main)
   for leo in (1,0):
    subprocess.run(['cc','-std=c99','-DBOARD_CONFIG_QSD8250_LEO='+str(leo),str(c),'-o',str(e)],check=True)
    subprocess.run([str(e)],check=True)
if __name__=='__main__':unittest.main()
