"""Run actual launchctl snapshot code with malformed user layouts and copies."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[3]
HEADER=ROOT/"xnu/osfmk/arm/ios6_launchctl_fault.h"
FIXTURE=r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "ios6_launchctl_fault.h"
struct region { uint32_t a,n; unsigned char b[4096]; };
static struct region mem[16];static unsigned nm,calls,bigcopies;
static uint32_t fail_at;
static void put(uint32_t a,const void *p,unsigned n) {
 assert(nm<16 && n<=4096);mem[nm].a=a;mem[nm].n=n;memcpy(mem[nm++].b,p,n);
}
static int rd(uint32_t a,void *p,uint32_t n) {
 unsigned k;calls++;assert(n<=4096);if(n==4096)bigcopies++;
 if(a==fail_at){memset(p,0xee,n);return 14;}
 for(k=0;k<nm;k++)if(a>=mem[k].a && (uint64_t)a+n<=(uint64_t)mem[k].a+mem[k].n){
  memcpy(p,mem[k].b+a-mem[k].a,n);return 0;
 }
 return 14;
}
static void setup(uint32_t base,uint32_t slide) {
 uint32_t info[21]={12,1,0x10000},image[3]={0},h[7]={
  0xfeedface,12,9,2,19,1560,0x200085};
 uint32_t uuid[6]={0x1b,24,0x27ad68ba,0x463b34af,0xc9bb33aa,0x8b3e33a3};
 unsigned char page[4096];uint32_t stack[48],frame[2];unsigned k;
 nm=calls=bigcopies=0;fail_at=0;image[0]=base;info[20]=slide;
 for(k=0;k<4096;k++)page[k]=(unsigned char)k;
 for(k=0;k<48;k++)stack[k]=0xa0000000+k;stack[31]=0x14e90;
 put(0x20000,info,sizeof(info));put(0x10000,image,sizeof(image));
 put(base,h,sizeof(h));put(base+0x49c,uuid,sizeof(uuid));
 put(0x3922c000+slide,page,sizeof(page));
 put(0x391d6240+slide,page,32);put(0x2fd00000,stack,sizeof(stack));
 put(0x14e90,page,64);
 for(k=0;k<4;k++){frame[0]=0x2fd00400+(k+1)*0x20;frame[1]=base+0x1981+k*4;
  put(0x2fd00400+k*0x20,frame,8);}
}
int main(void) {
 ios6_launchctl_fault_snapshot s;static uint32_t scratch[1024];
 uint32_t bases[2]={0x85000,0x17000},slides[2]={0x20c6000,0x1000000};
 unsigned i,k;
 for(i=0;i<2;i++){
  setup(bases[i],slides[i]);
  ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[i],
    0x391d624b+slides[i],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
  assert(s.identity && s.main_base==bases[i] && s.cache_slide==slides[i]);
  assert(s.main_slide==bases[i]-0x1000 && s.info[20]==slides[i]);
  assert(!s.pc.error && s.pc.address==0x3922cd48+slides[i]);
  assert(!s.lr.error && s.lr.address==0x391d6246+slides[i]);
  assert(!s.stack_error && s.stack[31]==0x14e90 && !s.format_error);
  for(k=0;k<4;k++)assert(!s.frames[k].error && s.frames[k].address==0x2fd00400+k*0x20);
  assert(s.page_address==0x3922c000+slides[i] && s.canonical_page==0x3922c000);
  assert(!s.page_error && s.page_fnv==0xd9384dc5 && calls==13 && bigcopies==1);
 }
 for(k=2;k<12;k++){
  setup(bases[0],slides[0]);mem[0].b[0]=(unsigned char)k;
  ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
    0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
  assert(!s.identity && !s.cache_slide && !s.canonical_page && s.image_error==-1);
 }
 setup(bases[0],slides[0]);mem[3].b[8]^=1;
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(!s.identity && s.uuid_error==0 && !s.canonical_page);
 setup(bases[0],slides[0]);fail_at=0x2fd00000;
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(s.stack_error==14);for(k=0;k<48;k++)assert(!s.stack[k]);
 setup(bases[0],slides[0]);fail_at=0x3922c000+slides[0];
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(s.page_error==14 && !s.page_fnv);
 for(k=0;k<1024;k++)assert(!scratch[k]);
 setup(bases[0],slides[0]);fail_at=0x14e90;
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(s.format_error==14);for(k=0;k<16;k++)assert(!s.format[k]);
 setup(bases[0],slides[0]);*(uint32_t*)mem[8].b=0x2fd00400;
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(s.frames[0].error==0 && s.frames[1].error==-1 && calls==10);
 setup(bases[0],slides[0]);fail_at=0x2fd00400;
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd00400,0x14e90,rd,scratch);
 assert(s.frames[0].error==14 && !s.frames[0].next && !s.frames[0].lr && calls==10);
 setup(bases[0],slides[0]);
 ios6_launchctl_fault_collect(&s,0x20000,0x54,0x3922cd4c+slides[0],
   0x391d624b+slides[0],0x2fd00000,0x2fd10000,0x14e90,rd,scratch);
 assert(s.frames[0].error==-1 && calls==9);
 setup(bases[0],slides[0]);
 ios6_launchctl_fault_collect(&s,0xffffffff,0x54,0,0,0xfffffff0,
   0xfffffffc,0xffffffff,rd,scratch);
 assert(!calls && !s.identity && s.pc.error==-1 && s.lr.error==-1 &&
        s.stack_error==-1 && s.format_error==-1 && s.page_error==-1);
 return 0;
}
"""
class LaunchctlFaultTests(unittest.TestCase):
 def test_real_helper_aslr_ranges_failures_and_page_checksum(self):
  self.assertTrue(HEADER.exists(),"missing bounded launchctl snapshot helper")
  self.compile_run(FIXTURE)
 def compile_run(self,code):
  with tempfile.TemporaryDirectory() as td:
   c=Path(td)/"fixture.c";exe=Path(td)/"fixture";c.write_text(code)
   subprocess.run(["clang","-std=c99","-Wall","-Wextra","-Werror",
    "-Wno-unused-function", # shared launchd collector is not called by this fixture
    "-fsanitize=address,undefined","-fno-omit-frame-pointer",
    "-I",str(HEADER.parent),str(c),"-o",str(exe)],check=True)
   subprocess.run([str(exe)],check=True)
 def test_hook_is_failed_data_after_irq_enable_and_one_shot(self):
  src=(ROOT/"xnu/osfmk/arm/trap.c").read_text()
  hook="ios6leo_launchctl_fault(thread,arm_ctx,leo_installd_fault_result)"
  self.assertTrue(hook in src,"missing launchctl failed-data-abort hook")
  abort=src[src.index("void sleh_abort("):src.index("/* Keep the 031 witness")]
  final=abort[abort.rindex("if (exception_type)"):]
  irq=final.find("ml_set_interrupts_enabled(TRUE);")
  self.assertGreaterEqual(irq,0)
  delivery=final.index("doexception(")
  for call in [hook,"ios6leo_launchd_fault(thread,arm_ctx,leo_installd_fault_result)"]:
   self.assertGreater(final.index(call),irq)
   self.assertLess(final.index(call),delivery)
  self.assertIn("if(leo_installd_failed) {",final)
  b=src[src.index("/* IOS6LEO_LAUNCHCTL_FAULT_BEGIN */"):src.index("/* IOS6LEO_LAUNCHCTL_FAULT_END */")]
  self.assertIn("OSCompareAndSwap(0U,1U,&ios6leo_launchctl_observed)",b)
  self.assertIn("static uint32_t ios6leo_launchctl_page[1024]",b)
  self.assertNotIn("vm_fault(",b)
  self.assertNotIn("doexception(",b)

 def test_actual_wrapper_one_shot_and_twenty_line_limit(self):
  src=(ROOT/"xnu/osfmk/arm/trap.c").read_text()
  body=src[src.index("/* IOS6LEO_LAUNCHCTL_FAULT_BEGIN */"):src.index("/* IOS6LEO_LAUNCHCTL_FAULT_END */")]
  fixture=r'''
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <assert.h>
#define BOARD_CONFIG_QSD8250_LEO 1
typedef unsigned UInt32;typedef int kern_return_t;
struct proc { int pid;char name[16]; };
struct task { struct proc *bsd_info;uint64_t all_image_info_addr,all_image_info_size; };
struct thread { struct task *task; };typedef struct thread *thread_t;
typedef struct {uint32_t pc,lr,sp,cpsr,far,fsr,r[13];} abort_information_context_t;
static unsigned copies,bigcopies,cas,lines,total;
static int proc_pid(struct proc *p){return p->pid;}
static char *proc_name_address(struct proc *p){return p->name;}
static int OSCompareAndSwap(UInt32 a,UInt32 b,volatile UInt32 *p){
 cas++;if(*p!=a)return 0;*p=b;return 1;
}
static int ios6leo_launchd_copy(uint32_t a,void *p,uint32_t n){
 (void)a;assert(n<=4096);copies++;if(n==4096)bigcopies++;memset(p,0xee,n);return 14;
}
static int capture(const char *fmt,...){
 va_list ap;char b[512];int n;
 va_start(ap,fmt);n=vsnprintf(b,sizeof(b),fmt,ap);va_end(ap);
 assert(n>0 && (unsigned)n<sizeof(b));lines++;total+=(unsigned)n;return n;
}
#define printf capture
''' + body + r'''
int main(void){
 struct proc p={9,"other"};struct task task={&p,0x20000,0x54};
 struct thread th={&task};abort_information_context_t ctx,before;
 memset(&ctx,0,sizeof(ctx));ctx.pc=0x3b2f2d4c;ctx.lr=0x3b29c24b;
 ctx.sp=0x2fd9fa70;ctx.cpsr=0x30;ctx.far=0x14e90;ctx.fsr=7;
 ctx.r[7]=0x2fd9fdd4;ctx.r[10]=0x14e90;before=ctx;
 ios6leo_launchctl_fault(0,&ctx,1);ios6leo_launchctl_fault(&th,&ctx,1);
 assert(!copies && !cas && !lines);
 strcpy(p.name,"launchctl");ctx.cpsr=0x13;
 ios6leo_launchctl_fault(&th,&ctx,1);assert(!copies && !cas);
 ctx=before;strcpy(p.name,"other");p.pid=10;
 ios6leo_launchctl_fault(&th,&ctx,1);
 assert(!copies && !cas && !lines); /* PID10 alone must not consume the witness. */
 strcpy(p.name,"launchctl");p.pid=0;
 ios6leo_launchctl_fault(&th,&ctx,1);assert(!copies && !cas && !lines);
 p.pid=10;ios6leo_launchctl_fault(&th,&ctx,1);
 assert(copies==7 && bigcopies==1 && cas==1 && lines==20 && total<10000);
 assert(!memcmp(&ctx,&before,sizeof(ctx)));
 p.pid=22;strcpy(p.name,"launchctl");
 ios6leo_launchctl_fault(&th,&ctx,1);
 assert(copies==7 && bigcopies==1 && cas==2 && lines==20);
 ios6leo_launchctl_observed=0;copies=bigcopies=cas=lines=total=0;
 p.pid=17;
 ios6leo_launchctl_fault(&th,&ctx,1);
 assert(copies==7 && bigcopies==1 && cas==1 && lines==20 && total<10000);
 assert(!memcmp(&ctx,&before,sizeof(ctx)));
 return 0;
}
'''
  self.compile_run(fixture)
if __name__=="__main__":unittest.main()
