# Installing cLK on the test HD2 (from HSPL + Windows Mobile 6.5)

> **Update 2026-10-07: install over USB from a physical Windows PC.**
> - **The SD-card method in sections 3–4 is closed for this phone.** Both the RUU image and an SD-specific variant were rejected after "Loading…" (`docs/hd2-nbh-sd-analysis.md`).
> - **Apple Silicon Macs and VMs on them cannot do the USB flash.** The SPL's high-speed bulk endpoints (64-byte) stall on the Mac's xHCI (`docs/hd2-usb-flash-protocol.md`).
> - **Use the RUU candidate `tester-package/clk/LEOIMG.nbh`** (sha256 `5c7772c2…fca3a`) with CustomRUU on a real Intel/AMD PC. See section 4b.


Status: **prepared, NOT executed.** Step 3 replaces Windows Mobile with cLK.
That is a bootloader-level change, so it only happens after the owner's
explicit go-ahead.

## 1. Which cLK, and why

| | |
|---|---|
| Source | `https://github.com/HTC-Leo-Revival-Project/cLK`, commit **`db7c9cd07294a397409bff9b9a293019ea4aa79f`** ("aboot: change boot behaviour", 2023-02-16). Identifies itself as **cLK 1.4.0.2** |
| Artifact | `tester-package/clk/LEOIMG.nbh`, **132,667 bytes**, sha256 **`5c7772c2224c47a083a829962efb9f04f6ef3db366725267885721a8975fca3a`** |
| Contents | one NBH section, type 0x400 (OS), device `PB8110000`, CID `11111111`, version `CLK1.4.0.2`. **No SPL, radio or splash section**, so flashing it cannot touch HSPL or the radio |
| Inner files | `os.nb` sha256 `40ff7793…c056`; `lk.bin` sha256 `9b3a9756…3943` (55,984 bytes) |

Why this revision:

- **It is the code our payloads were analysed against.** `touchdiag.img` and `boot.img` were designed from this tree.
- **The `fastboot boot` contract was verified in the built machine code:**
  - kernel copied to 0x11808000, ramdisk to 0x12200000, ATAGs at 0x11800100;
  - entry r0=0, r1=2524;
  - caches and MMU off, IRQs masked;
  - no ATAG_MEM, only the cLK 'MAGL' tag (version 13);
  - **no `display_shutdown()`** (`DISPLAY_SPLASH_SCREEN` is off for htcleo), so the LCDC keeps scanning out and touchdiag's screen is visible;
  - the camera flash LED pulses at the hand-off.

  The same contract is unchanged from cedesmith's v1.4 tag (`2e26415`). Only the LED pulse and the menu were added since.
- **The newer head (`4a91b0e`, "fix booting of HTC HD7") is rejected.** It rewrites `crt0.S` for every target, with code written for the HD7. Its final write sets SCTLR to just 0x1000. Untested on the HD2.

No prebuilt binary of this revision exists: no releases, no CI. cedesmith's original 1.3.3 RUU on xda needs a forum login and is not on the Internet Archive. So it is **built here from source**, reproducibly: two clean builds are byte-identical. Build details are in §6.

**Residual risk, stated plainly:** this exact binary has never run on a phone. If it does not start, nothing is bricked. Only the OS area was written, HSPL is untouched, and §5 recovers.

## 2. Before anything is written: pre-flight checks (safe, read-only)

1. **Charge** the HD2 to at least 50 %.
2. **Back up** anything you want from Windows Mobile. Step 3 erases it.
3. **Read the bootloader screen.**
   - Pull the battery, put it back, **hold Volume Down, press and release Power (End key)**, and keep holding Volume Down until the tricolour screen appears.
   - **Photograph it** and send the photo. It shows the SPL version, the radio version and the model.
4. **Stop and tell me** if any of these is true:
   - the SPL line does **not** contain `HSPL`;
   - the radio is lower than **2.08.50**;
   - the screen names a model other than LEO (for example a T-Mobile US unit; we then check the model ID first).
