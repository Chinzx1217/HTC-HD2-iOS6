"""Behavioral host fixture for the first launchd failed-data-abort snapshot.

A wrong ASLR derivation, identity bypass, unchecked range, partial copy exposure,
or read through a rejected lazy pointer must fail these assertions.
"""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
HEADER = ROOT / "xnu/osfmk/arm/ios6_launchd_fault.h"

FIXTURE = r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "ios6_launchd_fault.h"
struct region { uint32_t a, n; unsigned char b[128]; };
static struct region mem[16]; static unsigned nm, calls;
static uint32_t fail_at;
static void put(uint32_t a,const void *p,unsigned n) {
    assert(nm<16 && n<=128); mem[nm].a=a;mem[nm].n=n;
    memcpy(mem[nm++].b,p,n);
}
static int rd(uint32_t a,void *p,uint32_t n) {
    unsigned k; ++calls;
    if(a==fail_at) { memset(p,0xee,n); return 14; }
    for(k=0;k<nm;k++)
        if(a>=mem[k].a && (uint64_t)a+n<=(uint64_t)mem[k].a+mem[k].n) {
            memcpy(p,mem[k].b+a-mem[k].a,n);return 0;
        }
    return 14;
}
static void setup(uint32_t base,uint32_t slide) {
    uint32_t info[21]={12,1,0x10000}, image[3]={0}, h[7]={
        0xfeedface,12,9,2,17,1516,0x200085};
    uint32_t uuid[6]={0x1b,24,0x458dff10,0xd1390204,0xdfcd79b4,0x0eb5e629};
    uint32_t words[12], lazy=0x3877a45d+slide;unsigned k;
    nm=calls=0;fail_at=0; info[20]=slide;image[0]=base;
    for(k=0;k<12;k++) words[k]=0xa0000000+k;
    put(0x20000,info,sizeof(info));put(0x10000,image,sizeof(image));
    put(base,h,sizeof(h));put(base+0x524,uuid,sizeof(uuid));
    put(base+0x1eccc,words,16);put(base+0x1f10c,&lazy,4);
    put(0x392835f4+slide,words,16);
    put(0x3877a45c+slide,words,32);
    put(0x2fd00000,words,sizeof(words));
}
int main(void) {
    ios6_launchd_fault_snapshot s; uint32_t bases[2]={0x85000,0x17000};
    uint32_t slides[2]={0x3481000,0x1000000};unsigned i,k,before;
    for(i=0;i<2;i++) {
        setup(bases[i],slides[i]);
        ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[i],
                                  0x2fd00000,rd);
        assert(s.identity==1 && s.main_base==bases[i] && s.cache_slide==slides[i]);
        assert(s.main_slide==bases[i]-0x1000);
        assert(s.stub.address==bases[i]+0x1eccc && s.stub.error==0);
        assert(s.lazy.address==bases[i]+0x1f10c && s.lazy.words[0]==0x3877a45d+slides[i]);
        assert(s.expected.address==0x392835f4+slides[i] && s.expected.error==0);
        assert(s.target.address==0x3877a45c+slides[i] && s.target.error==0);
        assert(s.audit.address==0x3877a45c+slides[i] && s.audit.error==0);
        assert(s.pc.address==0x3877a466+slides[i] && s.pc.error==0);
        assert(s.stack_error==0 && s.stack[8]==0xa0000008);
        assert(calls==11);
    }
    for(i=2;i<12;i++) {
        setup(bases[0],slides[0]);*(uint32_t*)mem[0].b=i;
        ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
        assert(!s.identity && s.stub.error==-1 && s.expected.error==-1 && calls==3);
    }
    setup(bases[0],slides[0]);before=calls;
    ios6_launchd_fault_collect(&s,0x20000,0xa4,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(!s.identity && calls-before==2 && s.info_error==-1 && s.stub.error==-1);
    setup(bases[0],slides[0]);mem[3].b[8]^=1;
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(!s.identity && s.uuid_error==0 && s.stub.error==-1 && calls==6);
    setup(bases[0],slides[0]); fail_at=bases[0]+0x1eccc;
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(s.identity && s.stub.error==14);
    for(k=0;k<4;k++) assert(s.stub.words[k]==0);
    setup(bases[0],slides[0]); *(uint32_t*)mem[5].b=0xffffffff;
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(s.identity && s.lazy.error==0 && s.target.error==-1 && calls==10);
    setup(bases[0],slides[0]);fail_at=0x20000;
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(!s.identity && s.info_error==14 && s.image_error==-1 && calls==3);
    setup(bases[0],slides[0]);mem[0].b[80]=1; /* non-page-aligned cache slide */
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(!s.identity && s.stub.error==-1);
    setup(bases[0],slides[0]);
    ios6_launchd_fault_collect(&s,0xffffffff,0x54,0,0xfffffff0,rd);
    assert(!s.identity && calls==0 && s.pc.error==-1 && s.stack_error==-1);
    setup(bases[0],slides[0]);fail_at=0x2fd00000;
    ios6_launchd_fault_collect(&s,0x20000,0x54,0x3877a46a+slides[0],0x2fd00000,rd);
    assert(s.stack_error==14);for(k=0;k<12;k++)assert(s.stack[k]==0);
    return 0;
}
"""

class LaunchdFaultWitnessTests(unittest.TestCase):
    def test_actual_helper_bounds_identity_aslr_and_copy_errors(self):
        self.assertTrue(HEADER.exists(), "missing bounded launchd fault helper")
        with tempfile.TemporaryDirectory() as td:
            src=pathlib.Path(td)/"fixture.c";out=pathlib.Path(td)/"fixture"
            src.write_text(FIXTURE)
            subprocess.run(["clang","-std=c99","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-omit-frame-pointer",
                            "-I",str(HEADER.parent),str(src),"-o",str(out)],check=True)
            subprocess.run([str(out)],check=True)

    def test_actual_trap_wrapper_selection_one_shot_and_line_bound(self):
        source=(ROOT/"xnu/osfmk/arm/trap.c").read_text()
        start=source.index("/* IOS6LEO_LAUNCHD_FAULT_BEGIN */")
        body=source[start:source.index("/* IOS6LEO_LAUNCHD_FAULT_END */",start)]
        fixture=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <assert.h>
#define BOARD_CONFIG_QSD8250_LEO 1
typedef unsigned UInt32; typedef uint64_t user_addr_t; typedef int kern_return_t;
struct proc { int pid; char name[16]; };
struct task { struct proc *bsd_info; uint64_t all_image_info_addr,all_image_info_size; };
struct thread { struct task *task; }; typedef struct thread *thread_t;
typedef struct { uint32_t pc,lr,sp,cpsr,fsr,far; } abort_information_context_t;
static unsigned copies,lines,cas;
static int proc_pid(struct proc *p) { return p->pid; }
static char *proc_name_address(struct proc *p) { return p->name; }
static int OSCompareAndSwap(UInt32 a,UInt32 b,volatile UInt32 *p) {
    cas++;if(*p!=a)return 0;*p=b;return 1;
}
static int copyin(user_addr_t a,void *p,unsigned n) {
    (void)a;copies++;memset(p,0xee,n);return 14;
}
static int capture(const char *format,...) {
    char b[512];va_list ap;int n;
    va_start(ap,format);n=vsnprintf(b,sizeof(b),format,ap);va_end(ap);
    assert(n>0 && (unsigned)n<sizeof(b));lines++;return n;
}
#define printf capture
''' + body + r'''
int main(void) {
    struct proc p={1,"launchd"};struct task task={&p,0x20000,0x54};
    struct thread th={&task};abort_information_context_t ctx={
        0x3bbfb46a,0x9bcf5,0x2fd7be3c,0x30,7,7}, before=ctx;
    ios6leo_launchd_fault(0,&ctx,1);assert(!copies && !cas && !lines);
    p.pid=2;ios6leo_launchd_fault(&th,&ctx,1);assert(!copies && !cas);
    p.pid=1;strcpy(p.name,"other");ios6leo_launchd_fault(&th,&ctx,1);assert(!cas);
    strcpy(p.name,"launchd");ctx.cpsr=0x13;
    ios6leo_launchd_fault(&th,&ctx,1);assert(!cas);
    ctx=before;ios6leo_launchd_fault(&th,&ctx,1);
    assert(copies==3 && cas==1 && lines==11 && !memcmp(&ctx,&before,sizeof(ctx)));
    ios6leo_launchd_fault(&th,&ctx,1);
    assert(copies==3 && cas==2 && lines==11 && !memcmp(&ctx,&before,sizeof(ctx)));
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as td:
            src=pathlib.Path(td)/"wrapper.c";out=pathlib.Path(td)/"wrapper"
            src.write_text(fixture)
            subprocess.run(["clang","-std=c99","-Wall","-Wextra","-Werror",
                            "-fsanitize=address,undefined","-fno-omit-frame-pointer",
                            "-I",str(HEADER.parent),str(src),"-o",str(out)],check=True)
            subprocess.run([str(out)],check=True)

    def test_hook_is_one_shot_failed_data_after_interrupt_enable(self):
        source=(ROOT/"xnu/osfmk/arm/trap.c").read_text()
        self.assertIn("ios6leo_launchd_fault(thread,arm_ctx,leo_installd_fault_result)",source)
        hook=source.index("ios6leo_launchd_fault(thread,arm_ctx,leo_installd_fault_result)")
        self.assertLess(source.rfind("ml_set_interrupts_enabled(TRUE);",0,hook),hook)
        self.assertGreater(source.index("doexception(",hook),hook)
        start=source.index("/* IOS6LEO_LAUNCHD_FAULT_BEGIN */")
        end=source.index("/* IOS6LEO_LAUNCHD_FAULT_END */",start)
        body=source[start:end]
        self.assertIn("OSCompareAndSwap(0U,1U,&ios6leo_launchd_observed)",body)
        self.assertIn('proc_pid(thread->task->bsd_info)!=1',body)
        self.assertIn('"launchd"',body)
        self.assertNotIn("vm_fault(",body)
        self.assertNotIn("doexception(",body)
        self.assertNotIn("VM_PROT",body)
        self.assertLessEqual(body.count('printf('),5) # loops produce <=11 lines

if __name__=="__main__": unittest.main()
