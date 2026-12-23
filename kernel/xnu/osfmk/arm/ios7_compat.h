#ifndef _ARM_IOS7_COMPAT_H_
#define _ARM_IOS7_COMPAT_H_

/* Selected software ABI adapters only. This never changes board identity. */
#define IOS7_COMPAT_PLATFORM (BOARD_CONFIG_ARMPBA8 || BOARD_CONFIG_QSD8250_LEO)

#if IOS7_COMPAT_PLATFORM
#include <pexpert/pexpert.h>
#endif

/*
 * Userland VM ABI adapters, selected with boot-arg ios7lab_vmabi=0|1.
 *
 * These adapters mix two things (docs/ios-target-selection.md, section 4):
 *  - the 64-bit mach_vm_* wire ABI (64-bit addresses/sizes in Mach traps,
 *    MIG messages and shared-region calls), which iOS 5+ userland, including
 *    the iOS 6.1.6 target, most likely expects; this kernel's
 *    mach/arm/vm_types.h still uses the 32-bit iOS 4.3 types;
 *  - iOS 7-only behaviour (shared-region base, stack top, pid layout, ...).
 * Until gate G1 separates them using the iOS 6.1.6 libsystem_kernel/dyld,
 * LEO defaults to the configuration the previous bring-up exercised (on);
 * ios7lab_vmabi=0 selects the stock xnu-2050 paths for A/B testing.
 * ARMPBA8 stays opt-in. Boot-args are immutable after boot; the answer is
 * cached per translation unit because callers sit on syscall paths.
 */
static inline int ios7_compat_vmabi_enabled(void)
{
#if IOS7_COMPAT_PLATFORM
    static int cached = -1;
    if (cached < 0) {
#if BOARD_CONFIG_QSD8250_LEO
        int enabled = 1;
#else
        int enabled = 0;
#endif
        (void)PE_parse_boot_argn("ios7lab_vmabi", &enabled, sizeof(enabled));
        cached = (enabled == 1) ? 1 : 0;
    }
    return cached;
#else
    return 0;
#endif
}
/*
 * iOS 7-only address-space layout (shared region 0x2C000000..0x40000000,
 * user stack below 0x2BE00000), split from the VM wire ABI above. iOS 6.1
 * dyld loads at 0x2FE00000 under the stock 0x30000000 shared region, so the
 * LEO iOS 6 build defaults to the stock layout; boot-arg ios7lab_layout=1
 * restores the iOS 7 layout (only together with ios7lab_vmabi).
 */
static inline int ios7_compat_layout_enabled(void)
{
#if IOS7_COMPAT_PLATFORM
    static int cached = -1;
    if (cached < 0) {
#if BOARD_CONFIG_QSD8250_LEO
        int enabled = 0;
#else
        int enabled = 1;
#endif
        (void)PE_parse_boot_argn("ios7lab_layout", &enabled, sizeof(enabled));
        cached = (enabled == 1 && ios7_compat_vmabi_enabled()) ? 1 : 0;
    }
    return cached;
#else
    return 0;
#endif
}
#endif
