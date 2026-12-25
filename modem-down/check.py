"""check.py SCRATCH-FOLDER [pc]   undo round trip, phone compile of the changed files, PC tests of the real kernel text with an invented modem and GPU.
Writes only into SCRATCH-FOLDER. It shows the order of the steps, not what the phone's power chip does."""
import ctypes
import importlib.util
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1])
spec = importlib.util.spec_from_file_location('mine', H + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
assert not out.lower().startswith(mine.W.lower())
os.makedirs(out, exist_ok=True)
X, A = mine.show3.X, mine.show3.A
new = mine.build()
old = {f: open(f, 'rb').read() for f in new}
assert mine.build(True, new) == old
print('undo round trip: OK', flush=True)
for f, t in new.items():
    with open(out + '\\' + os.path.basename(f), 'wb') as o:
        o.write(t)

# phone compile, with the commands of standby\check.py
source = open(mine.W + r'\standby\check.py', encoding='utf-8').read()
part = source[source.index("defs = 'KERNEL"):source.index("mock = open(")]
part, n = re.subn(r"for name in \(.*?\):\n", "for name in ('pe_qsd8250_leo.c', 'IOS6LeoProcComm.cpp', 'IOS6LeoGPU.cpp'):\n", part, count=1, flags=re.S)
part = part.replace("re.search('Standby|Light|_sb_|_dark|hop', x)", "re.search('hold|smsm|modem|leftOn|silent|mute', x)")
assert n == 1
ns = dict(os=os, re=re, subprocess=subprocess, sys=sys, X=X, out=out, A=A, R=X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO',
          E=X + r'\BUILD\obj\EXPORT_HDRS', CLANG=re.search(r"CLANG = r'(.*?)'", source).group(1))
ns['failed'] = 0
if sys.argv[2:] != ['pc']:
    exec(part, ns)
if ns['failed']:
    sys.exit('FAILED')

TEST = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define OK(x) do{if(!(x)){printf("WRONG line %d: %s\n",__LINE__,#x);fflush(stdout);_Exit(1);}}while(0)
typedef uint32_t UInt32;typedef int boolean_t;typedef uint64_t AbsoluteTime;typedef uintptr_t vm_offset_t;typedef void *thread_call_param_t;typedef int thread_call_t;
#define FALSE 0
#define NSEC_PER_SEC 1000000000ULL
/* ---- the phone: time, modem, GPU clocks, power line */
static uint64_t T;                                              /* ns */
static uint32_t smem[0x100000/4],csr[1024],clkctl[1024],pin[1024],owner[1024];
enum Life{ALIVE,REFUSES,RESET,SILENT};static Life life=ALIVE;static int commands[128],total,dieAfter=-1;static bool acceptOnly;
struct Off{const char *by;};static std::string said;
static uint32_t *smsmState=smem+0x3000/4;
static void modem(void){
 if(life==RESET){smsmState[1]=0x08010069;smem[5]=0;}else{smsmState[1]=0x08010029;smem[5]=1;}
 if(!csr[0x418/4])return;csr[0x418/4]=0;
 if(life==RESET||life==SILENT)return;
 const uint32_t c=smem[0];OK(c&&c<128);commands[c]++;total++;
 if(c==10||c==3){if(life==REFUSES){smem[1]=4;smem[0]=1;return;}if(acceptOnly){smem[1]=3;smem[0]=1;return;}throw Off{c==10?"modem off":"modem restart"};}
 if(c==50)clkctl[smem[2]==12?0x84/4:0]|=smem[2]==12?0x280U:8U;
 if(c==51){if(smem[2]==12)clkctl[0x84/4]=0;}
 if(c==52)smem[2]=(clkctl[0x84/4]>>7)&1;
 smem[1]=3;smem[0]=1;
 if(dieAfter>0&&!--dieAfter)life=RESET;
}
static void line(void){if((owner[0x504/4]&512U)&&!(pin[0xc00/4]&512U)){OK(pin[0xc00/4]==(0xffffffffU&~512U));throw Off{"line"};}}
static uint64_t mach_absolute_time(void){T+=20000;modem();line();return T;}
#define absolutetime_to_nanoseconds fake_ns
static void fake_ns(uint64_t t,uint64_t *ns){*ns=t;}
extern "C" uint64_t Leo_get_timebase(void){T+=30518;modem();line();return T/30518;}
static void IOSleep(unsigned ms){T+=ms*1000000ULL;modem();line();}
static int ml_set_interrupts_enabled(int){return 1;}
static void IOLog(const char *f,...){char t[600];va_list a;va_start(a,f);vsnprintf(t,sizeof(t),f,a);va_end(a);said+=t;}
struct IOLock{int held;};static IOLock *IOLockAlloc(){return new IOLock();}
static void IOLockLock(IOLock *l){OK(!l->held);l->held=1;}static void IOLockUnlock(IOLock *l){OK(l->held);l->held=0;}
enum{kIODirectionInOut=3,kIOMapInhibitCache=1,kIOMapReadOnly=2};
struct IOMemoryMap{uintptr_t a;uintptr_t getAddress(){return a;}};
struct IOMemoryDescriptor{uintptr_t a;static IOMemoryDescriptor *withPhysicalAddress(uint32_t p,uint32_t n,int){OK(n==4096);uintptr_t v=0;
  if(p>=0x00100000U&&p<0x00200000U)v=(uintptr_t)smem+(p-0x00100000U);else if(p==0xac100000U)v=(uintptr_t)csr;else if(p==0xa8600000U)v=(uintptr_t)clkctl;OK(v);return new IOMemoryDescriptor{v};}
 IOMemoryMap *map(int){return new IOMemoryMap{a};}};
static vm_offset_t ml_io_map(uint32_t p,uint32_t){return (vm_offset_t)(p==0xa9100000U?pin:p==0xa8f00000U?owner:0);}
static void (*watch)(void *,void *);static thread_call_t thread_call_allocate(void (*f)(void *,void *),int){watch=f;return 1;}
static void clock_interval_to_deadline(int s,uint64_t n,uint64_t *w){*w=s*n;}static uint64_t armed;static void thread_call_enter_delayed(thread_call_t,uint64_t w){armed=w;}
static bool OSCompareAndSwap(uint32_t a,uint32_t b,volatile uint32_t *p){if(*p!=a)return false;*p=b;return true;}
enum{kPEHaltCPU=0,kPERestartCPU=1};static int (*PE_halt_restart)(unsigned);
extern "C" {const char *panicstr;void ios6leo_motor_kill(void){}void ios6leo_torch_kill(void){}void ios6leo_lastlog_end(uint32_t){}int ios6leo_display_is_dark(void){return 1;}}
static void leo_sync(void){line();}
extern "C" {
HOLD
}
#include "leo_proc_comm.h"
#include "IOS6LeoProcComm.h"
extern "C" {
CALL
}
#define read leo_read_   /* not the C library's */
#define write leo_write_
PROC
/* ---- the GPU part */
static IOLock *gpuLock;static bool gpuHeld,quarantined,busyGpu;static const uint32_t CLK_GRP=12,CLK_IMEM=55,RAIL_GRP=2,IDLE_STATUS=0x110,MH_BUSY_BITS=1;
enum{PCOM_CLK_ENABLE=50,PCOM_CLK_DISABLE=51,PCOM_CLK_IS_ON=52,PCOM_RAIL_DISABLE=95,PCOM_RAIL_ENABLE=96,PCOM_RAIL_CONTROL=97};
enum{R_ME_CNTL,R_RBBM_STATUS,R_PM_OVERRIDE1,R_PM_OVERRIDE2,R_SOFT_RESET};static bool halted;static int resets;
static volatile uint32_t *clk=clkctl;
static uint32_t rd(int){OK(clkctl[0x84/4]&0x80);return IDLE_STATUS;}                 /* reading without a clock hangs the bus */
static void wr(int r,uint32_t){OK(clkctl[0x84/4]&0x80);if(r==R_ME_CNTL)halted=true;}
static bool prepare(){return true;}static void log_clocks(const char *){}static void dump(const char *){}
static int identify(){(void)rd(0);return 0;}static int reset_core(){resets++;halted=true;return 0;}static int load_ring(){halted=false;return 0;}
GPU
static bool off(const char *by,void (*f)(void),double from,double to){const uint64_t t=T;try{f();}catch(Off &o){const double s=(T-t)/1e9;printf("  %-14s after %5.1f s\n",o.by,s);OK(!strcmp(o.by,by)&&s>=from&&s<=to);return true;}return false;}
static void fresh(Life l){life=l;smem[0]=smem[1]=0;csr[0x418/4]=0;pin[0xc00/4]=0xffffffffU;owner[0x504/4]=0;state.uncertain=0;acceptOnly=false;modem();if(brokerLock)brokerLock->held=0;}
static int cmd(uint32_t c,uint32_t a){uint32_t b=0,s=0;const int r=ios6leo_proc_comm(c,&a,&b,&s);OK(!brokerLock->held);return r;}
int main(int argc,char **argv){
 smem[(0xd0+85*16)/4]=1;smem[(0xd0+85*16+4)/4]=0x3000;smem[(0xd0+85*16+8)/4]=32;
 leo_hold_pin=ml_io_map(0xa9100000U,4096);leo_hold_owner=ml_io_map(0xa8f00000U,4096);
 fresh(ALIVE);OK(ios6leo_proc_comm_init()&&smsm==smsmState&&armed==5000000000ULL);gpuLock=IOLockAlloc();clkctl[0x290/4]=0x8a;
 /* healthy: as before */
 OK(ios6leo_gpu_acquire()==1&&gpuHeld&&!halted);OK(ios6leo_gpu_acquire()==0);ios6leo_gpu_release();OK(!gpuHeld&&!(clkctl[0x84/4]&0x80)&&commands[95]==1);
 OK(ios6leo_gpu_acquire()==1);OK(said.find("MODEM")==std::string::npos&&said.find("stays on")==std::string::npos&&said.find("left on")==std::string::npos);
 /* RESET while the GPU runs: it stays, and works on without any command */
 life=RESET;modem();watch(0,0);watch(0,0);OK(said.find("MODEM DOWN (RESET)")!=std::string::npos&&said.find("MODEM DOWN")==said.rfind("MODEM DOWN"));printf("  %s",said.c_str()+said.find("leo: MODEM"));
 int before=total;for(int i=0;i<5;i++){ios6leo_gpu_release();OK(gpuHeld&&!halted&&(clkctl[0x84/4]&0x80));OK(ios6leo_gpu_acquire()==0);}OK(total==before);
 {uint64_t t=T;OK(cmd(58,78)==-2);OK(T-t<400000000ULL);}
 /* the modem is back: off and on through it again */
 said="";life=ALIVE;modem();watch(0,0);OK(said.find("out of RESET")!=std::string::npos);ios6leo_gpu_release();OK(!gpuHeld);OK(ios6leo_gpu_acquire()==1);
 /* dies without the flag, first command never sent: left on, taken up again */
 life=SILENT;smem[0]=7;ios6leo_gpu_release();OK(!gpuHeld&&halted&&leftOn&&(clkctl[0x84/4]&0x80));smem[0]=0;resets=0;OK(ios6leo_gpu_acquire()==1&&!halted&&resets==1&&!leftOn);
 /* a command without an answer: nothing more is switched off after that */
 fresh(SILENT);OK(cmd(58,1)==-5);ios6leo_gpu_release();OK(gpuHeld&&!halted);
 /* dies between the two clocks: not taken for running (no register is read) */
 fresh(ALIVE);dieAfter=1;ios6leo_gpu_release();OK(!gpuHeld&&!leftOn);clkctl[0x84/4]=0;OK(ios6leo_gpu_acquire()==-10);
 /* off when it dies: today's way (-10), nothing is read */
 OK(!gpuHeld);
 puts("GPU: OK");
 /* ---- power off, restart */
 auto halt=[]{(void)PE_halt_restart(kPEHaltCPU);};auto again=[]{(void)PE_halt_restart(kPERestartCPU);};
 fresh(ALIVE);OK(off("modem off",halt,0,.5));fresh(ALIVE);OK(off("modem restart",again,0,.5));
 fresh(RESET);OK(off("line",halt,0,1));fresh(RESET);OK(off("line",again,0,1));
 fresh(SILENT);OK(off("line",halt,3,8));fresh(SILENT);OK(off("line",again,3,8));
 static uint64_t stop;
 auto refuse=[](Life l,bool accept){fresh(l);acceptOnly=accept;const int n=commands[10];const uint64_t t=T;try{while(1){static int k;k=0;(void)k;
   struct R{static void go(){(void)PE_halt_restart(kPEHaltCPU);}};armStop=t+20000000000ULL;R::go();}}catch(int){}armStop=0;OK(commands[10]-n>=10);OK(pin[0xc00/4]==0xffffffffU);};
 (void)stop;refuse(REFUSES,false);refuse(ALIVE,true);puts("  a modem that refuses, or accepts and stays on: asked again for 20 s, line untouched");
 fresh(ALIVE);OK(off("modem restart",ios6leo_key_restart,0,.5));fresh(RESET);OK(off("line",ios6leo_key_restart,1,4));fresh(SILENT);OK(off("line",ios6leo_key_restart,4,10));
 fresh(ALIVE);OK(off("modem restart",ios6leo_fatal_restart,1.9,3));fresh(RESET);OK(off("line",ios6leo_fatal_restart,3,7));
 /* power key held */
 leo_off_smem=(vm_offset_t)smem;leo_off_csr=(vm_offset_t)csr;auto key=[]{leo_boot_off_now(0);};
 fresh(ALIVE);OK(off("modem off",key,0,.5));fresh(RESET);OK(off("line",key,2,4));fresh(SILENT);OK(off("line",key,5,10));
 fresh(REFUSES);armStop=T+20000000000ULL;try{key();}catch(int){}armStop=0;OK(pin[0xc00/4]==0xffffffffU);
 /* no mapping: goes on asking, nothing is touched */
 fresh(RESET);leo_hold_owner=0;armStop=T+20000000000ULL;try{halt();}catch(int){}armStop=0;OK(pin[0xc00/4]==0xffffffffU&&!owner[0x504/4]);
 puts("power off and restart: OK");return 0;
}
'''


def cut(t, a, b):
    i = t.index(a)
    return t[i:t.index(b, i)]


def text(f):
    return new[f].decode('utf-8').replace('\r\n', '\n').replace('__asm__ __volatile__("dsb sy":::"memory")', 'line()')


pe, gpu, proc = text(mine.PE), text(mine.GPU), text(mine.PROC)
call = open(A + r'\leo_proc_comm.c', encoding='utf-8').read().replace('#include "leo_proc_comm.h"', '')
hold = cut(pe, 'static vm_offset_t leo_hold_pin', '\n}\n') + '\n}\n'
key = cut(pe, 'static void leo_boot_off_wait(uint32_t ticks)', 'static void leo_boot_off_tick(')
key = ('static vm_offset_t leo_off_smem,leo_off_csr;static void leo_boot_off_draw(unsigned,uint32_t){}static void leo_write(unsigned,unsigned){}\n'
       + key.replace('extern void ios6leo_motor_kill(void);extern void ios6leo_torch_kill(void);extern void ios6leo_lastlog_end(uint32_t);', ''))
body = '\n'.join(x for x in proc.splitlines() if not x.startswith('#'))
parts = cut(gpu, 'extern "C" int ios6leo_modem_answers', '/* stage 1 =') + cut(gpu, 'extern "C" int ios6leo_gpu_acquire(void)', 'extern "C" int ios6leo_gpu_mmu(')
pcom = cut(gpu, 'static int pcom(', 'static void log_clocks')
power = cut(gpu, 'static int power_on(void)', 'static int identify(void)')
t = TEST.replace('#include <string>', '#include <string>\n#include <cstdarg>').replace('HOLD\n', hold + key + '\n').replace('CALL\n', call + '\n')
t = t.replace('PROC\n', body + '\n', 1).replace('GPU\nstatic bool off', pcom + power + parts + '\nstatic bool off')
t = t.replace('static uint64_t T;  ', 'static uint64_t T,armStop;  ').replace('modem();line();return T;}', 'modem();line();if(armStop&&T>armStop)throw 1;return T;}')
t = t.replace('modem();line();return T/30518;}', 'modem();line();if(armStop&&T>armStop)throw 1;return T/30518;}').replace('modem();line();}\nstatic int ml_set', 'modem();line();if(armStop&&T>armStop)throw 1;}\nstatic int ml_set')
with open(out + r'\t.cpp', 'w', encoding='utf-8', newline='\n') as o:
    o.write('#include <cstdarg>\n' + t)
MSYS = r'E:\Tools\msys64\ucrt64\bin'
os.environ['PATH'] = MSYS + ';' + os.environ['PATH']
r = subprocess.run([MSYS + r'\g++.exe', '-std=gnu++17', '-O1', '-w', '-fpermissive', '-static', '-I' + A, out + r'\t.cpp', '-o', out + r'\t.exe'], capture_output=True, text=True, creationflags=0x08004000)
if r.returncode:
    sys.exit('PC compile FAILED\n' + r.stderr[:4000])
r = subprocess.run([out + r'\t.exe'], capture_output=True, text=True, timeout=120, creationflags=0x08000000)
print(r.stdout + r.stderr, 'FAILED %d' % r.returncode if r.returncode else 'CHECK DONE, ALL OK')
sys.exit(1 if r.returncode else 0)
