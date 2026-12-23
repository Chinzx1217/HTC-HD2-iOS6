# HTC HD2 boot-loader plan: cLK → GenericBooter → QSD8250_LEO XNU

Status: **implemented; `artifacts/boot.img` is hardware-test-ready** (2026-10-06/07).
It passes 58/58 offline checks and is not yet run on an HD2. Test procedure:
`docs/hd2-first-boot-test.md`. Tooling and archived branches: `tools/leo-boot/`.
Kernel branch: `ios6-target`.

## 0. Implementation status and corrections to this plan

**Built from:**

| | |
|---|---|
| GenericBooter | branch `xnu-hd2-leo`, 7 commits on `e38e050` |
| DeviceTrees | branch `xnu-hd2-leo`, 1 commit on `ad97155` |
| hd2-boot tooling | `a53c8f5` |
| kernel | `a834bf6`, `0ffc558f…` |
| boot.img sha256 | `17511adfd8e85fb25876a020faf53f82e13b6d4d9d01522700918e5d6d76c6e8` |

**Where the implementation deliberately differs from this plan, with evidence:**

1. **Loader checkpoint meanings** (replaces section 10's loader rows):
   - `5000` is drawn on the *inherited* scanout before the switch.
   - `5001`: display transitioned.
   - `5002`: ATAGs, machine type and command line validated, RAM plan set.
   - `5003`: Mach-O loaded.
   - `5004`: flattened DT handoff located.
   - `5005`: contract checked, jumping.
   - `checkpoint_count = 5` = loader stages 1–5.
2. **Device-tree conversion uses dtc YAML, not the FDT.** An FDT keeps no
   types, and Apple values are little-endian. dtc YAML is typed. Every value is
   still cross-checked against an independently built `.dtb` (56/56).
3. **GenericBooter fixes beyond section 8.2:**
   - `-ffreestanding`: GCC fused `malloc`+`bzero` into a missing `calloc`.
   - `-mno-unaligned-access`: GCC emitted unaligned `LDR` for packed
     structs, which faults with the MMU off.
4. **GenericBooter `O=` builds are broken** (`Makefile:363` uses `$(srctree)`
   for `autoconf.h`). Every build therefore uses a fresh git worktree at the
   exact commit.
5. **boot.img tools:**
   - Ubuntu noble's `mkbootimg` imports a `gki` module it does not ship; a
     stub that raises if called is put on `PYTHONPATH`.
   - `mkbootimg` writes `ramdisk_addr = 0` for an empty ramdisk
     (`/usr/bin/mkbootimg:199-200`); cLK ignores header addresses.
   - `abootimg` refuses ramdisk-less images (tool limitation; cLK accepts
     them).
   - Validation therefore uses `unpack_bootimg`, a parser written from cLK's
     own `struct boot_img_hdr`, and a raw `od` decode.
6. **VM dependency added:** `python3-yaml` (preinstalled on Ubuntu desktop).
7. **Runtime device tree verified by executing GenericBooter's own
   `core/device_tree.c`** on the VM. The only host adaptation is making
   `DeviceTreeNodeProperty.length` 32-bit, as it is on target.
   - Unpatched `e38e050` gives the same output on the host, because the
     `node[-1]` read happens to see zero there.
   - On the ARM target that memory is arbitrary, so the fix removes real
     undefined behaviour.
8. **Reproducible:** `SOURCE_DATE_EPOCH` comes from the GenericBooter commit.
   Two builds are byte-identical.
9. **Independent adversarial review** of patches 0001–0006 found no blocker.
   - **MEDIUM fixed (commit 7):** the live MDP retarget required LCDC to be
     running. A cLK built with DISPLAY_SPLASH_SCREEN switches LCDC off
     before the jump, which would leave the panel dark while every check
     passed.
   - **LOW, accepted and documented:**
     - The booter has no exception vectors. Installing VBAR on an
       unconfirmed Scorpion feature, or overwriting cLK's reset vector at
       0x0, is riskier than the problem.
     - `macho_rebase` applies `r_address` relative to the file. That is only
       correct because slide == vm_bias makes it a no-op for this kernel.
   - **NOTE:**
     - The DT size is over-counted by 56 bytes, never under-counted.
     - Child order is reversed.
     - The kernel's optional memory witness reports BAD_HANDOFF by design.


This document plans how the RAM-bootable `boot.img` gets built. It covers what
the boot chain must do and where every value comes from. Each value carries a
confidence label:

- **V**: verified by reading primary source (file:line given).
- **I**: inferred from several sources; reasoning given.
- **R**: reconstructed or chosen by us; it must stay isolated and replaceable.
- **U**: unknown; must be observed on hardware.

## Source revisions audited

| Component | Revision | Path in this doc |
|---|---|---|
| xnu-hd2 (this repo) | `f00412c` | `xnu/...` |
| GenericBooter (HTC-Leo-Revival-Project) | `e38e050` | `GB/...` |
| DeviceTrees (HTC-Leo-Revival-Project) | `ad97155` | `DT/...` |
| cLK (HTC-Leo-Revival-Project) | `4a91b0e` | `cLK/lk/...` |
| HtcLeoPkg (UEFI for HD2) | `main`, cloned 2026-10-06 | `HLP/...` |
| Legacy HD2 Linux (marc1706/hd2_kernel) | `f4951cd` (the commit HtcLeoPkg cites) | `hd2k/...` |
| Mainline-based Leo Linux (HTC-Leo-Revival-Project/linux) | `17e4827` | `leo-linux/...` |

---

## 1. Component map

```
macOS (known-good, unchanged)              Ubuntu 24.04 arm64 VM (boot packaging only)
─────────────────────────────              ─────────────────────────────────────────────
xnu-hd2/ (ios6-target)                     ~/hd2-boot/
  tools/build-leo.sh  ──► mach_kernel ───►    inputs/mach_kernel        (copied, sha256 checked)
  xnu/pexpert/pexpert/arm/leo_handoff.h ─►    inputs/leo_handoff.h      (copied; single source of truth)
                                              genericbooter/  (git clone + branch xnu-hd2-leo)
                                              devicetrees/    (git clone + branch xnu-hd2-leo)
                                              clk-reference/  (read-only clone, never built)
                                              scripts/        (fdt2adt.py, mkimg3.py, build-boot.sh)
                                              build/  logs/  artifacts/boot.img
fastboot boot artifacts/boot.img  ◄─────────  artifacts/ (+ .sha256, build log)
```

---

## 2. Verified boot chain

### 2.1 cLK `fastboot boot` (all V)

| Step | Fact | Source |
|---|---|---|
| Handler | `fastboot_register("boot", cmd_boot)` | `cLK/lk/app/aboot/aboot.c:652` |
| Header check | only `sz >= sizeof(hdr)`; **no magic check** | `aboot.c:436-441` |
| Page size | header page_size is honoured only for eMMC; htcleo is NAND, so the NAND page size is used (2048, I) | `aboot.c:446,691`; `target/htcleo/init.c:235-238` |
| Load addresses | **hard-coded; header addresses ignored** | `aboot.c:454-461` |
| KERNEL_ADDR | `BASE_ADDR+0x8000` = **0x11808000** | `target/htcleo/rules.mk:17,19` |
| RAMDISK_ADDR | `BASE_ADDR+0xa00000` = **0x12200000** (not postmarketOS's 0x12800000) | `rules.mk:20` |
| TAGS_ADDR | **0x11800100** | `rules.mk:18` |
| Download buffer | SCRATCH_ADDR 0x12C00000, max 0x15300000 | `rules.mk:21`; `aboot.c:672` |
| Ramdisk | optional; with size 0, no ATAG_INITRD2 is emitted | `aboot.c:141-146` |

The kernel slot is **0x11808000–0x12200000 (0x9F8000 bytes ≈ 9.97 MB)** if a
ramdisk is ever added. Without a ramdisk nothing else lands there, but we keep the
payload inside this budget anyway.

### 2.2 cLK → "Linux" handoff (V unless marked)

| Item | Value | Source |
|---|---|---|
| r0 | 0 | `cLK/lk/target/htcleo/htcleo_boot_s.S` (`MOV R0,#0; BLX R9`) |
| r1 | **2524** (`LINUX_MACHTYPE`) | `target/htcleo/init.c:18,193-196`; HtcLeoPkg `PcdMachType 0x9DC` (`HLP/Platforms/HtcLeo/HtcLeoPkg.dsc:53`) |
| r2 | 0x11800100 (ATAG list) | `aboot.c:461` |
| CPU mode | SVC | `cLK/lk/arch/arm/crt0.S:200-201` |
| IRQ | masked (`enter_critical_section`); VIC master disabled and all VIC interrupts masked | `arch/arm/ops.S:35-38`; `target/htcleo/htcleo_boot.c:15-26` |
| FIQ | not touched by cLK on this path (**U**) | — |
| MMU / D-cache / I-cache / L2 | all off; D-cache cleaned and invalidated earlier; L2 banks and L1 D invalidated in the stub | `arch/arm/cache-ops.S:121-173`; `htcleo_boot_s.S` |
| VFP | FPEXC = 0 | `htcleo_boot_s.S` |
| ACTLR | bits 6 and 21 cleared by cLK | `htcleo_boot_s.S` |
| Visible signal | **the camera flash LED fires** (GPIO 0xA9000814) immediately before the jump | `htcleo_boot_s.S` |
| Display | **left running**: `display_shutdown()` is compiled out (DISPLAY_SPLASH_SCREEN commented) | `aboot.c:219-221`; `rules.mk:32` |

### 2.3 ATAGs from cLK (V, `aboot.c:137-208`; `target/htcleo/atags.c`)

| Order | Tag | Content |
|---|---|---|
| 1 | ATAG_CORE 0x54410001 | size 2 (no flags) |
| 2 | ATAG_INITRD2 0x54420005 | only if ramdisk_size > 0: 0x12200000, size |
| 3 | **"MAGL" 0x4C47414D** (cLK private) | 0x004b4c63 ("cLK"), version 13 |
| 4 | ATAG_MSM_PARTITION 0x4d534d70 | NAND partition table |
| 5 | ATAG_CMDLINE 0x54410009 | boot.img cmdline (plus `androidboot.mode=offmode_charging` only when charging) |
| 6 | ATAG_NONE | — |

- **No ATAG_MEM.** It is `#if 0` in `target/htcleo/atags.c:4-12`.
- The disabled code holds three candidate sizes: `0x1e400000` (haret), `0x1E7C0000` (kernel config) and **`0x1CFC0000` (kernel config with Bravo DSP)**.
- **Evidence of a different cLK on the original author's device:** `xnu/pexpert/arm/IOS7LeoMemoryPolicy.h` says "exact one-bank legacy table **observed on hardware**": bank 0x11800000 + 0x04000000. This repo's cLK cannot produce that.
  - **U**: which cLK build your HD2 runs, and which tags it really sends.
  - The loader therefore *displays* what it sees (section 9).

### 2.4 GenericBooter today (`GB/`, audited; V unless marked)

| Area | Current behaviour | Source |
|---|---|---|
| HD2 target | `CONFIG_BOARD_HTC_HD2` (depends on `PROC_CORTEX_A8`); TEXT_OFFSET **0x11808000** | `GB/Kconfig:36-38`; `GB/arch/arm/Makefile:54,86` |
| defconfig | none in repo | — |
| Output | `all: uImage`: objcopy → `vmlinux.raw`, then `mkimage` (needs u-boot-tools) | `GB/arch/arm/Makefile:65,76-77` |
| Booter size cap | 64 KB (`. = _start + 65536`) | `GB/arch/arm/common/linkerscript.lds.S:105` |
| Payload | Img3 blobs appended after `__end`: `.mach` (`krnl`), `.ramdisk` (`rdsk`), `.devicetree` (`dtre`); all three mandatory at link time | `GB/images/Makefile:1-13`; `lds:108-110`; `GB/init/bootx.c:219-230` |
| Entry | `cpsid if,#0x13` (SVC, IRQ+FIQ masked), 4 KB stack, `corestart_main(r0,r1,r2)` | `GB/arch/arm/common/start.S:26-50` |
| ATAGs | parsed (MEM, CMDLINE, INITRD2) because `#if !A \|\| !B` is always true | `GB/init/main.c:135-158` |
| HD2 overrides | **physBase 0x20000000, memSize 256 MB, cmdline `rd=md0 -v -s debug=0x16f kprintf=1`** (overwrites cLK's), malloc at top 24 MB | `GB/init/main.c:161-171` |
| machine type | r1 received, **never stored** (`boot_args.machineType = 0`) | `GB/init/main.c`, `bootx.c` |
| Video | **never set** (all 0) | `GB/init/bootx.c` |
| Framebuffer console | 0x02A00000, **32-bit pixels**, stride 1920; also memsets 0x02B00000 | `GB/arch/arm/plat-htchd2/fb.c:18-62` |
| MDP | **never programmed** | grep: no 0xAA2…, no DMA_P |
| Mach-O | LC_SEGMENT/LC_UNIXTHREAD; requires LC_DYSYMTAB; rebases local relocs (len 2, VANILLA only) | `GB/core/macho_loader.c:144-229` |
| Kernel placement | `physBase + 0x1000`; bzero first 64 MB of physBase | `GB/init/bootx.c:568-575` |
| Device tree input | **Apple flattened DT** (`DTInit` + `DT__RecreateFlattenedTree`); **no FDT/libfdt support** | `GB/init/bootx.c:362-381` |
| `/chosen` | `CreateMemoryMapNode` **adds a second `chosen` node** | `GB/init/bootx.c:347`; `GB/core/device_tree.c:196-197` |
| DT parser defects | `node[level-1]` with level 0 (`node[-1]`); depth ≤ 10; unbounded `strcpy` into 32-byte names | `GB/core/device_tree.c:289,900,919` |
| topOfKernelData | `align_up(pos, 1MB)` computed **before** boot_args is reserved → boot_args can land **exactly on** the L1 table | `GB/init/bootx.c` `prepare_finalized_boot_args` |
| clearFB hack | memset 0x02A00000, 0xBB800, unconditional, before the jump | `GB/init/bootx.c` (`c561fbe`) |
| Jump | clears SCTLR V/I/C/M; ICIALLU+ISB only; no D-clean, no TLB/BP invalidate; **Cortex-A8 ACTLR L2 bit write on a Scorpion**; r0 = r1 = boot_args PA | `GB/arch/arm/common/start.S:71-126` |
| UART / puts | writes bytes to UART_MR1 (0xA9A00000+0), no ready poll; `puts` passes a `char` as a pointer (a bad dereference when GCC turns `printf("…\n")` into `puts`) | `GB/arch/arm/plat-htchd2/debug.c:65-116` |

### 2.5 What `__start` and the Leo PE require (V, xnu-hd2)

| Requirement | Source |
|---|---|
| r0 = **physical** boot_args pointer; MMU may be off (locore builds its own L1) | `xnu/osfmk/arm/locore.s:52-60,184-187` |
| L1 table at `topOfKernelData`; locore writes entries but does **not** zero it ("Loader zeros all 4096 TTB words") | `locore.s:88,140-162` |
| Identity maps: PC's 1 MB section, SMI 0x03800000–0x03B00000, MDP 0xAA200000; all RAM at virtBase | `locore.s:114-162` |
| `deviceTreeP` must be a **virtual** address. DTInit runs before `arm_vm_init`, with only the locore maps | `xnu/pexpert/arm/common/pe_init.c:115,134`; `xnu/osfmk/arm/arm_init.c` |
| boot_args Revision 1, Version 2, virtBase 0x80000000, physBase/memSize 1 MB-aligned, memSize ≤ 1 GB, `virtBase+memSize ≤ 0xAA200000` | `xnu/pexpert/arm/pe_qsd8250_leo.c:512-531` |
| `topOfKernelData ≥ physBase`, 16 KB-aligned, `top + EARLY_VM_RESERVE ≤ RAM end` | same |
| machineType 2524 | same |
| Video: 480×800, rowBytes 960, depth 16, base 4-aligned, base..base+768000 inside 0x03800000–0x03B00000 | same |
| RAM must not overlap the SMI framebuffer window or the MDP window | same |
| **Live MDP DMA_P:** `(CONFIG & 0x06003f80) == 0x02002100`, SIZE `(800<<16)\|480`, IBUF_ADDR = v_baseAddr, Y_STRIDE 960, OUT_XY 0 | `pe_qsd8250_leo.c:533-539` |
| `/chosen/ios7lab-leo-handoff`, 128 bytes, fields as in section 6 | `pe_qsd8250_leo.c:778-799` |
| Root personality: `IONameMatch 'qsd8250,htcleo'` (compared with root `name`, `compatible`, `device_type`, `model`) | `xnu/iokit/KernelConfigTables.cpp:45-51`; `xnu/iokit/Kernel/IODeviceTreeSupport.cpp:821-836` |
| `arm-io` and `cpu` nodes matched by name/device_type | `KernelConfigTables.cpp:55-63` |
| If `/chosen/memory-map` contains `DeviceTree`, the kernel **frees** that physical range after copying | `IODeviceTreeSupport.cpp:146-198,276-322` |
| Mach-O relocations: our ld-prime kernel has 36204 local relocs, **all** `len=2 type=VANILLA ext=0 pcrel=0`, plus LC_DYSYMTAB. GenericBooter's rebase accepts all of them **unchanged** | checked against `RELEASE_ARM_QSD8250_LEO/mach_kernel` |

---

## 3. VM build environment

### 3.1 Toolchain choice: **GNU `arm-none-eabi` (GCC 13.2 + binutils 2.42) from Ubuntu 24.04**

- GenericBooter is a Kbuild tree built with `$(CROSS_COMPILE)gcc/ld/objcopy`. It links through the gcc driver with **`-lgcc`**: `printf`/`libc_stub` use `/` and `%`, and Cortex-A8/Scorpion have no hardware divide.
- Its linker script uses **GNU ld behaviour** (`CONSTRUCTORS`, `=0` fill, and input files named inside the script: `.mach : { images/Mach.o }`).
- `ld -r -b binary` and `objcopy --rename-section` package the images.
- **Why not clang+lld:**
  - lld does not auto-load files named in a script.
  - `-lgcc` would need compiler-rt builtins for armv7a-none-eabi, which Ubuntu does not ship as a bare-metal package.
  - It would require linker-script and Makefile rewrites, i.e. a new variable with no benefit.
- **Why GCC 13 (not 14+):** GCC 14 turns the existing `puts(char)` → `uart_putchar(char *)` mismatch (`GB/arch/arm/plat-htchd2/debug.c:116`) into a hard error. We fix that bug anyway, but 13.2 builds the untouched tree for a baseline comparison. Noble ships **13.2.rel1**.
- **Why not `gcc-arm-linux-gnueabihf`:** that is a hard-float Linux-ABI toolchain. GenericBooter is bare metal and soft-float (`-msoft-float`).
- **Multilib check (to run in the VM before building):**
  - `arm-none-eabi-gcc -march=armv7-a -msoft-float -print-libgcc-file-name`
  - `-print-multi-lib`
  - If the armv7-a soft-float multilib is missing, the default (armv4t, soft-float) libgcc is interworking-safe for `__aeabi_uidiv*`, but we record which one was linked.

### 3.2 Required packages (Ubuntu 24.04 "noble", arm64; versions checked on packages.ubuntu.com)

| Package | Version | Why |
|---|---|---|
| `build-essential` | — | host `gcc` (`HOSTCC = gcc`, `GB/Makefile:246`, for Kconfig `conf`); `cpp` for preprocessing `.dtsi` (`DT/Makefile:1-2`); `make` |
| `gcc-arm-none-eabi` | 15:13.2.rel1-2 | cross compiler + libgcc |
| `binutils-arm-none-eabi` | 2.42-1ubuntu1+23 | GNU ld/objcopy/objdump/readelf (pulled in by the above) |
| `device-tree-compiler` | 1.7.0-2build1 | `dtc`, DTS → FDT |
| `mkbootimg` | 1:34.0.4-1build3 | AOSP `mkbootimg` (v0 header) and `unpack_bootimg` |
| `abootimg` | 0.6-1.1 | independent second parser to verify boot.img headers |
| `git` | — | clones, pinned revisions, per-change commits |
| `python3` | 3.12 (preinstalled) | converter, Img3 packer, validator |
| `python3-yaml` | 6.0.1 (preinstalled on desktop) | reads dtc's typed YAML output (`scripts/dts2adt.py`) |

**Not needed** (each was considered):
- `libncurses-dev`: menuconfig only; we commit a `.config`/defconfig.
- `flex`/`bison`: Kconfig parsers are shipped (`GB/scripts/Makefile.lib:161`).
- `u-boot-tools`: we add a `vmlinux.raw` make target instead of building a uImage.
- `libnewlib-arm-none-eabi`: the booter is `-nostdlib`.
- `clang`/`lld`/`llvm`.
- 32-bit multiarch/compat libraries: the cross toolchain is native arm64.
- `perl`.
- `fastboot` / `android-sdk-platform-tools`: not required in the VM unless you choose VM USB passthrough for flashing tests (see section 11).

---

## 4. Memory and load-address map (first boot)

| Range (physical) | Use | Source / confidence |
|---|---|---|
| 0x00000000–0x04000000 | SMI 64 MB (OEMSBL/AMSS below 0x02500000) | `hd2k/board-htcleo.h:25-30`; HLP mem map (V) |
| 0x02A00000 | framebuffer inherited from SPL (scanned by MDP at cLK handoff) | I (strong): `cLK/lk/target/htcschubert/init.c:194-195` "relocate framebuffer to leos adress"; mainline DTS `framebuffer@2a00000` size 0xc0000 |
| **0x03800000–0x03B00000** | **XNU framebuffer** (legacy Linux `MSM_FB_BASE/SIZE`); identity-mapped by locore | V: `hd2k/board-htcleo.h:37-38`; `xnu/osfmk/arm/locore.s:142-156` |
| 0x10000000–0x11800000 | QDSP6 | V: `HLP/.../QSD8250PkgMem.c:44` |
| 0x11800000 | BASE_ADDR; 0x11800100 = ATAGs | V |
| 0x11808000–~0x11F00000 | **GenericBooter + embedded Img3 payload** (code ≤ 64 KB, then krnl/dtre) | V (`lds`); size computed at build |
| 0x12200000 | cLK ramdisk slot (unused: no ramdisk) | V |
| 0x12C00000–… | fastboot download buffer (holds boot.img; dead after handoff) | V |
| **0x20000000** | **XNU physBase** (GenericBooter's existing HD2 value) | V: `GB/init/main.c:163` |
| 0x20001000 | kernel `__TEXT` (vmaddr 0x80001000) | V |
| … | kernel segments, DT, boot_args, then `topOfKernelData` (16 KB-aligned), then L1 table plus arm_vm_init tables | V |
| 0x28000000–0x28100000 | cLK image (dead after handoff, inside XNU RAM) | V: `cLK/lk/target/htcleo/rules.mk:13-14` |
| **0x2E700000** | **end of XNU RAM** (memSize 0x0E700000 = 231 MB) | R, see below |
| 0x2E7C0000 | "Bravo-DSP-safe" EBI1 end used by the original loader | V: `xnu/pexpert/arm/IOS7LeoMemoryPolicy.h:14`; cLK `atags.c` comment |
| 0x2FFB0000 / 0x2FFC0000 | cLK reboot reason / RAM console | V: `cLK/lk/target/htcleo/init.c:200-201`; `hd2k` |
| 0xAA200000 | MDP registers (DMA_P at +0x90000, LCDC_EN at +0xE0000) | V |

**Choosing physBase 0x20000000 and memSize 0x0E700000 (R):**
- 0x20000000 is GenericBooter's existing HD2 value.
- It keeps the kernel far from the running booter (0x11808000) and the fastboot buffer (0x12C00000).
- It also avoids GenericBooter's 64 MB `bzero` hitting the booter. GB's audit shows that `physBase = 0x11800000` would destroy the running booter.
- The end, 0x2E700000, is the original author's Bravo-DSP-safe end rounded down to 1 MB. It never touches the reboot-reason or RAM-console pages.
- It passes every `leo_video_ok` check: RAM 0x20000000–0x2E700000 is clear of the SMI and MDP windows, and 0x80000000 + memSize ≤ 0xAA200000.
- 231 MB is below the 3GS's 256 MB. That is enough for kernel bring-up, but the full EBI1 range (~0x11800000–0x2E7C0000) needs a relocating loader later; that is a later step.

---

## 5. ATAG → boot_args mapping (our adapted loader)

| boot_args field | Value | Derived from | Confidence |
|---|---|---|---|
| Revision / Version | 1 / 2 | `pe_qsd8250_leo.c:517`; `boot.h:58-60`; GB `bootx.c:278-279` already | V |
| virtBase | 0x80000000 | GB `bootx.c:280`; kernel check | V |
| physBase / memSize | 0x20000000 / 0x0E700000 | plan in section 4 (no ATAG_MEM from cLK) | R |
| topOfKernelData | `align_up(end of kernel+DT+boot_args, 1 MB)`, **after** boot_args is reserved; 16 KB at top zeroed | kernel/locore contract; fixes GB bug | V (requirement) / R (value) |
| Video.v_baseAddr | 0x03800000 | section 7 | I |
| Video.v_display / rowBytes / width / height / depth | 1 / 960 / 480 / 800 / 16 | `pe_qsd8250_leo.c:524-526` | V |
| machineType | r1, **required == 2524**, else the loader halts with an on-screen code | `pe_qsd8250_leo.c:523`; cLK `init.c:18` | V |
| deviceTreeP / Length | **VA** of the flattened Apple DT / its size | GB `bootx.c:517-519`; `pe_init.c:115` | V |
| CommandLine | ATAG_CMDLINE (boot.img cmdline), ≤ 255 chars; GB's hard-coded `rd=md0 …` removed | `aboot.c:168-204` | V |
| (ATAG_MEM, if any) | **displayed and logged only, not trusted** | section 2.3 | U |
| (ATAG_INITRD2) | none expected; if present it is shown and ignored | — | V |

---

## 6. The 128-byte handoff (`/chosen/ios7lab-leo-handoff`)

- **Contract source:** `xnu/pexpert/pexpert/arm/leo_handoff.h` (**R**econstructed; field *names* and semantics come from the kernel, while field *order*, magic, property name, pixel-format code and stage base were chosen by us).
- The loader includes **that same file** (copied into the VM build and hash-checked), so both sides always agree. All fields are `uint32_t`, little-endian, at 4-byte offsets.
- The struct is 128 bytes (static assert at `pe_qsd8250_leo.c:34`). Apple DT property values are 4-byte aligned.
- All addresses are **physical**.

**Consumers:**
- **S9** = mandatory validation in `PE_init_SocSupport_stub` (`pe_qsd8250_leo.c:784-799`). A mismatch halts the boot with reason 4.
- **FC** = optional "functional context" diagnostics (`pe_qsd8250_leo.c:373-485`). A mismatch only sets `LEO_MEMORY_STATUS_BAD_HANDOFF`; its sole consumer is the SD logger (`IOS7LeoSDLogger.cpp:215`).

| Off | Field | Consumer | Our value / data source | Conf. |
|---|---|---|---|---|
| 0 | magic | S9, FC | `'LEOH'` (`IOS7LAB_LEO_MAGIC`) | R |
| 4 | version | S9 (`==1`), FC | 1 | V |
| 8 | bytes | S9 (`==128`), FC | 128 | V |
| 12 | flags | S9 (`==3`), FC | 3. **Meaning not evidenced**; required by the kernel | V(value)/U(meaning) |
| 16 | machine | S9 (`==2524`), FC | r1 from cLK | V |
| 20 | entry_sctlr | S9 (`& 0x72000005 == 0`), FC | SCTLR read in the final jump path, patched into the flattened DT | V(field)/R(mask) |
| 24 | entry_cpsr | S9 (`(cpsr & 0x23f) == 0x13`), FC | CPSR read in the final jump path (SVC, ARM state) | V |
| 28 | entry_atags | FC only | r2 (0x11800100) | V |
| 32 | atags_end | FC only | end of the ATAG list walked by the loader | V |
| 36 | loader_start | FC only | 0x11808000 | V |
| 40 | loader_end | FC only | end of the booter image (code + Img3 payload) | V |
| 44 | initrd_start | FC only | 0 (no cLK ramdisk). FC then fails by design: we are not the original "initrd-resident" loader | V |
| 48 | initrd_end | FC only | 0 | V |
| 52 | memory_base | S9 (`== boot_args.physBase`), FC | 0x20000000 | R |
| 56 | memory_bytes | S9 (`== memSize`), FC | 0x0E700000 | R |
| 60 | top_of_kernel_data | S9 (`== boot_args.topOfKernelData`), FC | computed | V |
| 64 | kernel_extent | FC only | kernel VM span (high − low vmaddr) | I |
| 68 | mdp_physical | S9 (`== 0xaa200000`) | 0xAA200000 | V |
| 72 | dma_config | S9 (`(x & 0x06003f80) == 0x02002100`) | **DMA_P_CONFIG read back after programming** | V |
| 76 | dma_size | S9 (`== (800<<16)\|480`) | read back | V |
| 80 | dma_address | S9 (`== Video.v_baseAddr`) | read back (IBUF_ADDR) | V |
| 84 | dma_stride | S9 (`== 960`) | read back | V |
| 88 | dma_xy | S9 (`== 0`) | read back | V |
| 92 | width | S9 (480) | 480 | V |
| 96 | height | S9 (800) | 800 | V |
| 100 | row_bytes | S9 (960) | 960 | V |
| 104 | pixel_format | S9 (`== IOS7LAB_LEO_RGB565`) | `'R565'` | R |
| 108 | framebuffer_bytes | S9 (768000) | 768000 | V |
| 112 | checkpoint_count | S9 (`== 5`) | 5, the number of loader stages completed (section 9) | V(value) |
| 116 | reserved0 | S9 (`== 0`) | 0 | V |
| 120 | reserved1 | S9 (`== 0`) | 0 | V |
| 124 | reserved2 | none | 0. **Padding only.** Present because the kernel asserts 128 bytes and uses only 31 words | R |

**Isolation.** All handoff and Leo-specific code lives in one new file,
`genericbooter/arch/arm/plat-htchd2/leo_handoff.c`, built only for
`CONFIG_BOARD_HTC_HD2`. It includes the shared header unmodified. Replacing it
with the original loader later means deleting one file and one hook call.

---

## 7. Framebuffer / display analysis

**Facts (V):**
1. cLK on htcleo **writes no MDP register**. It reads the scanout base from `MDP+0x90008` and treats it as RGB565 480×800 (`cLK/lk/target/htcleo/platform.c:20-38`). The panel and LCDC are inherited from the HTC SPL. LCDC is free-running (`DISPLAY_TYPE_LCDC=1`, `rules.mk:33`).
2. The SPL's base is very likely 0x02A00000 (I, see section 4).
   - GenericBooter draws 32 bpp there, which contradicts cLK's RGB565 view. GB's own `clearFB` clears 0xBB800 bytes, which is a 16-bpp size.
   - HtcLeoPkg *reconfigures* to 32 bpp in PrePi (`HLP/QSD8250Pkg/Library/FrameBufferConfigLib/FrameBufferConfigLib.c:42-95`). That explains GB's 32-bpp assumption, but it does **not** apply under cLK.
3. **The kernel requires** scanout inside 0x03800000–0x03B00000, RGB565, stride 960, and `(CONFIG & 0x06003f80) == 0x02002100`.
   - Decoding with MDP 3.1 bits (`hd2k/mdp_hw.h:719-756`): bit 7 `PACK_ALIGN` must be **LSB (0)**, bits 8–13 the RGB pack pattern, bits 25–26 = 1 (RGB565 input).
   - HtcLeoPkg 16-bpp gives 0x03102196 and legacy Linux sets `DMA_PACK_ALIGN_MSB` (`hd2k/mdp_lcdc.c:152-157`). **Both fail this check.**
   - cLK's generic (unused on htcleo) `lcdc_init` value 0x0310213F passes.
4. Upstream `hd2bringup` used 0x02A00000 with contradictory depth and stride (`upstream/hd2bringup:pexpert/arm/pe_qsd8250_leo.c:302-306`). The 0x038xxxxx window, the live-DMA_P check and the RGB565 contract are **all** Garysss123's. **Their loader must have reprogrammed DMA_P** (I, strong): nothing else in the cLK chain could place IBUF_ADDR at 0x038xxxxx or clear PACK_ALIGN.

**Loader action (in `leo_handoff.c`):**
- Follow HtcLeoPkg's proven `ReconfigFb` sequence (`FrameBufferConfigLib.c:42-95`) and change only what the kernel checks:
  1. **Record** the inherited DMA_P CONFIG, SIZE, IBUF_ADDR, Y_STRIDE, OUT_XY and LCDC_EN, and draw them on screen (resolves unknown U1 below).
  2. Clear 768000 bytes at 0x03800000 (uncached; MMU off).
  3. LCDC_EN (0xAA2E0000) ← 0.
  4. CONFIG ← `(old & ~0x06003f80) | 0x02002100`. This keeps the SPL's panel-facing bits (DST bits, OUT_SEL, dither).
  5. SIZE ← `(800<<16)|480`, IBUF_ADDR ← 0x03800000, Y_STRIDE ← 960, OUT_XY ← 0.
  6. LCDC_EN ← 1.
  7. Read all five registers back into the handoff.
- GenericBooter's console (`fb.c`) is changed to **RGB565, stride 960, base 0x03800000**. The unconditional `clearFB(0x02A00000)` and the `0x02B00000` memset are removed for HD2.
- **Risk (U2):** changing PACK_ALIGN from MSB to LSB may mis-pack the 18-bit LCDC output (wrong colours). The kernel forces this value; the original author's loader must have used it too. Wrong colours alone do not block the boot.

**Kernel refresh model (V):** the kernel writes MDP+0x44 and polls/clears bit 14 at +0x24/+0x28 (`pe_qsd8250_leo.c:131-171`). With free-running LCDC (V) the panel scans continuously, so pixels appear even if DMA_P "done" never asserts. **U3:** whether bit 14 asserts in LCDC mode affects only refresh bookkeeping.

---

## 8. Required changes

### 8.1 DeviceTrees (`DT/ARM/QSD8250-HTC-LEO/devicetree.dtsi`), on branch `xnu-hd2-leo`

| Change | Why (evidence) |
|---|---|
| Root `compatible = "qsd8250,htcleo"` (drop `"arm,realview-pb-a8", "AppleARM"`) | the only AppleARMPE personality in a LEO build is `IONameMatch 'qsd8250,htcleo'` (`KernelConfigTables.cpp:45-49`). RealView identity is wrong for this board. The root registry name becomes the first `compatible` entry (`IODeviceTreeSupport.cpp:184-187`) |
| Keep `model = "HTC Leo"` | used for the PE model name (`AppleARMPE.cpp`, `IOPlatformExpert.cpp:1195`). The iOS-userland identity (`iPhone2,1`/`N88AP`) is a later, userland-phase decision |
| `memory` reg → `<0x20000000 0x0E700000>` | the published 512 MB at 0x11800000 is wrong (EBI1 ≈ 488 MB) and inconsistent with boot_args. Informational: the kernel uses boot_args |
| `cpus/cpu0`: keep `device_type = "cpu"`; correct `compatible` to describe Scorpion, not Cortex-A8 | AppleARMCPU matches `cpu` by name/type (`KernelConfigTables.cpp:61-63`); the compatible string is descriptive |
| `arm-io`: keep `device_type = "arm-io"`; fix `compatible` (not `arm-pba8`) | AppleARMIO matches `arm-io` (`KernelConfigTables.cpp:55-57`) |
| `/chosen` stays in Skeleton (with `debug-enabled`, `firmware-version`, `memory-map`); **no `DeviceTree` memory-map entry for now** | a `DeviceTree` entry makes the kernel free that range (`IODeviceTreeSupport.cpp:146-198`). Omitting it is the conservative choice; the DT sits below `topOfKernelData` and stays reserved |
| The handoff property is **not** in DTS | it is runtime data; the loader inserts it |

**Format conversion (new, required):** `dtc` emits FDT, but GenericBooter
consumes Apple flattened DT. winocm noted "using a FDT requires an updated
GenericBooter" (`DT` commit `3194d4f`), and that update is not in this fork.
New host tool `scripts/fdt2adt.py` (Python stdlib):
- Parses the FDT.
- Emits xnu's format: node `{u32 nProperties, u32 nChildren}`; property `{char name[32], u32 length, value padded to 4}`; children depth-first (`xnu/pexpert/pexpert/device_tree.h:90-104`, `xnu/pexpert/gen/device_tree.c:48-49`).
- Adds a `name` property per node (FDT node name; root = `device-tree`).
- Rejects property names > 31 chars.
- A self-check re-parses the output with a Python port of xnu's `DTInit`/lookup.

### 8.2 GenericBooter (`GB`), on branch `xnu-hd2-leo`, one commit per item

1. **Build:**
   - Commit a HD2 defconfig (`PROC_CORTEX_A8`, `BOARD_HTC_HD2`, `DT_SUPPORT_APPLE_FDT`).
   - Add a `vmlinux.raw` target (no mkimage).
   - Make `Ramdisk.img3` optional.
   - Fix `puts`/`uart_putchar` (route to the framebuffer console; no UART writes, since the MR1 writes are wrong).
2. **Entry/ATAGs:**
   - Fix the `main.c:135` condition.
   - Walk the ATAGs deliberately and record each tag.
   - Store `machineType = r1` and halt if it is not 2524.
   - Take CommandLine from ATAG_CMDLINE; drop the hard-coded `rd=md0 …`.
3. **Memory plan:** physBase 0x20000000, memSize 0x0E700000 (section 4); malloc inside the plan's top region (used only before the jump).
4. **Display:** RGB565 console at 0x03800000 (stride 960). MDP DMA_P reprogramming plus readback (section 7) in `leo_handoff.c`. Remove the HD2 `clearFB(0x02A00000)` hack.
5. **Device tree:**
   - Use the existing `/chosen` (`DT__FindNode("/chosen", true)`) instead of adding a second one.
   - Fix the `node[-1]` read; bound the name copies.
   - 4-byte-align the DT reservation.
   - Insert `ios7lab-leo-handoff` (128 bytes) and keep a pointer to it for final patching.
6. **boot_args:**
   - Reserve boot_args **before** computing `topOfKernelData = align_up(pos, 1 MB)`.
   - Explicitly zero the 16 KB L1 area.
   - Fill Video.
   - Assert topOfKernelData + 4 MB ≤ RAM end.
7. **Jump:**
   - Remove the Cortex-A8 ACTLR write for HD2 (Scorpion; cLK already set ACTLR).
   - Invalidate TLB and branch predictor.
   - Use `dsb` then `isb`.
   - Force ARM state (`bic lr, lr, #1`).
   - Read SCTLR/CPSR, patch `entry_sctlr`/`entry_cpsr` in the flattened DT property, then jump with r0 = boot_args PA.
   - **Before** that, confirm (by reading start.S/main.c) that the HD2 path never enables the D-cache. If it does, add a full D-cache clean.
8. **Isolation:** all Leo handoff code in `arch/arm/plat-htchd2/leo_handoff.c` + `leo_handoff.h` (copied from xnu-hd2, sha256 recorded in the build log).

### 8.3 Kernel (xnu-hd2)

**No changes required for the first boot.** The kernel's contract is met by the
loader. If hardware shows that PACK_ALIGN LSB is wrong for the panel, the
correct fix is a deliberate, documented change to the kernel's
`0x06003f80/0x02002100` check, made only after the inherited CONFIG has been
observed (U1).

---

## 9. Boot image composition

`scripts/build-boot.sh` (in the VM), fully logged to `logs/build-<timestamp>.log`.

1. Record the tool versions:
   - `arm-none-eabi-gcc --version`
   - `arm-none-eabi-ld --version`
   - `dtc --version`
   - `mkbootimg --help` header
   - `python3 --version`
   - `git rev-parse HEAD` of each repo
2. Inputs:
   - `inputs/mach_kernel`, with sha256 compared against the value recorded on macOS.
   - `inputs/leo_handoff.h`, with sha256 compared against the copy inside genericbooter.
3. `cpp` + `dtc` → `build/HtcLeo.dtb`, then `fdt2adt.py` → `build/HtcLeo.adt` (self-check passes).
4. `mkimg3.py` produces:
   - `krnl` ← `mach_kernel` (raw Mach-O)
   - `dtre` ← `HtcLeo.adt`
   - Format from `GB/include/image3.h`: root `{'Img3', size, dataSize, shshOffset, type}` plus TYPE/DATA tags. A self-check walks the result with a port of `get_image3`.
5. Build GenericBooter (`make CROSS_COMPILE=arm-none-eabi- vmlinux.raw`) → `build/genericbooter.raw`.
   - Check that code is ≤ 64 KB and that the payload fits ≤ 0x9F8000.
   - Log `_start` (must be 0x11808000) and the section map.
6. Create the boot image:
   ```
   mkbootimg --header_version 0 --kernel build/genericbooter.raw \
     --base 0x11800000 --kernel_offset 0x00008000 \
     --ramdisk_offset 0x00a00000 --tags_offset 0x00000100 \
     --pagesize 2048 --board xnu-hd2 --cmdline "<see below>" \
     -o artifacts/boot.img
   ```
   - The header addresses match cLK's real ones (cLK ignores them, section 2.1).
   - There is no `--ramdisk`.
7. Verify with `unpack_bootimg` and `abootimg -i`: magic, page size 2048, kernel size, addresses, cmdline, payload sha256 equal to the input.
8. Log the sizes, all addresses, and sha256 of every input, intermediate and output. Write `artifacts/boot.img.sha256`.

**Command line for the first boot:** `-v`.
- No `rd=` and no `debug=`: we want to see where the kernel stops on its own. `serial`/`kprintf` have no effect on LEO (`pe_init.c:154-157`).
- The VM ABI boot-arg stays at its default.

**Nothing in this script flashes or talks to a device.**

---

## 10. Hardware test procedure (RAM boot only)

**Preconditions:**
- HD2 with cLK. Note the cLK version shown in its menu.
- An SD card inserted. The kernel's SDCC2 driver panics if no card initialises (`IOS7LeoSDCC2.cpp:119,133`).
- **No `BOOTLOG8.BIN` file in the card's root.** With it absent, the kernel only reads the card (`leo_log_locator.c:167-176`).
- `IOS7/ROOTFS.HFS` is **not** needed for this milestone.

**Procedure:**
1. Cold boot (battery pull ≥ 10 s), enter cLK, then fastboot mode.
2. From the host: `fastboot boot artifacts/boot.img`. **Never** `fastboot flash`.
3. Observe and photograph (a phone video of the first ~20 s is ideal):

| Observation | Meaning (source) |
|---|---|
| Flash LED pulse | cLK reached `htcleo_boot_s`: handoff to our booter imminent (V) |
| GenericBooter codes `5000`…`5005` (top-left box, R) | **as implemented (see §0):** 5000 on the inherited screen; 5001 display transitioned (inherited MDP values printed); 5002 ATAGs, machine type and cmdline validated; 5003 Mach-O loaded; 5004 flattened DT handoff located; 5005 contract checked, jumping |
| `5006` | XNU `arm_init` entered after locore MMU-on; kernel itself validated boot_args.Video and the live DMA_P (`arm_init.c:86`; `pe_qsd8250_leo.c:753-763`) |
| `5007` | `cpu_bootstrap`, `thread_bootstrap`, `cpu_init` done (`arm_init.c:133`) |
| `5008` | `processor_bootstrap`, DTInit (DT parsed), `PE_init_kprintf` done (`arm_init.c:165`) |
| `5009` | `arm_vm_init`, `kernel_early_bootstrap` done; handoff validated; framebuffer remapped; text console initialised (`pe_qsd8250_leo.c:778-847`) |
| `500A` | `PE_init_platform(TRUE)` complete, interrupts initialised (`arm_init.c:180`) |
| Scrolling kernel text | generic console, refreshed by the GPT timer hook about 1×/s (`leo_qsd8250_timer.c:214`; `pe_qsd8250_leo.c:292-304`) |
| `Waiting on <dict>…` / `Still waiting for root device` | **target milestone** (`xnu/iokit/bsddev/IOKitBSDInit.cpp:526,547`) |
| Red screen, code `F001`–`F006` | entry guard reason 1–6 (`pe_qsd8250_leo.c:306-316`) |
| Red screen `F101` / `F102` / `F103` | `panic` / fatal CPU exception with PC/LR/FAR/FSR / `panic_context` (`debug.c:335,380`; `trap.c:198`) |

- The stage numbers 6–10 are V and **enforced in order**: an out-of-order stage raises fatal reason 3 (`pe_qsd8250_leo.c:764-767`).
- The `0x5000` prefix is **R** (our `IOS7LAB_LEO_STAGE_BASE`).

**Invisible failures (V):**
- Reasons 1 and 2 at stage 6 fire before the kernel's screen pointers are set.
- Stage 8 drops the early maps.
- So a screen **frozen at `5005`** means: locore fault, or `leo_video_ok`/DMA_P mismatch.
- A screen **frozen at `5008`** means: `arm_vm_init` hang, **or** handoff/DT mismatch (reason 4), **or** a remap failure (reasons 5/6).
- The loader's on-screen dump of the handoff values distinguishes these offline.

**Acceptance:** three cold RAM boots reach the **same furthest code**.
- Record the cyan call-site address under the code each time; identical addresses across boots confirm determinism.
- The next change is always based on the last confirmed code.

**Next kernel milestone:** reproducibly reaching "waiting for root device", or a
confirmed point after IOKit/storage init. The `Leo SDCC2: …` lines, or the
SDCC2 panic text, both count.

---

## 11. Host workflow and tools

- macOS keeps building `mach_kernel` (`tools/build-leo.sh release clean`) and records its sha256.
- **`fastboot` is not installed on macOS** (checked; no `fastboot`/`adb` on PATH). Options, for you to decide:
  - (a) Install Android platform-tools on macOS when you approve it.
  - (b) Install Ubuntu's `fastboot` in the VM and pass the HD2's USB device through via Parallels. This leaves macOS untouched.

---

## 12. Known unknowns and assumptions

| # | Unknown | How it will be resolved |
|---|---|---|
| U1 | Inherited (SPL) MDP DMA_P CONFIG/SIZE/IBUF/STRIDE and LCDC_EN under *your* cLK | loader stage 2 prints them on screen |
| U2 | Visual effect of forcing PACK_ALIGN LSB | observe; kernel check fixed only with evidence |
| U3 | Whether DMA_P "done" (bit 14) asserts in LCDC mode | affects only the kernel's refresh bookkeeping; observe |
| U4 | Your cLK build/version and its real ATAG list (the original author saw an ATAG_MEM this cLK cannot send) | loader stage 1 prints each tag; cLK menu version |
| U5 | FIQ state at handoff | locore masks I/F at entry (`cpsid if`); low risk |
| U6 | `handoff.flags == 3` semantics | value forced by kernel; meaning undocumented |
| U7 | Whether the SPL, AMSS or modem touch SMI 0x03800000–0x03B00000 while running | legacy Linux used it as the FB; watch for corruption |
| U8 | Whether GenericBooter's HD2 path ever enables the D-cache | read start.S/main.c before the jump-path change |
| A1 | RAM plan 0x20000000/231 MB is safe | evidence in section 4; widen later |
| A2 | Kernel needs no change for the first boot | all requirements met by the loader per section 2.5 |
| A3 | `-v` alone is a sufficient first command line | adjust only from observed behaviour |

The iOS 6.1.6 ABI question (`docs/ios-target-selection.md` §4, gate G1) does
**not** block this work. It matters only once userland starts.
