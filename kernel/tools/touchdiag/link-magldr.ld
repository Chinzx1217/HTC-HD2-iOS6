/* MAGLDR zImage variant: same layout as link.ld but with the zImage header
 * (.text.zimage) first, at the HD2 kernel load address, and _zimage_start as
 * the entry. _zimage_len feeds the header's end-of-image word. */
OUTPUT_ARCH(arm)
ENTRY(_zimage_start)
SECTIONS
{
	. = 0x11808000;
	.text : { KEEP(*(.text.zimage)) KEEP(*(.text.entry)) *(.text*) }
	.rodata : { *(.rodata*) }
	.data : { *(.data*) }
	. = ALIGN(4);
	_image_end = .;
	_zimage_len = _image_end - 0x11808000;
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
