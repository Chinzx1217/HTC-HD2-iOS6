# HTC HD2 first RAM-boot test

Status of `artifacts/boot.img`: **hardware-test-ready**. It passes every
offline check, but it has **not** run on hardware yet.

| | |
|---|---|
| Image | `artifacts/boot.img` (6,510,592 bytes) |
| SHA256 | `17511adfd8e85fb25876a020faf53f82e13b6d4d9d01522700918e5d6d76c6e8` |
| Kernel | xnu-hd2 `a834bf6`, RELEASE_ARM_QSD8250_LEO, `mach_kernel` sha256 `0ffc558f…1c58d61` |
| Loader | GenericBooter `46ce3ad` (branch `xnu-hd2-leo`), DeviceTrees `cf3aa06`, hd2-boot tooling `a53c8f5` |
| Command line | `-v` |
| Offline validation | 58/58 passed (`artifacts/validation-report.json`); two independent builds are byte-identical |

The image is RAM-only. `fastboot boot` loads it into RAM; it writes nothing to
NAND and does not touch cLK. A battery pull returns the phone to its previous
state.

## Before you start

- HD2 with cLK. **Note the cLK version shown in its menu.**
- **An SD card in the slot.** The kernel's SD driver panics if no card
  initialises.
- **The card must not have a `BOOTLOG8.BIN` file in its root.** Without that
  file the kernel only *reads* the card. It never writes it.
- No `IOS7/ROOTFS.HFS` is needed for this test.
- A phone or camera to film the HD2 screen. The first ~30 seconds matter most.

## Commands

`fastboot` is **not installed on the Mac** (checked). It **is** installed in the
Ubuntu VM. Use either path.

**A. From the VM** (no change to macOS): in Parallels, connect the HD2's USB
device to the VM. Then on the Mac:

```bash
ssh hd2vm 'fastboot devices'
```
```bash
ssh hd2vm 'sha256sum ~/hd2-boot/artifacts/boot.img && fastboot boot ~/hd2-boot/artifacts/boot.img'
```

**B. From macOS** (needs Android platform-tools installed first; your
decision):

```bash
cd "/workspace/HD2/xnu-hd2" && shasum -a 256 -c artifacts/boot.img.sha256 && fastboot boot artifacts/boot.img
```

**Never** use `fastboot flash`.

## Procedure

Three cold boots, the same way each time:

1. Pull the battery for at least 10 s. Power on into cLK, then enter fastboot
   mode.
2. Run the `fastboot boot` command above.
3. Film the screen until it stops changing, or for 2 minutes.
4. Note the **last 4-digit code** in the top-left box and the **cyan 8-digit
   number** above it.

**Acceptance:** all three boots reach the same furthest code, with the same
cyan number.

## What the screen should show

All codes appear in the same top-left box: a cyan 8-digit call-site address
above a white 4-digit code. The stage numbers come from the source. The `0x5000`
prefix is the shared reconstructed convention (`IOS7LAB_LEO_STAGE_BASE`).

