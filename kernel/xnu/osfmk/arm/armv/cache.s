/*
 * Copyright 2013, winocm. <winocm@icloud.com>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 *
 *   Redistributions of source code must retain the above copyright notice, this
 *   list of conditions and the following disclaimer.
 *
 *   Redistributions in binary form must reproduce the above copyright notice, this
 *   list of conditions and the following disclaimer in the documentation and/or
 *   other materials provided with the distribution.
 *
 *   If you are going to use this software in any form that does not involve
 *   releasing the source to this project or improving it, let me know beforehand.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/*
 * CPU i-cache/d-cache operations for arm
 */

#include <platforms.h>
#include <arm/arch.h>
#include <arm/asm_help.h>

/**
 * invalidate_dcache
 *
 * Invalidate ARM data-cache.
 */
EnterARM(invalidate_dcache)
    b _arm_dcache_inv_all

/**
 * invalidate_dcache_region
 *
 * Invalidate an ARM data-cache region.
 */
EnterARM(invalidate_dcache_region)
    b _arm_dcache_inv_range

/**
 * dcache_incoherent_io_store64
 *
 * Shim function to clean_dcache_region
 */
EnterARM(dcache_incoherent_io_store64)
    mov     r1, r2
    GetPhysAddr(r0)

/**
 * clean_dcache_region
 *
 * Clean an ARM data-cache region.
 */
EnterARM_NoAlign(clean_dcache_region)
    b _arm_dcache_wb_range

/**
 * cleanflush_dcache_region
 *
 * Clean and flush entire ARM data-cache.
 */
EnterARM(cleanflush_dcache)
    b _arm_dcache_wbinv_all

/**
 * dcache_incoherent_io_flush64
 *
 * Shim function to cleanflush_dcache_region
 */
EnterARM(dcache_incoherent_io_flush64)
    mov     r1, r2
    GetPhysAddr(r0)

/**
 * cleanflush_dcache_region
 *
 * Clean and flush an ARM data-cache region.
 */
EnterARM_NoAlign(cleanflush_dcache_region)
    b _arm_dcache_wbinv_range

/**
 * flush_dcache64
 *
 * Shim function to flush_dcache
 */
EnterARM(flush_dcache64)
    mov     r1, r2
    mov     r2, r3

/**
 * flush_dcache
 *
 * Flush ARM data-cache.
 */
EnterARM_NoAlign(flush_dcache)
    cmp     r2, #0
    beq _cleanflush_dcache_region
    GetPhysAddr(r0)
    b _cleanflush_dcache_region

/**
 * invalidate_icache64
 *
 * Shim function to invalidate_icache
 */
EnterARM(invalidate_icache64)
    mov     r1, r2
    mov     r2, r3

/**
 * invalidate_icache
 *
 * Invalidate ARM i-cache.
 */
EnterARM_NoAlign(invalidate_icache)
    cmp     r2, #0
    beq _invalidate_icache_region
    GetPhysAddr(r0)
    b _invalidate_icache_region

/**
 * invalidate_icache_region
 *
 * Invalidate an ARM i-cache region.
 */
EnterARM(invalidate_icache_region)
    b _arm_icache_sync_range

/**
 * invalidate_branch_target_cache
 *
 * Invalidate the entire ARM branch target buffer (or cache).
 */
EnterARM(invalidate_branch_target_cache)
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 6
#ifdef _ARM_ARCH_7
    isb     sy
    dsb     sy
#else
    mcr     p15, 0, r0, c7, c5, 4
    mcr     p15, 0, r0, c7, c10, 4
#endif
    bx      lr
/**
 * flush_mmu_tlb
 *
 * Flush all cached entries in the ARM translation look-aside buffer.
 * This should be called before switching translation table bases.
 */
EnterARM(flush_mmu_tlb)
    mov     r0, #0
    mcr     p15, 0, r0, c8, c7, 0
    mcr     p15, 0, r0, c7, c5, 0
#ifdef _ARM_ARCH_7
    isb     sy
    dsb     sy
#else
    mcr     p15, 0, r0, c7, c5, 4
    mcr     p15, 0, r0, c7, c10, 4
#endif
    bx      lr

/**
 * cache_initialize
 *
 * Start and initialize ARM caches.
 */
EnterARM(cache_initialize)
#ifdef _ARM_ARCH_6
    mcr     p15, 0, r0, c7, c5, 4
    mcr     p15, 0, r0, c7, c10, 4
#endif

    /* Enable L2 cache */
#if defined(_ARM_ARCH_7) && !defined(BOARD_CONFIG_QSD8250_LEO)
    mrc     p15, 0, r0, c1, c0, 1
    orr     r0, r0, #(1 << 1)

#ifdef BOARD_CONFIG_MSM8960_TOUCHPAD
    /*
     * Cortex-A9 specific.....? God knows what is in the TouchPad.
     * Fuck Qualcomm and their stupid closed SoCs and their stupid
     * implementational differences.
     */
    orr     r0, r0, #(1 << 6)   /* Cache Coherency (Cortex-A9 SMP) */
    orr     r0, r0, #(1 << 2)   /* L1 D-Cache Prefetch (Dside) */
