# Leo selective CPU profile

Run `python3 tools/leo-cpu-tests/test_profile.py` for effective Make flags,
non-Leo/debug/explicit-off scope, profile-switch rebuilds, and the real row
entry points at O0/O2 under ASan/UBSan with independent golden pixels/canaries.

RELEASE ARM QSD8250_LEO optimizes exactly leo_scanout_fast.o, IOS6LeoPPP.cpo,
IOS7LeoHFSFile.cpo, leo_cow.o and fat_locator.o. Existing kernel defaults stay
O0, soft-float is retained, and loop/SLP vectorization is explicitly disabled.
Board bootstrap, DMA ownership/completion and raw SDCC MMIO transport retain
existing compilation settings. The out-of-line row unit uses the same shared
volatile row helpers, with caller validation/IRQ exclusion unchanged.

MakeInc.leo-cpu uses the existing per-object CFLAGS_RM/CFLAGS_ADD hooks.
Only its five allowlisted objects are forced to rebuild on each component
build; this avoids stale flags when LEO_CPU_OPT is switched 1 -> 0 -> 1 without
cleaning any build artifacts. Set LEO_CPU_OPT=0 in the environment for an O0
comparison build. This is a compile-time option, not a phone boot argument.

Before delivery inspect actual compiler invocations and disassemble every
selected ARM object: no VFP/NEON instructions are permitted. Host performance
numbers are not HD2 FPS; full emulator boot and hardware A/B testing remain
separate requirements. No GPU changes or ad hoc timing/logging modifications
are bundled with this comparison.
