#!/usr/bin/env python3
"""Run the actual ptrace C body with mocked native process/VM boundaries."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "xnu/bsd/kern/mach_process.c"
SHIM = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <string.h>
#define PT_DENY_ATTACH 1
#define PT_FORCEQUOTA 2
#define PT_TRACE_ME 3
#define PT_SIGEXC 4
#define PT_ATTACHEXC 5
#define PT_ATTACH 6
#define PT_DETACH 7
#define PT_KILL 8
#define PT_STEP 9
#define PT_CONTINUE 10
#define PT_THUPDATE 11
#define P_LTRACED 1
#define P_LNOATTACH 2
#define P_LSIGEXC 4
#define P_FORCEQUOTA 8
#define SSTOP 1
#define SRUN 2
#define SIGSTOP 1
#define SIGKILL 2
#define SIGSEGV 3
#define SIGCONT 4
#define NSIG 32
#define KERN_SUCCESS 0
#define THREAD_NULL NULL
#define PROC_NULL NULL
#define KAUTH_PROCESS_CANTRACE 0
#define SET(t,f) ((t)|=(f))
#define CLR(t,f) ((t)&=~(f))
#define ISSET(t,f) ((t)&(f))
#define AUDIT_ARG(...) ((void)0)
#define KERNEL_DEBUG_CONSTANT(...) ((void)0)
#define W_EXITCODE(a,b) (a)
#define CAST_MACH_PORT_TO_NAME(x) (x)
#define sigmask(x) (1U<<(x))
#define NOTYET 0
#define CONFIG_MACF 1

#ifndef __APPLE__
typedef uintptr_t user_addr_t;
#endif
typedef char *caddr_t;
typedef void *task_t;
typedef void *thread_t;
struct proc {int p_pid,p_lflag,p_flag,p_oppid,p_ppid,p_xstat,p_stat,sigwait;struct proc *p_pptr;task_t task;int protected,refs,locked;};
typedef struct proc *proc_t;
struct uthread {unsigned uu_siglist;};typedef struct uthread *uthread_t;
struct ptrace_args {int req,pid;user_addr_t addr;int data;};
static struct proc caller,target,parent;
static struct proc *initproc=&parent;
static struct uthread thread_info;
static int finds,releases,relaxes,reparents,signals,resumes,steps,protected_checks,auth_error;
static int is_suser=1;
static struct proc *current_proc(void){return &caller;}
static void proc_lock(proc_t p){assert(!p->locked);p->locked=1;}
static void proc_unlock(proc_t p){assert(p->locked);p->locked=0;}
static struct proc *proc_find(int pid){struct proc *p=NULL;finds++;if(pid==target.p_pid)p=&target;else if(pid==parent.p_pid)p=&parent;if(p)p->refs++;return p;}
static void proc_rele(proc_t p){assert(p->refs>0);p->refs--;releases++;}
static int leo_photos_runtime_protected_proc(proc_t p){assert(!p->locked);protected_checks++;return p->protected;}
static int leo_photos_runtime_forbid_cs_relax(proc_t p){return leo_photos_runtime_protected_proc(p);}
static int cs_allow_invalid(proc_t p){(void)p;relaxes++;return 1;}
static int is_suser(void);
static int host_is_suser(void){return is_suser;}
#define is_suser host_is_suser
static void OSBitOrAtomic(int v,int *p){*p|=v;}
static void exit1(proc_t p,int code,int32_t *ret){(void)p;(void)code;(void)ret;assert(0);}
static void thread_exception_return(void){assert(0);}
static void *proc_ucred(proc_t p){return p;}
static int kauth_authorize_process(void *c,int a,proc_t p,uintptr_t e,int b,int d){(void)c;(void)a;(void)p;(void)b;(void)d;*(int*)e=auth_error;return auth_error;}
static void proc_reparentlocked(proc_t p,proc_t pp,int a,int b){(void)a;(void)b;reparents++;p->p_pptr=pp;}
static int get_task_userstop(task_t t){(void)t;return 0;}
static void psignal(proc_t p,int signal){(void)p;(void)signal;signals++;}
static void task_resume(task_t t){(void)t;resumes++;}
static thread_t get_firstthread(task_t t){return t;}
static int thread_setsinglestep(thread_t t,int yes){(void)t;(void)yes;steps++;return 0;}
static void wakeup(caddr_t p){(void)p;}
static thread_t port_name_to_thread(uintptr_t p){return (void*)p;}
static void *get_bsdthread_info(thread_t t){(void)t;return &thread_info;}
static void thread_deallocate(thread_t t){(void)t;}
'''.replace('static int is_suser(void);\n', '')
TESTS = r'''
static void reset(void){memset(&caller,0,sizeof(caller));memset(&target,0,sizeof(target));memset(&parent,0,sizeof(parent));caller.p_pid=20;caller.p_ppid=10;parent.p_pid=10;target.p_pid=30;target.p_ppid=10;target.p_pptr=&parent;target.task=(void*)1;finds=releases=relaxes=reparents=signals=resumes=steps=protected_checks=auth_error=0;}
static int run(int req,int pid){struct ptrace_args args={req,pid,1,0};int32_t retval=0;return ptrace(&caller,&args,&retval);}
int main(void){int req;
 reset();caller.protected=1;assert(run(PT_TRACE_ME,0)==EPERM);assert(!caller.p_lflag&&!caller.p_oppid&&!finds&&!relaxes&&!caller.locked);
 reset();assert(!run(PT_TRACE_ME,0));assert(caller.p_lflag&P_LTRACED);assert(caller.p_oppid==10&&finds==1&&releases==1&&relaxes==2&&!parent.refs);
 for(req=PT_ATTACHEXC;req<=PT_THUPDATE;req++){struct ptrace_args args={req,30,1,0};int32_t retval=0;struct proc before;
  reset();target.protected=1;target.p_lflag=P_LTRACED;target.p_stat=SSTOP;target.p_pptr=&caller;memcpy(&before,&target,sizeof(target));
  assert(ptrace(&caller,&args,&retval)==EPERM);assert(args.req==req);assert(!memcmp(&target,&before,sizeof(target)));assert(finds==1&&releases==1&&!target.refs&&!relaxes&&!reparents&&!signals&&!resumes&&!steps&&!target.locked);
 }
 reset();assert(!run(PT_ATTACH,30));assert(target.p_lflag&P_LTRACED);assert(target.p_pptr==&caller&&finds==1&&releases==1&&relaxes==2&&signals==1&&!target.refs);
 reset();assert(!run(PT_ATTACHEXC,30));assert((target.p_lflag&(P_LTRACED|P_LSIGEXC))==(P_LTRACED|P_LSIGEXC));assert(releases==1&&!target.refs);
 reset();auth_error=EACCES;assert(run(PT_ATTACH,30)==EACCES);assert(!target.p_lflag&&releases==1&&!target.refs&&!relaxes);
 reset();assert(run(PT_ATTACH,999)==ESRCH);assert(finds==1&&!releases&&!relaxes);
 reset();assert(run(PT_ATTACH,1)==EPERM);assert(!finds&&!relaxes);
 reset();caller.protected=1;assert(!run(PT_DENY_ATTACH,0));assert(caller.p_lflag==P_LNOATTACH&&!protected_checks);
 return 0;
}
'''

class PtraceGateTests(unittest.TestCase):
    def test_actual_ptrace_denies_before_mutation_and_balances_references(self):
        text = SOURCE.read_text()
        start = text.index("int\nptrace(")
        end = text.index("\n}\n", start) + 3
        with tempfile.TemporaryDirectory(prefix="leo-photos-ptrace-") as directory:
            source = Path(directory) / "ptrace.c"
            binary = Path(directory) / "ptrace"
            source.write_text(SHIM + text[start:end] + TESTS)
            result = subprocess.run(["cc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-DBOARD_CONFIG_QSD8250_LEO=1", "-fsanitize=address,undefined", str(source), "-o", str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

if __name__ == "__main__":
    unittest.main()
