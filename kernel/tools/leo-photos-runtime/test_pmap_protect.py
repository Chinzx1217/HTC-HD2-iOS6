"""Exercise the production ARM protection routine with a single-PTE host shim.

This checks permission transitions; it does not emulate TLBs or native faults.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class ActualPmapProtectTests(unittest.TestCase):
    def test_scoped_permission_grants_require_a_real_vm_fault(self):
        source = (ROOT / 'xnu/osfmk/arm/pmap.c').read_text()
        start = source.index('void pmap_protect(pmap_t map,')
        end = source.index('/**\n * pmap_nest', start)
        header = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
typedef uintptr_t vm_map_offset_t;
typedef uintptr_t vm_offset_t;
typedef unsigned pt_entry_t;
typedef unsigned vm_prot_t;
typedef unsigned ppnum_t;
#define L2_ADDR_MASK 0xfffff000U
#define PAGE_SHIFT 12
typedef int boolean_t;
struct pmap { unsigned leo_photos_scope; };
typedef struct pmap *pmap_t;
#define BOARD_CONFIG_QSD8250_LEO 1
#define TRUE 1
#define FALSE 0
#define PMAP_NULL 0
#define VM_PROT_NONE 0
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
#define VM_PROT_EXECUTE 4
#define PAGE_MASK 4095
#define _1MB 1048576
#define ARM_PAGE_MASK_VALUE 3
#define ARM_PAGE_PAGE_TABLE 1
#define ARM_PTE_DESCRIPTOR_4K 2
#define L2_ACCESS_APX 512
#define L2_NX_BIT 1
#define L1SHIFT 20
#define L2_SIZE 1024
#define L1_PTE_ADDR(x) (x)
#define panic(...) abort()
static int nx_enabled = 1, locked, exec_syncs;
static void leo_exec_sync(pmap_t p,ppnum_t pn,vm_prot_t prot) {
 (void)pn;assert(locked&&p->leo_photos_scope==0&&(prot&4));++exec_syncs;
}
static pt_entry_t tte = 1, pages[256];
static void lock(pmap_t p) {(void)p;assert(!locked);locked = 1;}
static void unlock(pmap_t p) {(void)p;assert(locked);locked = 0;}
#define PMAP_LOCK(x) lock(x)
#define PMAP_UNLOCK(x) unlock(x)
static pt_entry_t *pmap_tte(pmap_t p, vm_map_offset_t v) {
    (void)p;(void)v;return &tte;
}
static uintptr_t phys_to_virt(unsigned x) {(void)x;return (uintptr_t)pages;}
static unsigned pte_offset(vm_map_offset_t v) {return (unsigned)(v >> 12) * 4;}
static void pmap_remove(pmap_t p, vm_map_offset_t a, vm_map_offset_t b) {
    (void)p;(void)a;(void)b;assert(!locked);pages[0] = 0;
}
static void pmap_flush_tlbs(pmap_t p, vm_map_offset_t a, vm_map_offset_t b) {
    (void)p;(void)a;(void)b;assert(locked);
}
'''
        tail = r'''
static void transition(unsigned scope, unsigned old, unsigned prot,
                       unsigned expected) {
    struct pmap map = {scope};
    int before=exec_syncs;
    pages[0] = ARM_PTE_DESCRIPTOR_4K | old;
    pmap_protect(&map, 0, 4096, prot);
    if (pages[0] != (ARM_PTE_DESCRIPTOR_4K | expected)) {
        fprintf(stderr, "scope=%u old=%u prot=%u actual=%u expected=%u\n",
                scope,old,prot,pages[0],ARM_PTE_DESCRIPTOR_4K | expected);
        abort();
    }
    assert(exec_syncs==before+(!scope&&(old&L2_NX_BIT)&&!(expected&L2_NX_BIT)));
    assert(!locked);
}
int main(void) {
    unsigned scope;
    for (scope = 1; scope <= 2; ++scope) {
        /* Anonymous RW -> RX must retain NX until vm_fault_enter checks it. */
        transition(scope,L2_NX_BIT,VM_PROT_READ|VM_PROT_EXECUTE,
                   L2_NX_BIT|L2_ACCESS_APX);
        /* Existing RX -> RW must retain RO until real write-fault checks. */
        transition(scope,L2_ACCESS_APX,VM_PROT_READ|VM_PROT_WRITE,
                   L2_NX_BIT|L2_ACCESS_APX);
        /* Already allowed access and permission lowering keep normal behavior. */
        transition(scope,L2_ACCESS_APX,VM_PROT_READ|VM_PROT_EXECUTE,
                   L2_ACCESS_APX);
        transition(scope,L2_ACCESS_APX,VM_PROT_READ,L2_NX_BIT|L2_ACCESS_APX);
        transition(scope,L2_NX_BIT,VM_PROT_READ,L2_NX_BIT|L2_ACCESS_APX);
    }
    /* This scoped hardening does not change other pmaps' existing semantics. */
    transition(0,L2_NX_BIT,VM_PROT_READ|VM_PROT_EXECUTE,L2_ACCESS_APX);
    transition(0,L2_ACCESS_APX,VM_PROT_READ|VM_PROT_WRITE,L2_NX_BIT);
    return 0;
}
'''
        with tempfile.TemporaryDirectory(prefix='leo-pmap-protect-') as directory:
            path = Path(directory)
            (path / 'test.c').write_text(header + source[start:end] + tail)
            subprocess.run(['clang', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-Wno-unused-but-set-variable', '-fsanitize=address,undefined',
                            str(path / 'test.c'),
                            '-o', str(path / 'test')], check=True)
            subprocess.run([str(path / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
