# QSD8250_LEO build notes

Kernel build log for the HTC HD2 port: how to build, what was broken, why,
and what still needs checking on hardware.
Target selection is covered separately in `docs/ios-target-selection.md`.

## Building

```bash
tools/build-leo.sh            # release (default)
tools/build-leo.sh debug      # release + assertions
tools/build-leo.sh release clean
```

Output: `xnu/BUILD/obj/<CONFIG>_ARM_QSD8250_LEO/mach_kernel` (stripped) and
`mach_kernel.sys` (symbols). Logs: `build-logs/`.

Host used: macOS 27, Xcode with Apple clang 21 and ld-27037 (ld-prime). No
external toolchain is needed.

### Which kernel config

| Config | Kernel personality (osfmk/bsd `MASTER.arm`) | Use |
|---|---|---|
| **RELEASE** | `config_embedded memorystatus jetsam freeze vm_pressure_events` (iOS) | **primary** |
| DEBUG | RELEASE + `debug mach_assert` | diagnostics |
| DEVELOPMENT | `EMBEDDED_BASE` only: **no** `config_embedded`, jetsam or memorystatus | not suitable for iOS 6 userland |

All ARM configs compile at `-O0` (`CFLAGS_*ARM` in `makedefs/MakeInc.def`).

### Current result (2026-10-06)

| Check | Result |
|---|---|
| `tools/build-leo.sh release clean` | exit 0 |
| `tools/build-leo.sh debug` | exit 0 |
| `file mach_kernel` | `Mach-O executable arm_v7`, flags `NOUNDEFS PIE` (`-pie -static` by design, `SLIDABLE`) |
| Entry (`LC_UNIXTHREAD` pc) | `__start` (0x800d18e0 in that build) |
| `__TEXT` vmaddr | 0x80001000 (virtBase 0x80000000) |
| Version string | `Darwin Kernel Version 13.0.0: … RELEASE_ARM_QSD8250_LEO` |
| Determinism | two clean builds: `__TEXT,__text` identical (sha256 `b85c762b…`); only `LC_UUID` and 2 build timestamps differ |
| Leo symbols present | `ios7leo_register_{display,hid_touch,sd}`, `ios7leo_prepare_{root_file,log_reader}`, `leo_cow_*`, `ios7leo_checkpoint`, `Leo_timebase_init`; `__start` literal pool holds 0x03800000 (SMI) and 0xaa200000 (MDP) |

## Fixes, with root causes

Each problem is listed in the order the build hit it.