5. Leave the bootloader with a battery pull. Windows Mobile still boots normally.
6. **Recovery ROM (strongly advised).**
   - Get the Windows Mobile 6.5 ROM you would want back as an `.nbh` file, and send it to me, or run this on the Mac:

     ```bash
     python3 tools/clk/nbhinfo.py <rom>.nbh
     ```
   - Use it for recovery only if the verdict is "OS/splash only". Official HTC RUUs can contain an SPL section, which would replace HSPL.

## 3. Prepare the SD card (safe for the phone)

Use a **spare microSD card of 8 GB or smaller**. The HD2 bootloader only reliably finds images on cards up to 8 GB. Formatting erases the card.

1. Mac → Disk Utility → select the card → Erase:
   - Format **MS-DOS (FAT)**;
   - Scheme **Master Boot Record**.
2. Verify the image on the Mac. It must print `LEOIMG.nbh: OK`:

   ```bash
   cd "/workspace/HD2/xnu-hd2/tester-package/clk" && shasum -a 256 -c LEOIMG.nbh.sha256
   ```
3. Copy `LEOIMG.nbh` to the **root** of the card. Keep the exact name, upper case `LEOIMG`. Eject the card properly.

## 4. Install cLK (DESTRUCTIVE: only after you confirm)

This replaces Windows Mobile in the phone's OS area with cLK. HSPL and the radio are not written.

1. Phone off. Insert the prepared card.
2. Pull the battery for 10 s and put it back.
3. **Hold Volume Down, press and release Power.** The tricolour bootloader appears, then "Loading…/Checking…" while it reads `LEOIMG.nbh`.
4. When it asks you to press **Power** to start the update, press Power once.
5. **Do not touch the phone and do not remove the battery** while the progress bar runs. The image is only about 130 KB, so it is short.
6. **Photograph the final message.** The update should report success.
7. Pull the battery, **take the SD card out** (or delete `LEOIMG.nbh` from it), and put the battery back.
8. Power on normally, with no keys held. Expected:
   - a cLK screen headed **`cLK-1.4.0.2`**;
   - a menu: BOOT FROM NAND / BOOT FROM SD CARD / RECOVERY / PARTITION TABLE / CLEAR CONSOLE / REBOOT / REBOOT BOOTLOADER / POWER OFF.

   Fastboot is already active in this menu.
   - **Do not choose the BOOT or RECOVERY entries.** The Android partitions are empty, and they would only print an error and reboot.
   - Do not use `fastboot flash`, `fastboot erase` or `fastboot oem` at any time.

### First test after installation: RAM only

From the Ubuntu VM. In Parallels, connect the HD2's USB device to the VM.

```bash
ssh hd2vm 'fastboot devices'
```
```bash
scp "/workspace/HD2/xnu-hd2/tester-package/touchdiag/touchdiag.img" hd2vm:/tmp/touchdiag.img
```
```bash
ssh hd2vm 'echo "3bad6f6f14620de06ed4781c741980a4589f08d74fa72b7314630f9dbc359bf7  /tmp/touchdiag.img" | sha256sum -c - && fastboot boot /tmp/touchdiag.img'
```

Then follow `docs/hd2-touchdiag-test.md`. Exit with a battery pull. `touchdiag.img` and `boot.img` are **never** flashed. `fastboot boot` only places them in RAM.

## 4b. Install over USB with CustomRUU (physical Windows PC)

1. **PC requirements:**
   - Windows 7 or 10, running natively (no VM).
   - Plug the phone into a **USB 2.0 port** where possible: a black port, or an older PC. Avoid hubs.
   - Install the Windows Mobile USB driver: Windows Mobile Device Center 6.1, 32- or 64-bit to match Windows.
