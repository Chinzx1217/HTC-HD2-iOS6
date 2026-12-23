/* Linked at cLK's fixed KERNEL_ADDR (target/htcleo/rules.mk: BASE_ADDR 0x11800000 + 0x8000). */
OUTPUT_ARCH(arm)
ENTRY(_start)
SECTIONS
{
	. = 0x11808000;
	.text : { KEEP(*(.text.entry)) *(.text*) }
	.rodata : { *(.rodata*) }
	.data : { *(.data*) }
	. = ALIGN(4);
	_image_end = .;
	.bss (NOLOAD) : {
		_bss_start = .;
		*(.bss*) *(COMMON)
		. = ALIGN(8);
		. += 0x4000;
		_stack_top = .;
		_bss_end = .;
	}
	/DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }
}
