"""Exercise actual XNU IPC conversion bodies: name rights cannot control tasks."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
def body(source,name):
 start=source.index('\n'+name+'(');brace=source.index('{',start);depth=1;end=brace+1
 while depth:
  if source[end]=='{':depth+=1
  elif source[end]=='}':depth-=1
  end+=1
 return source[start+1:end]
class TaskNameBoundaryTests(unittest.TestCase):
 def test_native_task_name_right_never_converts_to_task_control(self):
  source=(ROOT/'xnu/osfmk/kern/ipc_tt.c').read_text()
  program=r'''
#include <assert.h>
#include <stddef.h>
struct Task; struct Port {int active,kind;struct Task*ip_kobject;};
typedef struct Port*ipc_port_t;
struct Task {ipc_port_t itk_nself;int refs;};
typedef struct Task*task_t;typedef task_t task_name_t;
#define TASK_NULL NULL
#define TASK_NAME_NULL NULL
#define IP_NULL NULL
#define IKOT_TASK 1
#define IKOT_TASK_NAME 2
#define IP_VALID(p) ((p)!=NULL)
#define ip_active(p) ((p)->active)
#define ip_kotype(p) ((p)->kind)
static int port_locks,task_locks;
static void ip_lock(ipc_port_t p){assert(p);++port_locks;}
static void ip_unlock(ipc_port_t p){assert(p);--port_locks;}
static void itk_lock(task_t p){assert(p);++task_locks;}
static void itk_unlock(task_t p){assert(p);--task_locks;}
static void task_reference_internal(task_t t){++t->refs;}
static void task_name_deallocate(task_t t){--t->refs;}
static ipc_port_t ipc_port_make_send(ipc_port_t p){return p;}
'''
  for typ,name in [('task_t','convert_port_to_task'),('task_name_t','convert_port_to_task_name'),('ipc_port_t','convert_task_name_to_port')]:program+='\n'+typ+'\n'+body(source,name)+'\n'
  program+=r'''
int main(void){struct Task t={0};struct Port control={1,IKOT_TASK,&t},name={1,IKOT_TASK_NAME,&t},other={1,999,&t};t.itk_nself=&name;
assert(convert_port_to_task(&name)==TASK_NULL&&t.refs==0);
assert(convert_port_to_task_name(&name)==&t&&t.refs==1);
assert(convert_task_name_to_port(&t)==&name&&t.refs==0);
assert(convert_port_to_task(&control)==&t&&t.refs==1);--t.refs;
assert(convert_port_to_task_name(&control)==&t&&t.refs==1);--t.refs;
assert(convert_port_to_task(&other)==TASK_NULL);
assert(convert_port_to_task_name(&other)==TASK_NAME_NULL);
name.active=0;assert(convert_port_to_task_name(&name)==TASK_NAME_NULL);
assert(convert_port_to_task(NULL)==TASK_NULL&&convert_port_to_task_name(NULL)==TASK_NAME_NULL);
t.itk_nself=NULL;t.refs=1;assert(convert_task_name_to_port(&t)==IP_NULL&&t.refs==0);
assert(port_locks==0&&task_locks==0);return 0;}
'''
  with tempfile.TemporaryDirectory(prefix='leo-task-name-') as td:
   p=Path(td);(p/'t.c').write_text(program)
   subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'t.c'),'-o',str(p/'t')],check=True)
   subprocess.run([str(p/'t')],check=True)
if __name__=='__main__':unittest.main()