2. **Prepare CustomRUU:**
   - Copy `tester-package/clk/LEOIMG.nbh` into the folder that contains `CustomRUU.exe` and rename it to `RUU_signed.nbh`, replacing any existing file.
   - Check it with `certutil -hashfile RUU_signed.nbh SHA256`. It must be `5c7772c2224c47a083a829962efb9f04f6ef3db366725267885721a8975fca3a`.
3. **Connect the phone:**
   - Pull the battery, then Vol-Down + Power: the tricolour screen appears. Connect USB; the bottom should read "USB".
   - In Device Manager the HTC device must show no warning icon.
4. **Run CustomRUU** and follow its wizard. On the confirmation screen the new version must read `CLK1.4.0.2`. Pressing **Update** replaces Windows Mobile with cLK.
5. **During the flash:**
   - Do not unplug or touch the phone. It is three data blocks, so it takes seconds.
   - If CustomRUU reports an error, photograph it and the phone. The bootloader (HSPL) is never written by this image, so Vol-Down + Power remains available.
6. **After success:** reboot with no keys held. The `cLK-1.4.0.2` menu should appear (section 4, step 8).

The first test after installation is still **RAM only**: `fastboot boot touchdiag.img`, never `fastboot flash`. From the same PC, use Android platform-tools `fastboot.exe`. cLK enumerates as Google 18d1, and on Windows it may need the Google/Android USB driver.

## 5. Recovery

| Situation | What happened | What to do |
|---|---|---|
| Bootloader does not find the image ("Searching…" and nothing, or back to the tricolour screen) | nothing was written | check FAT32 + MBR, card ≤ 8 GB, exact file name in the root |
| Bootloader refuses the image (model ID / CID / header error) | expected to refuse before writing (inferred from HTC SPL behaviour, unverified for this image) | photograph the message and send it; do not retry with other files |
| Update interrupted (battery out mid-flash) | OS area incomplete; **HSPL lives in the SPL area and is not touched by an OS-only image** | enter the bootloader (Vol Down + Power) and flash `LEOIMG.nbh` again from the card |
| cLK flashed but the screen stays black or stuck after power-on | our build does not start on this phone | Vol Down + Power still reaches HSPL. Either re-flash a Windows Mobile ROM (back to the starting state), or we try another cLK build. Send photos |
| Want Windows Mobile back at any time | – | in the bootloader, flash a WM 6.5 ROM that `nbhinfo.py` reports as "OS/splash only" (as `LEOIMG.nbh` from SD, or with CustomRUU on a Windows PC) |

The bootloader (HSPL) is entered before the OS area is read. So a broken or missing cLK cannot prevent recovery, as long as the battery is charged.

## 6. Build record

| Item | Value |
|---|---|
| Builder | Ubuntu 24.04 VM (arm64), `tools/clk/build-clk.sh clk-reference db7c9cd htc-flasher <out>` |
| Compiler | `arm-none-eabi-gcc 13.2.1 20231009`, `make htcleo DEBUG=1`, plus `-mno-unaligned-access -fno-delete-null-pointer-checks -fwrapv -fno-aggressive-loop-optimizations -fno-strict-aliasing` |
| Packing | `nbgen.c` (from the cLK tree), built with `-fsigned-char`. NBH by `tools/clk/yang32.py`, byte-identical to yang.c from `HTC-Leo-Revival-Project/htc-flasher` `fc02310` (fixed-width types only) |
| Checks | `tools/clk/nbhcheck.py`: single OS section, nbgen layout, payload == `lk.bin`. Disassembly contains no `udf` traps |
| Reproducibility | two independent builds byte-identical |

The compiler flags matter, and the failures without them were found in the generated code:

- **Without `-fno-delete-null-pointer-checks`:** GCC 13 compiles cedesmith's intentional reset-vector write to physical address 0 (`target/htcleo/init.c:190`) into a `udf` trap. cLK would crash during early init.
- **The other flags** restore the 2009 CodeSourcery compiler's behaviour for signed-overflow loops (`arch/arm/mmu.c:80`, `jtag.c:82`) and unaligned accesses. cLK enables alignment faults in `crt0.S`.