#endif

    mcr     p15, 0, r0, c1, c0, 1
#endif

    /* Enable caching. */
    mrc     p15, 0, r0, c1, c0, 0
    orr     r0, r0, #(1 << 11)
    orr     r0, r0, #(1 << 12)
    orr     r0, r0, #(1 << 2)
    mcr     p15, 0, r0, c1, c0, 0

    /* Clear caches */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 0

    /* Clear prefetch buffer */
#ifdef _ARM_ARCH_7
    isb     sy
    dsb     sy
#else
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 4
    mcr     p15, 0, r0, c7, c10, 4
#endif

    bx      lr

#if defined(BOARD_CONFIG_QSD8250_LEO)
/**
 * leo_cache_boot_clean
 *
 * Clean and invalidate the data and unified caches by set/way up to the level
 * of coherency. The loader runs with its caches on and hands over with SCTLR.C
 * clear; whatever lines it left would become visible again when
 * cache_initialize sets SCTLR.C, over memory that was written uncached since.
 * Call with SCTLR.C still clear and interrupts masked (the same step and state
 * as __v7_setup in the Linux kernels that run on this phone).
 */
EnterARM(leo_cache_boot_clean)
    stmfd   sp!, {r4-r11, lr}
    dmb     sy
    mrc     p15, 1, r0, c0, c0, 1       /* CLIDR */
    ands    r3, r0, #0x07000000         /* level of coherency */
    mov     r3, r3, lsr #23             /* LoC * 2 */
    beq     3f
    mov     r10, #0                     /* level * 2 */
1:  add     r2, r10, r10, lsr #1        /* level * 3 */
    mov     r1, r0, lsr r2
    and     r1, r1, #7                  /* cache type of this level */
    cmp     r1, #2
    blt     2f                          /* none, or instruction only */
    mcr     p15, 2, r10, c0, c0, 0      /* CSSELR */
    isb     sy
    mrc     p15, 1, r1, c0, c0, 0       /* CCSIDR */
    and     r2, r1, #7
    add     r2, r2, #4                  /* log2(line bytes) */
    ubfx    r4, r1, #3, #10             /* ways - 1 */
    ubfx    r7, r1, #13, #15            /* sets - 1 */
    clz     r5, r4                      /* way field shift */
4:  mov     r9, r4                      /* for every set, every way */
5:  orr     r11, r10, r9, lsl r5
    orr     r11, r11, r7, lsl r2
    mcr     p15, 0, r11, c7, c14, 2     /* DCCISW */
    subs    r9, r9, #1
    bge     5b
    subs    r7, r7, #1
    bge     4b
2:  add     r10, r10, #2
    cmp     r3, r10
    bgt     1b
3:  mov     r10, #0
    mcr     p15, 2, r10, c0, c0, 0
    dsb     sy
    mcr     p15, 0, r10, c7, c5, 0      /* ICIALLU */
    mcr     p15, 0, r10, c7, c5, 6      /* BPIALL */
    dsb     sy
    isb     sy
    ldmfd   sp!, {r4-r11, pc}

/**
 * leo_cache_boot_probe(start, end, first_bad)
 *
 * Counts the 4 KiB pages in [start, end) whose contents differ between an
 * uncached read (SCTLR.C clear) and a cached one, i.e. pages with stale lines.
 * No memory is written and the stack is not used while C is set. Call before
 * leo_cache_boot_clean, with SCTLR.C clear and interrupts masked.
 */
EnterARM(leo_cache_boot_probe)
    stmfd   sp!, {r4-r11, lr}
    mrc     p15, 0, r9, c1, c0, 0
    orr     r10, r9, #(1 << 2)
    mov     r11, #0                     /* stale pages */
    mov     lr, #0                      /* the first one */
1:  cmp     r0, r1
    bhs     5f
    mov     r3, #0
    add     r12, r0, #4096
2:  ldmia   r0!, {r4-r7}
    add     r3, r4, r3, ror #1
    add     r3, r5, r3, ror #1
    add     r3, r6, r3, ror #1
    add     r3, r7, r3, ror #1
    cmp     r0, r12
    bne     2b
    mov     r8, r3
    sub     r0, r0, #4096
    dsb     sy
    mcr     p15, 0, r10, c1, c0, 0      /* data cache on */
    isb     sy
    mov     r3, #0
3:  ldmia   r0!, {r4-r7}
    add     r3, r4, r3, ror #1
    add     r3, r5, r3, ror #1
    add     r3, r6, r3, ror #1
    add     r3, r7, r3, ror #1
    cmp     r0, r12
    bne     3b
    dsb     sy
    mcr     p15, 0, r9, c1, c0, 0       /* off again */
    isb     sy
    cmp     r3, r8
    beq     1b
    cmp     r11, #0
    subeq   lr, r12, #4096
    add     r11, r11, #1
    b       1b
5:  str     lr, [r2]
    mov     r0, r11
    ldmfd   sp!, {r4-r11, pc}
#endif

/**
 * cache_deinitialize
 *
 * Deinitialize ARM caches.
 */
EnterARM(cache_deinitialize)
    bx      lr