| # | Symptom | Root cause | Fix |
|---|---|---|---|
| 1 | `make` cannot find `MakeInc.cmd` | The project path contains spaces (`iOS on HD2`), which make cannot handle | `tools/build-leo.sh` builds through a space-free symlink (`/bin/pwd` keeps the logical path) |
| 2 | `makesyscalls.sh: Permission denied` | The publication stored every file as 100644 | Restored 289 executable modes from `upstream/hd2bringup` |
| 3 | `No rule to make target build_exporthdrs_mi` (storage) | `IOStorageFamily` headers and sources referenced but not published | Imported Apple IOStorageFamily-155.5 (10.8 era, matches 2050) into `iokit/IOKit/storage` and `iokit/Kernel/Storage` |
| 4 | `leo_entry.h`/`leo_handoff.h: No such file` | Not published | **Reconstructed** from every use (see below) |
| 5 | SETUP host tools: implicit int / implicit decl errors | clang ≥ 16 makes these errors; the tools are pre-C99 | `HOST_CC` with `-Wno-error=` for those diagnostics |
| 6 | `library 'macho' not found` | Xcode no longer ships the iPhoneHostSideTools sparse SDK | `HOST_SPARSE_SDKROOT=/` (libSystem re-exports libmacho) |
| 7 | `version.h:1: invalid preprocessing directive` | The publication banner was inserted as a `#` line into `version.h.template` (and two `.sub`, two `.y` files) | Banner changed to a C comment |
| 8 | `###KERNEL_VERSION_MAJOR###` left in `version.h` | Stale artefact of #2 (template copied, `newvers.pl` failed) | Clean build |
| 9 | Kernel C: implicit-function-declaration, implicit-int, int-conversion errors | clang ≥ 16 promoted these diagnostics to errors | Kept as **warnings** for ARM in `MakeInc.def`, then audited (below) |
| 10 | C++ problems under C++17 | Modern default is gnu++17; xnu-2050 assumed gnu++98 | `CXXFLAGS_ARM = -std=gnu++98` |
| 11 | `IOStorageAttributes` has no `reserved0032` | The Leo drivers were written against the IOStorageFamily-116 32-bit layout | Ported the check: reject options except advisory `IsStatic`; ignore the opaque `bufattr` (set on every BSD I/O in 155) |
| 12 | `IOS7LeoMDPFault.h not found` (PE) | The header was not copied next to the PE like the other `IOS7Leo*` headers | Same-file copy into `pexpert/arm/` |
| 13 | kxld: `expected ')'` | Missing comma between two attributes; old compilers tolerated it | Comma added |
| 14 | `pf.c` `-Werror=cast-align` | Modern clang treats packed `ip6_hdr` members as 1-byte aligned | ARM: `-Wcast-align` warning instead of per-file `-Werror` (2 sites, audit item A3) |
| 15 | `compute_pageout_gc_throttle` conflicting types | K&R definition `()` vs prototype `(void *)` | `(__unused void *arg)`, as in later xnu |
| 16 | `bcopyinout.s` invalid instruction | Pre-UAL ("divided") ARM syntax; Xcode's `as` is now LLVM-only | 28 mnemonics converted to UAL (e.g. `ldmgtfd`→`ldmfdgt`, `ldrgebt`→`ldrbtge`) |
| 17 | `register expected` in `cswitch.s`, `bcopyinout.s`, … | `assym.s` was **empty**: clang now prints the genassym marker as `@DEFINITION#` | The `assym.s` sed rule accepts `[#@]DEFINITION#` |
| 18 | `kern_exec.c`: undeclared `POSIX_SPAWN_APPTYPE_OSX_*` | DEVELOPMENT config lacks `config_embedded`, while the headers took the embedded branch | Build RELEASE/DEBUG (the iOS personality); see the config table |
| 19 | `ios7leo_debug_putc` undeclared | Used before its definition; the prototype belongs in `leo_entry.h` | Added to the reconstructed header |
| 20 | ld: `Assertion failed: kindIs(Atom::Kind::anon)` | ld-prime requires `__nl_symbol_ptr` slots to be anonymous; `asm.h` used named `label$non_lazy_ptr` | `L_` prefix (assembler-local) in `LOAD_ADDR`/`LOAD_ADDR_GEN_DEF` |
| 21 | Undefined `ios7leo_register_*`, `leo_cow_*`, `ios7leo_log_putc` | `files.arm` still described the "entry-only image" while `AppleARMPE::start` calls the full Leo driver set | Added IOS7LeoDisplay/HIDTouch/SDLogger and leo touch/log/cow helpers |
| 22 | Undefined `mach_msg_destroy_from_kernel` | Current MIG emits it in KernelUser stubs (exc_user, task_access, …); 2050-era MIG did not | Implemented in `ipc_kmsg.c` on top of `ipc_kmsg_clean_body` (reply format from `ipc_kmsg_copyout_to_kernel`) |

## Reconstructed sources (replace if originals surface)

- `xnu/pexpert/pexpert/arm/leo_handoff.h`: 128-byte `ios7lab_leo_handoff`
  (31 used fields plus one reserved word) and the `IOS7LAB_LEO_*` constants.
  - Values fixed by code checks: version 1, bytes 128, flags 3, machine 2524,
    MDP 0xaa200000, framebuffer 480×800 RGB565, stride 960, 768000 bytes,
    5 loader checkpoints.
  - Values I chose, which the loader must use: magic `'LEOH'`, DT property
    `ios7lab-leo-handoff`, pixel-format code `'R565'`, stage base 0x5000.
  - Values derived from `locore.s` and `arm_vm_init.c`: early-framebuffer
    window 0x03800000–0x03b00000, SCTLR reject mask, 4 MB early-VM reserve.
- `xnu/pexpert/pexpert/arm/leo_entry.h`: prototypes of the PE functions that
  `arm_init.c` calls.

## Audit of downgraded diagnostics (full clean RELEASE compile)

