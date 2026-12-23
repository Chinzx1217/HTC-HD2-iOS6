ENTRY(checkin_gate)
gate_syscall = 0x3be70;
original_workspace_helper = 0x3bcac;
errno_stub = 0x3bce4;
SECTIONS {
  . = 0x215c;
  .payload : { *(.text.checkin_gate) *(.text) *(.text.*) *(.rodata*) }
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) }
  ASSERT(SIZEOF(.payload) <= 460, "check-in wrapper exceeds verified zero padding")
}
