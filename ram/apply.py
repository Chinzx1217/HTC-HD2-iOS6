r"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   leo_fullram=MB: iOS may use the RAM from 0x12000000 on.
Without a word: check only, nothing is written. Refuses while out\BUILD.lock exists; `my-lock` = the lock is yours.
Undo puts exactly the old text back. Places are found by their text, each must be there exactly once.

Boot arguments, both in the slot of the zImage (tools\kargs.py), both off when absent:
  leo_fullram=MB    300 to 455. 455 = 0x12000000 to 0x2e700000, everything that is safe. 0 or absent = 231 MB as before.
  leo_fullquick=1   the start tests 16 bytes of every 1024 instead of every word. Only after a full test passed on this phone.
leo_ram is not needed and has no effect when leo_fullram was used.

Changes: _start (locore.s: one call before anything is mapped), arm_vm_init.c (size, one log line), new file leo_fullram.h.
Not together with memory\oneshot\apply.py: that one wants the same place in _start.
After a build: python -B check_object.py ARM_VM_INIT.O"""
import os
import sys

H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
X = W + r'\xnu-hd2\xnu'
LOC, VMI = X + r'\osfmk\arm\locore.s', X + r'\osfmk\arm\arm_vm_init.c'
NEW = [(X + r'\osfmk\arm\leo_fullram.h', 'leo_fullram.h')]

EDITS = [
    (LOC, '''    beq     mmu_initialized

mmu_reinitialize:
''', '''    beq     mmu_initialized

#ifdef BOARD_CONFIG_QSD8250_LEO
    /*
     * leo_fullram=MB (leo_fullram.h). MMU and data cache are off and nothing
     * is mapped, so every address is made physical here. Returns 0 (nothing
     * was moved, go on as always) or the boot-args of the moved kernel.
     */
    ldr     r5, [r0, BOOT_ARGS_PHYSBASE]
    ldr     r6, [r0, BOOT_ARGS_VIRTBASE]
    sub     r5, r5, r6                  /* physical - virtual */
    mov     r8, r0
    LOAD_ADDR(r4, intstack_top)
    add     sp, r4, r5
    LOAD_ADDR(r1, leo_fullram)
    add     r1, r1, r5
    LOAD_ADDR(r2, leo_cache_boot_clean)
    add     r2, r2, r5
    LOAD_ADDR(r3, leo_extra_boot_args)
    add     r3, r3, r5
    LOAD_ADDR(r4, ios6leo_fullram_start)
    add     r4, r4, r5
    blx     r4
    cmp     r0, #0
    beq     leo_fullram_none
    ldr     r7, [r8, BOOT_ARGS_PHYSBASE]
    ldr     r6, [r0, BOOT_ARGS_PHYSBASE]
    adr     r4, leo_fullram_none
    sub     r4, r4, r7
    add     r4, r4, r6
    mov     r8, r0
    bx      r4
leo_fullram_none:
    mov     r0, r8
    LOAD_ADDR(lr, arm_init)
#endif

mmu_reinitialize:
'''),
    (LOC, 'LOAD_ADDR_GEN_DEF(arm_init)\n', '''LOAD_ADDR_GEN_DEF(arm_init)
#ifdef BOARD_CONFIG_QSD8250_LEO
LOAD_ADDR_GEN_DEF(leo_fullram)
LOAD_ADDR_GEN_DEF(leo_cache_boot_clean)
LOAD_ADDR_GEN_DEF(leo_extra_boot_args)
LOAD_ADDR_GEN_DEF(ios6leo_fullram_start)
#endif
'''),
    (VMI, 'uint32_t leo_ram_given;     /* bytes the booter handed over */\n', '''uint32_t leo_ram_given;     /* bytes the booter handed over */
#define LEO_FULLRAM_START 1
#include "leo_fullram.h"
/* in __data: written before the MMU is on, and it moves with the kernel */
struct leo_fullram_state leo_fullram __attribute__((section("__DATA,__data"))) = { 0 };
'''),
    (VMI, '''        if (megabytes < 128U)
            megabytes = 128U;
        leo_ram_given = gMemSize;
''', '''        if (megabytes < 128U)
            megabytes = 128U;
        if (leo_fullram.result == FR_USED)      /* tested and moved in this start */
            megabytes = gMemSize >> 20;
        leo_ram_given = gMemSize;
'''),
    (VMI, '''    kprintf("kprintf initialized!\\n");
''', '''    kprintf("kprintf initialized!\\n");
#ifdef BOARD_CONFIG_QSD8250_LEO
    if (leo_fullram.asked) {
        static const char *const said[9] = { "not asked", "USED, test passed", "NOT USED, size must be 300 to 455",
            "NOT USED, unknown layout", "NOT USED, WRONG WORD", "NOT USED, address seen twice", "NOT USED, changed by itself",
            "NOT USED, test too slow", "NOT USED, copy differs" };
        printf("Leo RAM: asked=%u MB, iOS has %u MB from %08x; tested %08x to %08x (%s) in %u ms: %s, bad=%08x moved=%u\\n",
               leo_fullram.asked, gMemSize >> 20, (uint32_t)gPhysBase, leo_fullram.base, FR_OLD_BASE,
               leo_fullram.quick ? "16 of every 1024 bytes" : "every word",
               (uint32_t)((uint64_t)leo_fullram.ticks * 1000U / 32768U),
               leo_fullram.result < 9U ? said[leo_fullram.result] : "?", leo_fullram.bad_at, leo_fullram.moved);
    }
#endif
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.exists(n) for n, _ in NEW]
    if undo and not all(there) or not undo and any(there):
        sys.exit('NOTHING WRITTEN: leo_fullram.h is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    made = []
    for path, name in NEW:
        with open(os.path.join(H, name), 'rb') as f:
            data = f.read()
        if undo:
            with open(path, 'rb') as f:
                if f.read() != data:
                    sys.exit('NOTHING WRITTEN: the tree has another leo_fullram.h than this folder')
        made.append((path, data))
    print('all places found;', len(texts) + len(NEW), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + made:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
        print('copies written to', args[1])
    elif args[:1] in (['write'], ['undo']):
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for p, t in made:
            if undo:
                os.remove(p)
            else:
                with open(p, 'wb') as f:
                    f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