| Step | Expected | Source |
|---|---|---|
| fastboot | host prints `OKAY` / "Booting Linux …" | cLK `app/aboot/aboot.c` `cmd_boot` |
| cLK handoff | **camera flash LED pulses briefly** | cLK `target/htcleo/htcleo_boot_s.S` |
| `5000` | drawn on the **old** (cLK) screen, top-left. Only if that scanout is an RGB565 480×800 frame | `leo_handoff.c` `leo_display_transition` |
| `5001` | screen turns black (new framebuffer at 0x03800000); text lines `[leo] GenericBooter …`, `[leo] MDP inherited: CONFIG=…`, `transition: live-retarget` or `reconfigure`, `[leo] MDP now: …` | `leo_display_init` |
| `5002` | `[leo] entry r1(machine)=2524 r2(atags)=11800100`, ATAG summary, `cLK tag: … version 13`, `cmdline (2): "-v"`, `XNU RAM plan 20000000-2e700000` | `leo_boot_init` |
| (pause) | `- Preparing system...`: clears 64 MB with caches off, which may take a few seconds | `bootx.c start_darwin` |
| `5003` | `Loading kernel at 0x20001000`, `kernel extent 00676334 bytes` | `leo_note_kernel` |
| `5004` | `creating device tree at …`, `kernel prepped at 0x200d18e0` | `leo_handoff_finalize` |
| `5005` | `[leo] kernel 20001000-20677334 DT 20677340+c48 boot_args 20678000 top 20700000 …`, `handoff at …`, then the jump to XNU | `leo_handoff_finalize` |
| `5006` | XNU `arm_init` entered after the MMU came on; the kernel has accepted boot_args.Video and the live MDP state | xnu `arm_init.c:86`, `pe_qsd8250_leo.c:753` |
| `5007` | CPU/thread bootstrap done | `arm_init.c:133` |
| `5008` | device tree parsed (DTInit) | `arm_init.c:165` |
| `5009` | VM up; handoff record accepted; framebuffer remapped; kernel text console starts | `pe_qsd8250_leo.c:778-847` |
| `500A` | `PE_init_platform` done, interrupts initialised | `arm_init.c:180` |
| kernel text | verbose XNU log scrolling, refreshed about 1×/s | `leo_qsd8250_timer.c`, `pe_qsd8250_leo.c:292` |
| **goal** | `Leo SDCC2: …` lines, then `Waiting on <dict>…` / `Still waiting for root device` | xnu `IOKitBSDInit.cpp:526,547` |

The kernel enforces the order of stages 6–10. An out-of-order stage shows the
red code `F003`.

### Failure signatures

| You see | Meaning |
|---|---|
| Nothing after `fastboot boot`, no flash LED | cLK did not accept or start the image. Report the host output |
| Flash LED, then the old screen unchanged with no `5000` | the inherited scanout is not RGB565 480×800, or the booter stopped before drawing. The next screen tells which |
| Black or garbled panel after `5000` | the display transition failed. Report whether `5000` was visible |
| Completely dark panel from the start, no `5000`, but the flash LED pulsed | the booter may still be running. If cLK powered the panel down (DISPLAY_SPLASH_SCREEN builds), the loader re-enables LCDC, but a panel or backlight that is off stays dark. Wait 2 minutes and report |
| Silent hang with no code at all | the booter has no exception vectors (review LOW-1): a data or prefetch abort inside the booter hangs without a message |
| **Red** screen with booter text (`panic(...)`) | a loader-side check failed, with the reason in the text (e.g. `kernel contract violated: …`, `MDP DMA_P not in the state the kernel requires`) |
| Frozen at `5005` | the jump to XNU, locore, or the kernel's own stage-6 checks of Video/DMA_P (these failures are invisible on screen) |
| Frozen at `5008` | `arm_vm_init` hang, **or** handoff rejected (kernel reason 4), **or** framebuffer remap failure (reasons 5/6). These are invisible too |
| **Red** screen code `F001`–`F006` | kernel entry guard reason 1–6 (`pe_qsd8250_leo.c:306-316`) |
| **Red** `F101` / `F102` / `F103` | kernel `panic()` / fatal CPU exception (PC/LR/FAR/FSR shown) / `panic_context()` |
| Red panic `Leo SDCC2 mandatory startup …` | the kernel got past IOKit start but no SD card initialised. That is itself a confirmed post-IOKit point |

## Please report back

1. The cLK version from its menu.
2. For each of the 3 boots: the last code, the cyan number, and the
   approximate time from `fastboot boot` to that code.
3. A photo of the `[leo] MDP inherited:` / `transition:` / `MDP now:` lines and
   the ATAG lines (these answer open questions U1 and U4).
4. Whether the booter text colours look right (white on black). This tests
   the PACK_ALIGN change (U2).
5. Any red screen: a photo of the whole screen.
6. The last few lines of kernel text, if it gets that far.
