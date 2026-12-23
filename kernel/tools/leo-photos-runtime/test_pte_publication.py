"""Production PTE/TLB publication against an explicit architectural boundary.

The C dispatch is extracted verbatim except ARM inline barriers are intercepted.
Leaf routines are assembled from production ARMv7 source, then only their
CP15/barrier effects are modeled. A table walk is allowed immediately after
TLBI, before any later DSB: an old PTE may otherwise be refilled. This checks
ordering, not actual Scorpion timing, physical cache coherence or phone fixes.
The original production code fails the active-map remap/revocation cases.
"""
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
CLANG = '/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang'


def c_function(source, name):
    start = source.index('pmap_flush_tlbs(pmap_t')
    start = source.rfind('void', 0, start)
    end = source.index('\n/*', start)
    return source[start:end]


def leaf_actions(source, name, directory):
    start = re.search(r'ENTRY(?:_NP)?\(' + re.escape(name) + r'\)', source).start()
    end = source.index('END(' + name + ')', start) + len('END(' + name + ')')
    text = '#define ENTRY(x) .global _##x; _##x:\n#define ENTRY_NP(x) ENTRY(x)\n#define END(x)\n#define RET mov pc, lr\n' + source[start:end]
    assembly = directory / (name + '.S')
    binary = directory / (name + '.o')
    assembly.write_text(text)
    subprocess.run([CLANG, '-target', 'armv7-apple-ios6.0', '-marm', '-c', str(assembly), '-o', str(binary)], check=True)
    data = binary.read_bytes()
    pos = 28
    code = None
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        command, size = struct.unpack_from('<II', data, pos)
        if command == 1:
            for i in range(struct.unpack_from('<I', data, pos + 48)[0]):
                q = pos + 56 + 68 * i
                if data[q:q+16].rstrip(b'\0') == b'__text':
                    count, offset = struct.unpack_from('<II', data, q+36)
                    code = data[offset:offset+count]
        pos += size
    assert code and len(code) % 4 == 0
    actions = []
    for (word,) in struct.iter_unpack('<I', code):
        if word == 0xf57ff04f:
            actions.append('dsb()')
        elif word == 0xf57ff06f:
            actions.append('isb()')
        elif word in (0xe3a00000, 0xe12fff1e, 0xe1a0f00e):
            pass  # mov r0,#0 / bx lr
        elif (word & 0x0f100010) == 0x0e000010 and ((word >> 8) & 15) == 15:
            crn, crm, opc = (word >> 16) & 15, word & 15, (word >> 5) & 7
            if crn == 2 and crm == 0 and opc == 0:
                actions.append('set_ttbr()')
            else:
                assert crn == 8 and crm == 7 and opc in (0, 2), hex(word)
                actions.append('invalidate(' + str(opc == 2).lower() + ')')
        elif name == 'arm_context_switch' and (word in (0xee102fb0, 0xe3520000) or ((word >> 21) & 15) == 12):
            pass  # MPIDR read / CMP / conditional TTBR attribute ORR only
        else:
            raise AssertionError('Unexpected production leaf instruction: ' + hex(word))
    assert actions
    return ';'.join(actions) + ';'


class PtePublicationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='leo-pte-publication-')
        directory = Path(cls.temp.name)
        source = (ROOT / 'xnu/osfmk/arm/pmap.c').read_text()
        assembly = (ROOT / 'xnu/osfmk/arm/armv/cpufunc-v7.s').read_text()
        routine = c_function(source, 'pmap_flush_tlbs')
        # Intercept native instructions only at the unavailable CPU boundary;
        # an empty compiler barrier has no architectural completion effect.
        routine, count = re.subn(r'__asm__\s+(?:__volatile__|volatile)\s*\(\s*"([^"]*)"\s*:::\s*"memory"\s*\)\s*;',
            lambda m: 'dsb();' if m[1].strip() in ('dsb', 'dsb sy') else 'compiler_barrier();' if not m[1] else 'UNSUPPORTED_ASM;', routine)
        assert count >= 1
        all_actions = leaf_actions(assembly, 'arm_tlb_flushID', directory)
        asid_actions = leaf_actions(assembly, 'arm_tlb_flushID_ASID', directory)
        drain_actions = leaf_actions(assembly, 'arm_drain_writebuf', directory)
        context_actions = leaf_actions(assembly, 'arm_context_switch', directory)
        header = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define TRUE 1
