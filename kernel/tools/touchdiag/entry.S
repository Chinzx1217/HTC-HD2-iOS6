/*
 * leo-touchdiag entry. RAM-boot payload for HTC HD2 (QSD8250) loaded by
 * cLK "fastboot boot" (kernel copied to KERNEL_ADDR = BASE_ADDR + 0x8000 =
 * 0x11808000, cLK target/htcleo/rules.mk, app/aboot/aboot.c cmd_boot).
 * Linux-style entry state:
 * r0 = 0, r1 = machine type, r2 = ATAG pointer, MMU and caches off.
 *
 * The payload records the entry registers, masks IRQ/FIQ, relocates itself
 * to its link address if it was loaded elsewhere, clears .bss, sets a stack
 * and calls diag_main(). It never returns.
 */
	.syntax unified
	.arm
	.section .text.entry, "ax"
	.global _start
_start:
	cpsid	if
	mov	r4, r0
	mov	r5, r1
	mov	r6, r2
	mrc	p15, 0, r7, c1, c0, 0		@ SCTLR at entry (reported, not changed)
	mrs	r8, cpsr
	adr	r9, _start			@ address we are running at
	ldr	r10, =_start			@ link address
	cmp	r9, r10
	beq	relocated

	/* Copy [r9, r9 + size) to r10. Choose the direction for overlap. */
	ldr	r11, =_image_end
	sub	r11, r11, r10			@ size in bytes (multiple of 4)
	cmp	r10, r9
	bhi	copy_backward
copy_forward:
	mov	r0, r9
	mov	r1, r10
	add	r2, r9, r11
1:	cmp	r0, r2
	ldrlo	r3, [r0], #4
	strlo	r3, [r1], #4
	blo	1b
	b	copy_done
copy_backward:
	add	r0, r9, r11
	add	r1, r10, r11
1:	cmp	r0, r9
	ldrhi	r3, [r0, #-4]!
	strhi	r3, [r1, #-4]!
	bhi	1b
copy_done:
	mov	r0, #0
	mcr	p15, 0, r0, c7, c5, 0		@ ICIALLU
	mcr	p15, 0, r0, c7, c5, 6		@ BPIALL
	dsb
	isb
	ldr	pc, =relocated

relocated:
	ldr	sp, =_stack_top
	ldr	r0, =_bss_start
	ldr	r1, =_bss_end
	mov	r2, #0
1:	cmp	r0, r1
	strlo	r2, [r0], #4
	blo	1b

	ldr	r0, =diag_entry
	stmia	r0, {r4-r9}			@ r0,r1,r2,sctlr,cpsr,load address
	bl	diag_main
halt:
	wfi
	b	halt
	.ltorg
