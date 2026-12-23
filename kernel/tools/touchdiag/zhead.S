/*
 * Minimal ARM zImage wrapper so MAGLDR "AD SD" (and any Linux-style loader)
 * accepts the leo-touchdiag payload. Layout matches the historical HD2/iOS7
 * SD package's 612-byte zImage trampoline: 8 no-ops, a branch over the header,
 * the zImage magic 0x016f2818 at offset 0x24, then start/end words.
 *
 * MAGLDR AD SD loads this file to the HD2 kernel address (0x11808000) with the
 * Linux handoff (r0=0, r1=machine=2524, r2=ATAGs@0x11800100, MMU/caches off),
 * the same entry state cLK fastboot provides, then jumps to offset 0. We fall
 * through the no-ops, branch to the real entry (entry.S _start), which records
 * the registers, relocates to its link address if loaded elsewhere, and runs.
 */
	.syntax unified
	.arm
	.section .text.zimage, "ax"
	.global _zimage_start
_zimage_start:
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0
	mov	r0, r0			@ 0x00..0x1f : 8 no-ops
	b	zreal			@ 0x20 : branch over the header
	.word	0x016f2818		@ 0x24 : zImage magic
	.word	0			@ 0x28 : start (image is position 0-relative)
	.word	_zimage_len		@ 0x2c : end = total loaded size (from linker)
zreal:					@ 0x30
	b	_start			@ into entry.S
