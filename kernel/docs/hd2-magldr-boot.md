# MAGLDR "AD SD" boot path for the HD2 (touch + XNU)

The historical iOS 7 package booted via MAGLDR "AD SDDir" (a folder with
`startup.txt` + `zImage` + initrd). After the cLK install path stalled on this
phone (SD rejected; USB flashing blocked on Apple-Silicon hosts), we moved to
MAGLDR, which boots a folder from SD with no PC, no fastboot, no USB driver.

## Hardware-confirmed facts (2026-10-10, real HD2)

From the touch diagnostic running under MAGLDR:

| Fact | Value |
|---|---|
| Load address | zImage loaded at **0x11808000** (entry reported `load=11808034`) |
| Machine type | **r1 = 0x9DC = 2524** |
| ATAGs | **r2 = 0x11800100**; tags seen: CORE, CMDLINE, MEM, INITRD2, MAGL |
| **ATAG_MEM** | **base 0x11800000, size 0x04000000 (64 MiB)** — MAGLDR passes it (cLK does not) |
| Framebuffer at handoff | **0x02A00000, stride 0x3C0 (960), RGB565 (2 bpp)** |
| MDP DMA_P | cfg 0x0210213F, size 0x032001E0 (480x800) |
| SCTLR at entry | 0x00C5687A; CPSR 0x800001D3 (SVC, IRQ/FIQ masked) |
| Timer (GPT) | works |
| cmdline | MAGLDR adds `rel_path=<folder>` |

So MAGLDR "AD SD" gives the **same handoff contract as cLK fastboot** (kernel at
0x11808000, r1=2524, MMU/caches off, LCDC running), plus an ATAG_MEM.

## zImage packaging

MAGLDR checks a Linux zImage magic. Both payloads carry a minimal header:
8 no-ops, a branch over the header, magic **0x016f2818 at 0x24**, start=0, and
an end word = image size. MAGLDR loads at 0x11808000 and jumps to offset 0;
the no-ops fall through to the real entry.

- **touch diagnostic** (`tools/touchdiag/`): `zhead.S` + `link-magldr.ld`
  prepend the header; the payload self-relocates if loaded elsewhere.
  Built by `tools/touchdiag/build-magldr.sh` -> `DIAG/{startup.txt,zImage}`.
- **XNU** (GenericBooter + embedded kernel + Apple DT): the header is baked
  into GenericBooter's `.reset` (`arch/arm/common/start.S`, HD2-gated), so the
  image stays linked at 0x11808000 (GenericBooter is position-dependent). The
  end word is patched to the `vmlinux.raw` size after build. Folder
  `XNU6/{startup.txt,zImage}`.

`startup.txt` grammar (from the historical package):
```
set mtype 2524
set KERNEL zImage
[set cmdline "-v"]
boot
```
No initrd is needed (each payload is self-contained); confirmed on hardware.

## Touch result (milestone)

Under MAGLDR the touch diagnostic reached **T0 detect (Type 2A, ID 0x55) +
T1 enable + T2/T3/T4 with the finger tracked**, after adding the GPIO 92
pull-up via proc_comm (TLMM) — `tools/touchdiag/proccomm.c`. This is the first
time touch has worked on this project; the historical iOS 7 package never
proved it.

## Component revisions for these artifacts

| Component | Revision |
|---|---|
| kernel | xnu-hd2 `ios6-target` a834bf6, RELEASE_ARM_QSD8250_LEO (mach_kernel 0ffc558f) |
| GenericBooter | `xnu-hd2-leo` 2a479fd (zImage header in start.S) |
| DeviceTrees | `xnu-hd2-leo` cf3aa06 |
| hd2-boot harness | validate.py updated for the zImage header (commit 9dc72d6) |
| touch zImage | sha256 3bc5d2e8…c15451 (with GPIO 92 pull-up) |
| XNU zImage | sha256 5f3ccf07…782361 |

## Status / next

- **XNU MAGLDR package is BUILT and offline-validated (60/60), never run on
  hardware.** Testing it answers the key open question: does XNU boot on the
  HD2, and how far (checkpoint codes 5000..500A, then kernel text)?
- Next, gated on that result: build `IOS6/ROOTFS.HFS` from the 6.1.6 IPSW on
  the SD card, the iOS 6 display-driver changes (`docs/ios6-graphics.md`), the
  VM-ABI split (`docs/ios6-abi.md`), then launchd -> backboardd -> SpringBoard,
  then touch T5-T8.