| Item | Count | Verdict |
|---|---|---|
| A1 implicit function declarations | 62 sites (kernel + SETUP host tools) | **Safe on this target.** An implicit declaration returns `int`; on 32-bit ARM with soft-float that is ABI-identical for void, int, 32-bit integers and pointers. No implicitly declared function returns a 64-bit or floating-point value. Kernel sites: `serial_putc/getc`, `ovbcopy`, `Halt_system`, `set_mmu_ttb*`, `flush_mmu_tlb`, `pmap_find_phys_fvtp`, `pmap_expand`, `panic_ui_initialize`, `panic`, `pal_dbg_set_task_name`, `machine_startup`, `kext_get_kmod_info`, `kdp_raise_exception`, `{en,dis}able_preemption`, `console_is_serial`, `atomic_{in,de}cl`, `adler32_vec`, `find_user_regs`, `mach_msg_destroy_from_kernel` (MIG output) |
| A2 int-conversion | 9 | Safe on 32-bit: `addr64_t`→pointer for physical addresses below 4 GB (`loose_ends.c`), `uint8_t *`→`user_addr_t` (32-bit), `vm_offset_t`↔`pt_entry_t *` (kdp) |
| A3 cast-align (`pf.c`) | 2 | `in6_addr *`→`pf_addr *` from a packed `ip6_hdr`; the headers are 4-aligned in mbufs. Watch for alignment faults if PF+IPv6 is used |

## Userland VM ABI adapters (`osfmk/arm/ios7_compat.h`)

- The forced-on predicate is now a boot-arg: `ios7lab_vmabi=1` (LEO default)
  or `ios7lab_vmabi=0` (stock xnu-2050 paths). The value is parsed once and
  cached.
- A full audit found that the predicate covers both the 64-bit `mach_vm` wire
  ABI that iOS 6 most likely needs and iOS 7-only behaviour. Several LEO
  changes outside the predicate (trap 10, trap −3, pthread/workqueue,
  `VM_MAX_ADDRESS`, commpage) change behaviour regardless of it.
- Details and the required split are in `docs/ios-target-selection.md` §4.
- The Darwin identity stays at 13.0.0 (iOS 6).

## Kernel image integrity checks (ld-prime output)

- No `LC_DYLD_*` load commands: there are no dyld fixups, as a static kernel
  requires.
- All 1203 `__nl_symbol_ptr` slots hold absolute virtual addresses and none is
  zero. The hand-written `LOAD_ADDR` slots resolve correctly: `thread_wakeup`,
  `lck_rw_lock_*_gen` and `arm_init` carry the Thumb bit; `sectionOffset`,
  `ExceptionVectorsBase` and `intstack_top` are exact.

## Boot path (2026-10-07)

**Done:** cLK → GenericBooter (`xnu-hd2-leo`) → Leo Apple DT → 128-byte handoff
→ boot_args → this kernel.
- `artifacts/boot.img` is **hardware-test-ready**: 58/58 offline checks, and
  two builds are byte-identical.
- Details: `docs/leo-bootloader-plan.md` §0 and `tools/leo-boot/README.md`.
- Test: `docs/hd2-first-boot-test.md`.

Corrections to earlier notes:
- cLK's real addresses are kernel 0x11808000, **ramdisk 0x12200000
  (+0xa00000, not postmarketOS's +0x1000000)**, tags 0x11800100.
  Header addresses are ignored (`aboot.c:454-461`).
- cLK sends **no ATAG_MEM** (`target/htcleo/atags.c` `#if 0`).
- cLK never writes MDP registers; the SPL's scanout is inherited.

The kernel input is unchanged: RELEASE `mach_kernel` from `a834bf6`, sha256
`0ffc558f6b7669a39f54d21071c4ec92d7d89df10494db3e233ec9dd51c58d61`. No kernel
source change was needed for the boot path.

## Open items

- Hardware verification: 3 cold RAM boots reaching the same furthest
  checkpoint (`docs/hd2-first-boot-test.md`).
- Display unknowns: the inherited MDP state (U1), the effect of the forced
  PACK_ALIGN LSB (U2), and the kernel's DMA_P_START kick in LCDC mode (U3).
  The loader prints U1 on screen.
- XNU RAM is currently 0x20000000–0x2e700000 (231 MB). Using all of EBI1
  (~0x11800000–0x2e7c0000) needs a relocating loader.
- Gates G1–G4 in `docs/ios-target-selection.md` need the user's own iOS 6.1.6
  IPSW.
