# iOS 7 HD2 reference package: forensic findings

Status: M0 (reference understood), 2026-10-07. Static analysis only. Nothing
from the package was executed. The package and every byte extracted from it
stay in `private-reference/`, outside git. This document holds only derived
facts, offsets and hashes.

Labels: **PROVEN** = runtime evidence from hardware (the SD boot log);
**DECODED** = read directly from code or data in the package; **INFERRED** =
reasoned, not verified.

## 1. Package

`ios7.rar` (212,717,048 bytes, sha256 `17f195ad…1e6`) unpacks to 7 files:

| File | Bytes | sha256 (prefix) | What it is |
|---|---|---|---|
| `startup.txt` | – | `620402fc` | MAGLDR "AD SDDir" script: `mtype 2524`, `KERNEL zImage`, `initrd initrd.gz`, cmdline `rel_path=ios7 ios7lab_leo_first_entry=1` |
| `zImage` | 612 | `42c65b25` | tiny Linux-zImage-shaped trampoline (§2) |
| `initrd.gz` | 9,814,016 | `9cc2e0c2` | **not gzip**: raw 64 KiB "UNXF" frontend prefix + "LEOXNU1" container (§3) |
| `rootfs.hfs` | 939,524,096 | `c7d12078` | iOS 7 HFS+ root image (not yet diffed against stock) |
| `BOOTLOG.BIN` | 1,048,576 | `1030cb44` | the kernel's own SD log, written on hardware (§5) |
| `BOOT-MAP.json`, `VERSION.txt` | – | – | package manifest |

`VERSION.txt` says package "hd2-kernel-054", parent/functional baseline 053, **`Hardware054Verified=false`**.
So the 054 kernel itself is untested on hardware.

## 2. Boot chain (DECODED from the zImage trampoline)

MAGLDR loads `zImage` and `initrd.gz` from the SD directory and enters the
trampoline with Linux registers. The trampoline then does the following:

1. Masks IRQ/FIQ and keeps r0–r2. Its stack is at 0x11807000.
2. Reprograms MDP DMA_P to its own RGB565 framebuffer:
   - IBUF 0x03839000, size 0x032001E0 (480×800), stride 960, OUT_XY 0;
   - MDP+0x90 = 0, MDP+0x94 = 0x556500C3;
   - trigger MDP+0x44 = 0.
3. Paints 200-row colour stripes as progress markers.
4. Requires **r1 = 2524** and ATAGs at a 4-byte-aligned r2.
5. Walks up to 128 tags looking for **ATAG_INITRD2 (0x54420005)**. It requires start ≠ 0, size ≥ 1 KiB, start in [0x11800000, 0x30000000), and a first word that is an ARM `b`.
6. Jumps into the initrd with **r0 unchanged, r1 = 2524, r2 = ATAGs**.

So the frontend runs from wherever MAGLDR placed the initrd. The MAGLDR→payload contract is plain Linux ATAG booting. Nothing XNU-specific crosses it.

## 3. Frontend and container (DECODED)

- **Prefix header, 64 KiB:**
  - words `b +0x38`, `'UNXF'` (0x46584E55), 1, 0x10000, total 0x95BC24, …;
  - code at +0x38;
  - a context area at +0xC000.

  This matches the kernel-side `IOS7LeoFunctionalContext.h`.
- **Frontend boot-args:** the frontend appends `ios7lab_leo_first_entry=1 ios7lab_guard_open_error=1`.
- **Container at +0x10000:**
  - magic `LEOXNU1`, version 1, header 0x80;
  - Mach-O at +0x80 (0x94B78C bytes, entry VA 0x801348E0);
  - DT at +0x94B80C (0x418 bytes).
- **DT:**
  - Model "HTC HD2 Leo - entry checkpoint", `compatible = "qsd8250,htcleo"`.
  - `/chosen` has `firmware-version`, a 128-byte zeroed `ios7lab-leo-handoff` (filled by the frontend), `root-matching` and `ios7leo-fast-console`.
  - There is no `/memory` and no `/arm-io`.

## 4. The original handoff contract (DECODED from 054 `_PE_init_SocSupport_stub`)

The kernel validates the 128-byte `/chosen/ios7lab-leo-handoff` record field by field:

| Offset | Check |
|---|---|
| 0x00 | magic == **0x4C454F31 ('LEO1')** |
| 0x04 | version == 1 |
| 0x08 | bytes == 0x80 |
| 0x0C | flags == 3 |
| 0x10 | machine == 2524 |
| 0x14 | entry SCTLR & 0x52080085 == 0 |
| 0x18 | entry CPSR & 0x23F == 0x13 |
| 0x20 | MDP == 0xAA200000 |
| 0x24 | DMA_P config, masked with 0x06003F80, == 0x02002100 |
| 0x28 | DMA size == 0x032001E0 |
| 0x2C | DMA address == boot_args video base |
| 0x30 | stride == 0x3C0 |
| 0x34 | XY == 0 |
| 0x38 | width == 480 |
| 0x3C | height == 800 |
| 0x40 | row bytes == 960 |
| 0x44 | format == **'R565' (0x35363552)** |
| 0x48 | framebuffer bytes == 0xBB800 |
| 0x4C, 0x50, 0x5C… | checked against boot_args fields |

