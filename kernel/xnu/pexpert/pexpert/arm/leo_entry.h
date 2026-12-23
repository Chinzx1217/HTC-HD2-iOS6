/*
 * RECONSTRUCTED — replace if the original header surfaces.
 *
 * Interfaces exported by pexpert/arm/pe_qsd8250_leo.c for the early boot
 * path in osfmk/arm/arm_init.c. Prototypes match the definitions in
 * pe_qsd8250_leo.c exactly.
 */
#ifndef _PEXPERT_ARM_LEO_ENTRY_H_
#define _PEXPERT_ARM_LEO_ENTRY_H_

#include <pexpert/arm/boot.h>
#include <pexpert/arm/leo_handoff.h>

/* Render XNU boot stage 6..10 on the panel; stages must arrive in order. */
void ios7leo_checkpoint(boot_args *args, unsigned int stage);
/* Drop the locore identity-mapped framebuffer/MDP pointers before arm_vm_init. */
void ios7leo_forget_early_maps(void);
/* Mark that the kernel is continuing past PE init (not userspace). */
void ios7leo_kernel_continuing(void);
/* Bounded RAM console sink used as gPESocDispatch.uart_putc (no UART on Leo). */
void ios7leo_debug_putc(char c);
/* Stop the boot at a guard; draws reason on screen and halts. */
void ios7leo_final_boundary(unsigned int reason) __attribute__((noreturn));

#endif /* _PEXPERT_ARM_LEO_ENTRY_H_ */