#define FALSE 0
#define true 1
#define false 0
#define __improbable(x) (x)
#define panic(...) abort()
typedef uint32_t vm_map_offset_t;
typedef uint32_t pmap_paddr_t;
typedef int boolean_t;
struct pmap { unsigned pm_l1_phys,pm_shared,pm_asid,dirty; };
typedef struct pmap *pmap_t;
static struct pmap kernel_storage = {0x2000,0,0,0};
static pmap_t kernel_pmap = &kernel_storage;
static unsigned processor_avail_count=1,real_ncpus=1,pmap_asid_ncpus=1;
static struct { unsigned cpu_running; } model_cpu = {1};
#define cpu_datap(x) (&model_cpu)
static unsigned active_ttbr=0x1000;
static unsigned memory_pte,pending_pte,pending_valid,tlb_pte,other_tlb;
static unsigned barriers,invalidations,asid_invalidations,isb_count;
static unsigned cpu_number(void) { return 0; }
static unsigned ml_get_interrupts_enabled(void) { return 1; }
static unsigned get_preemption_level(void) { return 1; }
static unsigned armreg_ttbr_read(void) { return active_ttbr | 0x1b; }
static void pmap_asid_invalidate_all_cpus(pmap_t p) { p->dirty=255; }
static void pmap_asid_validate_cpu(pmap_t p,unsigned c) { assert(c==0);p->dirty=0; }
static void compiler_barrier(void) { }
static void dsb(void) { ++barriers; if(pending_valid){memory_pte=pending_pte;pending_valid=0;} }
static void isb(void) { ++isb_count; }
static void set_ttbr(void) { active_ttbr=0x1000; }
static void invalidate(int asid) {
 ++invalidations;asid_invalidations+=!!asid;
 /* Adversarial but permitted hardware schedule: immediately refill from
    the currently completed PTE store, before a later completion barrier. */
 tlb_pte=memory_pte;
 if(!asid)other_tlb=77;
}
static void arm_context_switch(void) { CONTEXT_ACTIONS }
static void arm_drain_writebuf(void) { DRAIN_ACTIONS }
static void arm_tlb_flushID(void) { ALL_ACTIONS }
static void arm_tlb_flushID_ASID(unsigned asid) { assert(asid==3); ASID_ACTIONS }
""".replace('ALL_ACTIONS', all_actions).replace('ASID_ACTIONS', asid_actions).replace('DRAIN_ACTIONS', drain_actions).replace('CONTEXT_ACTIONS', context_actions)
        tail = r"""
int main(int argc,char **argv) {
 assert(argc==2);unsigned mode=(unsigned)atoi(argv[1]);
 struct pmap user={0x1000,0,3,0};pmap_t target=&user;
 memory_pte=1;pending_pte=2;pending_valid=1;tlb_pte=1;other_tlb=88;unsigned expected=2;
 if(mode==1){user.pm_shared=1;}
 if(mode==2){pmap_asid_ncpus=0;}
 if(mode==3){active_ttbr=0x3000;}
 if(mode==4){memory_pte=2;pending_valid=0;}
 if(mode==5){target=kernel_pmap;}
 if(mode==6||mode==7){pending_pte=0;expected=0;}
 if(mode==8){memory_pte=0;pending_valid=0;expected=0;}
 pmap_flush_tlbs(target,0x4000,0x5000);
 if(mode==3){
   assert(invalidations==0&&user.dirty==255&&other_tlb==88);
   /* Existing context-switch path already has a leading DSB and full TLBI. */
   arm_context_switch();
 }else{
   assert(invalidations==1&&isb_count==1&&target->dirty==0);
   assert(asid_invalidations==(mode==0||mode==4||mode>=6));
   assert(other_tlb==((mode==0||mode==4||mode>=6)?88:77));
 }
 if(tlb_pte!=expected){fprintf(stderr,"stale translated page mode=%u observed=%u expected=%u bus-pte=%u barriers=%u\n",mode,tlb_pte,expected,memory_pte,barriers);return 1;}
 if(mode==7){pending_pte=2;pending_valid=1;pmap_flush_tlbs(target,0x4000,0x5000);assert(tlb_pte==2&&invalidations==2&&!pending_valid);}
 return 0;
}
"""
        path = directory / 'test.c'
        path.write_text(header + routine + tail)
        cls.binary = directory / 'test'
        subprocess.run(['clang', '-std=c11', '-DBOARD_CONFIG_QSD8250_LEO=1', '-Wall', '-Wextra', '-Werror',
            '-Wno-unused-parameter', '-Wno-unused-function', '-fsanitize=address,undefined', str(path), '-o', str(cls.binary)],check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def mode(self, n):
        r = subprocess.run([str(self.binary), str(n)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout+r.stderr)

    def test_active_user_map_observes_new_page(self): self.mode(0)
    def test_shared_map_observes_new_page(self): self.mode(1)
    def test_asid_disabled_observes_new_page(self): self.mode(2)
    def test_inactive_map_is_safe_on_existing_activation(self): self.mode(3)
    def test_already_committed_store_remains_correct(self): self.mode(4)
    def test_kernel_map_observes_new_page(self): self.mode(5)
    def test_zero_descriptor_removes_active_translation(self): self.mode(6)
    def test_break_is_visible_before_make(self): self.mode(7)
    def test_committed_zero_is_not_a_pending_store_sentinel(self): self.mode(8)


if __name__ == '__main__':
    unittest.main()