**Consequence for our tree:**
- `xnu/pexpert/pexpert/arm/leo_handoff.h` was reconstructed in this project ('LEOH', SCTLR at 0x14, CPSR at 0x18, ATAG fields next). Only the property name and size match the original. The magic and the field order differ.
- Our GenericBooter and our kernel share that one header, so **candidate A** (cLK + GenericBooter, `artifacts/boot.img`) is self-consistent.
- Our kernel cannot be booted by the original frontend without adopting the layout above. That matters only for **candidate B** (MAGLDR + original frontend), see `leo-boot-chain.md`.

## 5. Hardware evidence: `BOOTLOG.BIN` (PROVEN)

Log format:
- header `LEOLOG01`, 512-byte records `LEOREC01`, 2047 slots;
- record payload at +0x48, length at +0x30;
- type 2 = boot marker, type 1 = console text.

The decoded text stays private (`private-reference/analysis/BOOTLOG.decoded.txt`).

- It holds **four cold boots of the same kernel**. The SD card CID is identical in each.
- **That kernel is not 054.** It prints `Leo J01…J10` trace lines whose format strings do not exist in the 054 binary. The version string is the same fixed one, "Darwin Kernel Version 13.0.0: Sat Oct 3 08:46:59 CST 2026", so the version string is not a build identity.

Proven on hardware, in order:

1. `boot_args` physBase **0x12B00000**, topOfKernel 0x13438000, **memSize 0x02D00000 (45 MiB)**. That is 8,750 free pages: a very small memory plan.
2. `iBoot version: ios7lab-MAGLDR-entry`. The video console is at 480×800×16.
3. `Leo SDCC2`: read-only init at 144 kHz, then 25 MHz. SDHC, 31,116,288 sectors. MBR signature 55AA.
4. FAT file `IOS7/ROOTFS.HFS` validated (939,524,096 bytes, 2 extents, HFS+ v5). `BSD root: disk1`.
5. The root mounts **read-write on a volatile RAM COW layer**. The SD card stays read-only.
6. `/sbin/launchd` execs and launchd[1] starts. Then syslogd, installd, lsd, distnoted, mstreamd, assistivetouchd, **backboardd (pid 11)** and **SpringBoard (pid 12)** run.
7. A userland "health" sampler shows SpringBoard and backboardd alive about 1,200 s after boot. backboardd only reached `IOMobileFramebuffer`/IOSurface user-client calls at about 800 s.
8. The userland ABI seen is iOS 7: `vm_map64` with 64-bit masks, `port_construct`/`guard`, `guarded_kqueue`, slid shared cache at 0x2C000000…0x40000000.

**Touch: no runtime evidence at all.**
- The 054 kernel contains a Type2A touch driver whose start path always logs `IOS7LEO TOUCH init result=…`.
- No `IOS7LEO TOUCH` or `BOOTTOUCH` line appears in any of the four boots. In that build the touch service never started, or it was not present.
- Furthest proven touch stage: **none (T0 unproven)**. The package's `NoTouchChange: true` for 054 confirms that touch was never fixed.

The rootfs is not stock either. The log shows injected lab instrumentation in userland:
- `IOS7LAB LOGCTRL/ASLCTRL/WALLPAPER/HEALTH/AT` helpers;
- AssistiveTouch forced on;
- "reduce-motion" visual defaults.

The plan therefore keeps the rule *derive the iOS 6 rootfs from the IPSW; carry over only proven-necessary changes*.

## 6. Answers to the layout question

- **Is `IOS7/ROOTFS.HFS` a contract or a convention?** It is a convention. The name is a compile-time constant in the kernel (`IOS7LeoHFSFile.cpp:23`), matched in `IOKitBSDInit.cpp:618` and in the DT `root-matching` dictionary. MAGLDR only sees the SD directory chosen by `rel_path`.
- **The mechanism is proven:** a HFS+ image file inside the FAT filesystem, read-only, with a RAM COW layer.
- **iOS 6 decision:** keep the mechanism and rename the path to `IOS6/ROOTFS.HFS` in the kernel and the DT. The card can then hold both and stays usable by Android/WinMo.

## 7. Open items

- Diff `rootfs.hfs` against stock iOS 7. Mount read-only; this needs the matching stock IPSW.
- Disassemble the frontend in full: memory plan, MMU state at the jump, handoff fill.
- Compare BOOTLOG's 45 MiB plan with 054's planned 0x1BC00000 (444 MiB) at 0x12B00000.
